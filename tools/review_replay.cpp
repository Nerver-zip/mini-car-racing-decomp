// Headless deterministic replay and fix-verification tool for the live track
// review harness. Runs the exact Time Trial physics, seam crossing, shortcut
// warning, visibility occlusion, and anomaly detection pipeline with no window
// or OpenGL context.

#include "mcr/app/review_telemetry.hpp"
#include "mcr/app/shortcut_warning.hpp"
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/platform/files.hpp"
#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/simulation/fun_cosmetic_rng.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/original_vehicle_replay.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include "nlohmann/json.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace {

using Json = nlohmann::ordered_json;
namespace sim = mcr::simulation;
namespace fmt = mcr::formats;
namespace app = mcr::app;

std::vector<std::byte> read_dat_entry(const std::filesystem::path &dat_path, std::size_t id) {
    std::ifstream file(dat_path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("cannot open datfile: " + dat_path.string());
    const auto file_size = static_cast<std::uint64_t>(file.tellg());
    std::array<std::byte, fmt::datfile_index_size> header{};
    file.seekg(0);
    file.read(reinterpret_cast<char *>(header.data()), static_cast<std::streamsize>(header.size()));
    const auto parsed = fmt::parse_datfile_index(header, file_size);
    const auto *index = std::get_if<fmt::DatfileIndex>(&parsed);
    const auto extent = index ? index->entry(id) : std::nullopt;
    if (!extent) throw std::runtime_error("missing DAT entry " + std::to_string(id));
    std::vector<std::byte> bytes(extent->length);
    file.seekg(static_cast<std::streamoff>(extent->offset));
    if (!file.read(reinterpret_cast<char *>(bytes.data()),
                   static_cast<std::streamsize>(bytes.size()))) {
        throw std::runtime_error("short read on DAT entry " + std::to_string(id));
    }
    return bytes;
}

// Visibility mask evaluator matching tools/track_studio/drive.cpp.
class VisibilityCheck {
  public:
    explicit VisibilityCheck(std::span<const std::byte> course_bytes) {
        auto map = mcr::render::decode_native_visibility_map(course_bytes);
        if (!map) return;
        map_ = std::move(*map);
        const auto word = [&](std::size_t at) -> std::uint32_t {
            if (at + 4U > course_bytes.size()) return 0U;
            std::uint32_t v{};
            std::memcpy(&v, course_bytes.subspan(at, 4U).data(), 4U);
            return v;
        };
        const std::size_t tables = word(20U) + std::size_t{4U} * word(24U);
        if (tables + 8U > course_bytes.size()) return;
        const std::size_t geometry = tables - 0xf8U + word(tables + 4U);
        if (geometry + 0x104U > course_bytes.size()) return;
        const std::size_t heights = geometry + 0x104U + std::size_t{28U} * word(geometry + 0x100U);
        if (heights + 4U > course_bytes.size()) return;
        const std::size_t grid = word(heights);
        const std::size_t end = heights + 4U + std::size_t{4U} * grid * grid;
        if (end + 8U > course_bytes.size()) return;
        origin_x_ = -std::bit_cast<float>(word(end));
        origin_y_ = std::bit_cast<float>(word(end + 4U));
        valid_ = true;
    }

    [[nodiscard]] bool hides(const sim::OriginalVehicleState &car) const noexcept {
        if (!valid_ || !car.car_active) return false;
        const double cy = std::cos(car.yaw), sy = std::sin(car.yaw);
        const double cp = std::cos(-car.pitch), sp = std::sin(-car.pitch);
        const int mask = car.current_layer > 0 ? 4 : 6;
        int covered = 0;
        for (double along : {-0.18, -0.09, 0.0, 0.09, 0.18}) {
            for (double up : {0.02, 0.06, 0.10}) {
                // Local forward + up in car frame (approximating roll=0 as in track_studio).
                const double wx = car.pos_x + along * (cy * cp) + up * (cy * sp);
                const double wy = car.pos_y + along * (sy * cp) + up * (sy * sp);
                const double wz = car.pos_z + along * (-sp) + up * cp;
                const auto px = static_cast<int>(
                    origin_x_ + 199.12127 * (wx + wy));
                const auto py = static_cast<int>(
                    origin_y_ - 68.10348 * (wy - wx) - 264.61744 * wz);
                covered += (code(px, py) & mask) != 0 ? 1 : 0;
            }
        }
        return covered >= 10;
    }

  private:
    [[nodiscard]] int code(int x, int y) const noexcept {
        if (x < 0 || y < 0) return 0;
        const int column = x / 32 - map_.min_x;
        const int row = y / 32 - map_.origin_y;
        if (column < 0 || row < 0 || static_cast<std::size_t>(column) >= map_.stride) return 0;
        const auto i = static_cast<std::size_t>(row) * map_.stride + static_cast<std::size_t>(column);
        if (i >= map_.cells.size()) return 0;
        const auto &cell = map_.cells[i];
        if (cell.code != -1) return cell.code;
        for (const auto &span : cell.spans) {
            if (span.row == y % 32 && (span.start_and_code & 31) <= x % 32 &&
                x % 32 <= (span.end_and_final & 127)) {
                return span.start_and_code >> 5;
            }
        }
        return 0;
    }

    bool valid_{};
    float origin_x_{};
    float origin_y_{};
    mcr::render::NativeVisibilityMap map_;
};

std::uint64_t parse_u64(std::string_view text, std::string_view name) {
    std::uint64_t value{};
    const auto res = std::from_chars(text.data(), text.data() + text.size(), value);
    if (res.ec != std::errc{} || res.ptr != text.data() + text.size()) {
        throw std::runtime_error("invalid unsigned integer for " + std::string(name));
    }
    return value;
}

std::vector<sim::RouteSeam> parse_seams_json(const Json &arr) {
    std::vector<sim::RouteSeam> seams;
    if (!arr.is_array()) return seams;
    for (const auto &item : arr) {
        const auto n = item.get<std::array<float, 8U>>();
        seams.push_back({n[0], n[1], n[2], n[3], n[4], {n[5], n[6], n[7]}});
    }
    return seams;
}

struct Args {
    std::filesystem::path dat_path{"extracted/asphalt-duell/datfile.dat"};
    std::optional<std::filesystem::path> course_file;
    std::optional<std::size_t> course_id;
    std::optional<std::filesystem::path> inputs_path;
    std::optional<std::filesystem::path> meta_path;
    std::optional<std::filesystem::path> league_json;
    std::string track_id;
    std::optional<std::size_t> model;
    std::optional<std::int32_t> variant;
    std::optional<std::size_t> laps;
    std::optional<std::uint64_t> start_sim_tick;
    std::optional<std::uint64_t> total_ticks;
    std::optional<std::filesystem::path> out_telemetry;
    std::optional<std::filesystem::path> out_events;
    std::uint64_t telemetry_stride{6U};
    bool json_output{};
};

void print_usage(std::ostream &out) {
    out << "Usage: mcr_review_replay --dat PATH --inputs PATH\n"
           "       (--course-file PATH | --course N) [--meta PATH]\n"
           "       [--league-json PATH --track-id ID] [--model N] [--variant N]\n"
           "       [--laps N] [--start-sim-tick N] [--total-ticks N]\n"
           "       [--out-telemetry PATH] [--out-events PATH] [--stride N] [--json]\n";
}

Args parse_args(int argc, char **argv) {
    Args args;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        const auto take = [&](std::string_view name) -> std::string_view {
            if (i + 1 >= argc) throw std::runtime_error("missing value for " + std::string(name));
            return argv[++i];
        };
        if (arg == "--help" || arg == "-h") {
            print_usage(std::cout);
            std::exit(0);
        } else if (arg == "--dat") {
            args.dat_path = take(arg);
        } else if (arg == "--course-file") {
            args.course_file = take(arg);
        } else if (arg == "--course") {
            args.course_id = static_cast<std::size_t>(parse_u64(take(arg), arg));
        } else if (arg == "--inputs") {
            args.inputs_path = take(arg);
        } else if (arg == "--meta") {
            args.meta_path = take(arg);
        } else if (arg == "--league-json") {
            args.league_json = take(arg);
        } else if (arg == "--track-id") {
            args.track_id = std::string(take(arg));
        } else if (arg == "--model") {
            args.model = static_cast<std::size_t>(parse_u64(take(arg), arg));
        } else if (arg == "--variant") {
            args.variant = static_cast<std::int32_t>(parse_u64(take(arg), arg));
        } else if (arg == "--laps") {
            args.laps = static_cast<std::size_t>(parse_u64(take(arg), arg));
        } else if (arg == "--start-sim-tick") {
            args.start_sim_tick = parse_u64(take(arg), arg);
        } else if (arg == "--total-ticks") {
            args.total_ticks = parse_u64(take(arg), arg);
        } else if (arg == "--out-telemetry") {
            args.out_telemetry = take(arg);
        } else if (arg == "--out-events") {
            args.out_events = take(arg);
        } else if (arg == "--stride") {
            args.telemetry_stride = std::max<std::uint64_t>(1U, parse_u64(take(arg), arg));
        } else if (arg == "--json") {
            args.json_output = true;
        } else {
            throw std::runtime_error("unknown argument: " + std::string(arg));
        }
    }
    if (!args.inputs_path) throw std::runtime_error("--inputs is required");
    return args;
}

} // namespace

int main(int argc, char **argv) {
    try {
        const Args args = parse_args(argc, argv);

        std::optional<Json> meta;
        if (args.meta_path) {
            const auto text = mcr::platform::read_text(*args.meta_path, 8U << 20U);
            if (!text) throw std::runtime_error("cannot read meta file: " + args.meta_path->string());
            meta = Json::parse(*text);
        }

        std::filesystem::path course_file;
        std::optional<std::size_t> course_id = args.course_id;
        std::size_t model = args.model.value_or(0U);
        std::int32_t variant = args.variant.value_or(0);
        std::size_t laps = args.laps.value_or(1U);
        std::uint64_t start_sim_tick = args.start_sim_tick.value_or(0U);
        std::uint64_t total_ticks = args.total_ticks.value_or(0U);
        std::vector<sim::RouteSeam> seams;
        std::string expected_initial;
        std::string expected_final;
        std::string track_id = args.track_id;

        if (meta) {
            const auto &t = meta->at("track");
            if (track_id.empty()) track_id = t.value("track_id", std::string{});
            if (!args.course_file && !args.course_id) {
                const bool exp = t.value("experimental", false);
                if (exp) {
                    const std::string cf = t.value("course_file", std::string{});
                    if (!cf.empty()) course_file = cf;
                } else {
                    course_id = t.value("course_resource", std::size_t{0U});
                }
            }
            if (!args.laps) laps = t.value("laps", std::size_t{1U});
            if (t.contains("seams")) seams = parse_seams_json(t.at("seams"));
            if (meta->contains("car")) {
                if (!args.model) model = meta->at("car").value("model", std::size_t{0U});
                if (!args.variant) variant = meta->at("car").value("variant", std::int32_t{0});
            }
            if (meta->contains("replay")) {
                const auto &r = meta->at("replay");
                if (!args.start_sim_tick) start_sim_tick = r.value("start_sim_tick", std::uint64_t{0U});
                if (!args.total_ticks) total_ticks = r.value("total_attempt_ticks", std::uint64_t{0U});
                expected_initial = r.value("initial_state_digest", std::string{});
                expected_final = r.value("final_state_digest", std::string{});
            }
        }
        if (args.course_file) course_file = *args.course_file;

        // Allow league.json to override seams / laps (useful after rebuilding tracks!).
        if (args.league_json && !track_id.empty()) {
            const auto text = mcr::platform::read_text(*args.league_json, 4U << 20U);
            if (!text) throw std::runtime_error("cannot read league.json: " + args.league_json->string());
            const auto league = Json::parse(*text);
            for (const auto &series : league.at("series")) {
                for (const auto &entry : series.at("tracks")) {
                    if (entry.value("id", std::string{}) == track_id) {
                        if (!args.laps) laps = entry.value("laps", laps);
                        seams = parse_seams_json(entry.value("seams", Json::array()));
                        if (course_file.empty()) {
                            course_file = args.league_json->parent_path() / (track_id + ".course");
                        }
                    }
                }
            }
        }

        std::vector<std::byte> course_bytes;
        std::size_t course_resource = 0U;
        if (!course_file.empty()) {
            auto bytes = mcr::platform::read_file(course_file, fmt::asphalt_duell_course_max_payload_size);
            if (!bytes) throw std::runtime_error("cannot read course file: " + course_file.string());
            course_bytes = std::move(*bytes);
            course_resource = 1000U;
        } else if (course_id) {
            course_bytes = read_dat_entry(args.dat_path, *course_id);
            course_resource = *course_id;
        } else {
            throw std::runtime_error("specify --course-file, --course, or --meta");
        }

        const auto parsed_course = fmt::decode_asphalt_duell_course_payload(course_bytes);
        const auto *course_view = std::get_if<fmt::AsphaltDuellCoursePayloadView>(&parsed_course);
        if (!course_view) throw std::runtime_error("course decoder rejected the course payload");

        const auto vehicle_res_id = fmt::asphalt_duell_vehicle_model_resource_id(model, variant);
        if (!vehicle_res_id) throw std::runtime_error("invalid model/variant selection");
        const auto vehicle_bytes = read_dat_entry(args.dat_path, *vehicle_res_id);
        const auto parsed_vehicle = fmt::decode_asphalt_duell_mesh_payload(vehicle_bytes);
        const auto *vehicle_view = std::get_if<fmt::AsphaltDuellMeshPayloadView>(&parsed_vehicle);
        if (!vehicle_view) throw std::runtime_error("vehicle mesh decoder rejected the payload");

        const auto collision_world = sim::CourseCollisionWorld::from_course_payload(*course_view);
        auto params = sim::OriginalVehicleParameters::from_model_index(
            model, 2, 2, 0, course_view->course_theme());
        (void)sim::apply_original_model_collision_ellipse(params, *vehicle_view);
        params.model_contact_anchors = sim::original_model_contact_anchors(*vehicle_view);

        const auto slot = course_view->start_slot(1U);
        if (!slot) throw std::runtime_error("course has no Time Trial start slot 1");
        auto car = sim::make_original_vehicle_start_state(*slot, *vehicle_view);
        car.max_health = params.max_health;
        car.current_health = params.max_health;
        car.tick = start_sim_tick;
        const std::uint64_t initial_digest = sim::original_vehicle_state_digest(car);

        auto tt_config = sim::make_time_trial_config(
            *course_view, sim::original_model_start_half_extent(*vehicle_view),
            static_cast<std::int32_t>(laps), params.max_health);
        tt_config.seams = seams;
        sim::TimeTrialSession trial(std::move(tt_config));
        app::ShortcutWarnings shortcuts;
        app::ReviewAnomalyDetector detector;
        VisibilityCheck vis(course_bytes);
        sim::SkidMarkPool skidmarks;
        sim::OriginalSmokePool smoke_pool;
        sim::FunCosmeticRng cosmetic_rng;

        const auto transitions = app::load_review_inputs_file(*args.inputs_path);
        if (total_ticks == 0U && !transitions.empty()) {
            total_ticks = transitions.back().attempt_tick + 120U;
        }

        std::ofstream tel_out;
        if (args.out_telemetry) {
            if (!args.out_telemetry->parent_path().empty())
                std::filesystem::create_directories(args.out_telemetry->parent_path());
            tel_out.open(*args.out_telemetry, std::ios::out | std::ios::trunc);
        }
        std::ofstream ev_out;
        if (args.out_events) {
            if (!args.out_events->parent_path().empty())
                std::filesystem::create_directories(args.out_events->parent_path());
            ev_out.open(*args.out_events, std::ios::out | std::ios::trunc);
        }

        Json events_json = Json::array();
        std::size_t cursor = 0U;
        sim::OriginalVehicleInput current_input{};
        std::uint64_t ticks_executed = 0U;
        bool finished_early = false;

        for (std::uint64_t t = 0U; t < total_ticks; ++t) {
            while (cursor < transitions.size() && transitions[cursor].attempt_tick <= t) {
                const auto &tr = transitions[cursor++];
                current_input = {tr.steering, tr.throttle, tr.buttons};
            }
            const auto raw_input = current_input;
            auto step_input = current_input;
            if (trial.begin_tick()) step_input = {};
            const bool run_physics = trial.pre_step(car, step_input, false, &collision_world);
            if (!sim::step_time_trial_vehicle(run_physics, car, step_input, params, collision_world,
                                              &skidmarks, &smoke_pool, nullptr)) {
                throw std::runtime_error("physics rejected fixed step at tick " + std::to_string(t));
            }
            trial.post_step(car);
            shortcuts.step(trial, car);

            const bool hidden = vis.hides(car);
            const auto sample = app::make_review_tick_sample(
                car, raw_input, &trial, shortcuts.visible(0), hidden, 0U, false, t, "racing", 0.0);
            if (tel_out.is_open() && (t == 0U || t % args.telemetry_stride == 0U)) {
                tel_out << app::review_sample_to_json(sample) << '\n';
            }
            const auto evs = detector.observe(sample);
            for (const auto &ev : evs) {
                const auto dumped = app::review_event_to_json(ev);
                if (ev_out.is_open()) ev_out << dumped << '\n';
                events_json.push_back(Json::parse(dumped));
            }
            car.step_damage_smoke(&cosmetic_rng.state());
            skidmarks.step_lifetimes(1);
            ++ticks_executed;
            if (trial.post_finish_elapsed()) {
                detector.mark_finished(trial.driver().total_ticks);
                finished_early = true;
                break;
            }
        }

        const std::uint64_t final_digest = sim::original_vehicle_state_digest(car);
        const std::string init_str = std::to_string(initial_digest);
        const std::string final_str = std::to_string(final_digest);
        const bool has_expected = !expected_final.empty() && expected_final != "0";
        const bool matches_initial = expected_initial.empty() || expected_initial == init_str;
        const bool matches_final = has_expected ? (final_str == expected_final) : false;

        Json report{
            {"track_id", track_id},
            {"course_resource", course_resource},
            {"course_file", course_file.string()},
            {"course_sha256", course_file.empty() ? std::string{} : app::review_file_sha256_hex(course_file)},
            {"model", model},
            {"variant", variant},
            {"laps", laps},
            {"start_sim_tick", start_sim_tick},
            {"ticks_executed", ticks_executed},
            {"finished", finished_early || trial.finished()},
            {"finish_ticks", trial.finished() ? trial.driver().total_ticks : 0},
            {"initial_state_digest", init_str},
            {"expected_initial_state_digest", expected_initial},
            {"matches_initial_digest", matches_initial},
            {"final_state_digest", final_str},
            {"expected_final_state_digest", expected_final},
            {"matches_recorded_digest", has_expected ? Json(matches_initial && matches_final) : Json(nullptr)},
            {"summary", Json::parse(app::review_summary_to_json(detector.summary()))},
            {"events", events_json},
        };

        if (args.json_output) {
            std::cout << report.dump(2) << '\n';
        } else {
            const auto &s = detector.summary();
            std::cout << "review_replay track=" << (track_id.empty() ? std::to_string(course_resource) : track_id)
                      << " ticks=" << ticks_executed
                      << " finished=" << (report["finished"].get<bool>() ? "yes" : "no")
                      << " crashes=" << s.crashes
                      << " wall_hits=" << s.hard_wall_hits
                      << " landing_jerks=" << s.landing_jerks
                      << " big_air=" << s.big_air_count
                      << " occlusion=" << s.prolonged_occlusion_count
                      << " digest=" << final_str;
            if (has_expected) {
                std::cout << " match=" << (matches_initial && matches_final ? "EXACT" : "DIFF");
            }
            std::cout << '\n';
        }
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "mcr_review_replay: " << error.what() << '\n';
        return 1;
    }
}
