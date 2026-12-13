// Local DAT-backed Versus route and roster smoke runner. It uses the production
// RaceDrivers simulation. The optional P0 assist only derives a human keyboard
// script; the grid keeps P0 human-controlled and the emitted script contains no
// state writes or controller commands.
//
// Examples (after building the core preset):
//   build/core/mcr_versus_tracks /mnt/asphalt/datfile.dat --course 0 --computers 1 --emit-input
//   build/core/mcr_versus_tracks /mnt/asphalt/datfile.dat --all-tracks --computers 7

#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/cpu_driver.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {

using namespace mcr;
using namespace mcr::simulation;

constexpr std::size_t kCourseCount = 35U;
constexpr std::size_t kMaximumComputers = 7U;
constexpr std::size_t kMaximumParticipants = 8U;
constexpr std::uint32_t kDefaultMaximumTicks = 10'000U;
constexpr double kSteeringKeyThreshold = 0.25;
constexpr double kThrottleKeyThreshold = 0.05;

struct Options {
    std::string dat_path;
    std::vector<std::size_t> courses{0U};
    std::size_t computers{1U};
    std::uint32_t max_ticks{kDefaultMaximumTicks};
    CpuDifficulty difficulty{CpuDifficulty::easy};
    std::uint32_t seed{10000}, money{11000}, model{}, laps{1}, upgrade{};
    std::uint32_t pilot_profile{24};
    std::uint32_t pilot_start{};
    std::optional<std::uint32_t> armor;
    std::optional<std::uint32_t> sample_direction;
    bool trace_direction{};
    bool emit_input{};
    bool shim_format{};
};

[[nodiscard]] std::size_t parse_size(std::string_view text, const char* name) {
    std::size_t value{};
    const auto* first = text.data();
    const auto* last = first + text.size();
    const auto [end, error] = std::from_chars(first, last, value);
    if (error != std::errc{} || end != last) {
        throw std::invalid_argument(std::string("invalid ") + name);
    }
    return value;
}

[[nodiscard]] std::uint32_t parse_u32(std::string_view text, const char* name) {
    const auto value = parse_size(text, name);
    if (value > std::numeric_limits<std::uint32_t>::max()) {
        throw std::invalid_argument(std::string("out-of-range ") + name);
    }
    return static_cast<std::uint32_t>(value);
}

[[nodiscard]] Options parse_options(int argc, char** argv) {
    if (argc < 2) throw std::invalid_argument("missing DAT path");
    Options options;
    options.dat_path = argv[1];
    bool all_tracks = false;
    for (int i = 2; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        const auto value = [&](const char* name) -> std::string_view {
            if (i + 1 >= argc) throw std::invalid_argument(std::string("missing value for ") + name);
            return argv[++i];
        };
        if (arg == "--course") {
            all_tracks = false;
            options.courses = {parse_size(value("--course"), "course id")};
        } else if (arg == "--all-tracks") {
            all_tracks = true;
        } else if (arg == "--computers") {
            options.computers = parse_size(value("--computers"), "computer count");
        } else if (arg == "--seed") {
            options.seed = parse_u32(value("--seed"), "seed");
        } else if (arg == "--money") {
            options.money = parse_u32(value("--money"), "money");
        } else if (arg == "--pilot-profile") {
            options.pilot_profile = parse_u32(value("--pilot-profile"), "P0 key generator profile");
        } else if (arg == "--pilot-start") {
            options.pilot_start = parse_u32(value("--pilot-start"), "P0 first allowed input tick");
        } else if (arg == "--model") {
            options.model = parse_u32(value("--model"), "model");
        } else if (arg == "--upgrade") {
            options.upgrade = parse_u32(value("--upgrade"), "upgrade");
        } else if (arg == "--laps") {
            options.laps = parse_u32(value("--laps"), "lap count");
        } else if (arg == "--max-ticks") {
            options.max_ticks = parse_u32(value("--max-ticks"), "maximum tick count");
        } else if (arg == "--difficulty") {
            const auto level = value("--difficulty");
            if (level == "easy") options.difficulty = CpuDifficulty::easy;
            else if (level == "medium") options.difficulty = CpuDifficulty::medium;
            else if (level == "hard") options.difficulty = CpuDifficulty::hard;
            else throw std::invalid_argument("difficulty must be easy, medium or hard");
        } else if (arg == "--armor") {
            options.armor = parse_u32(value("--armor"), "armor");
        } else if (arg == "--sample-direction") {
            options.sample_direction = parse_u32(value("--sample-direction"), "direction tick");
        } else if (arg == "--trace-direction") {
            options.trace_direction = true;
        } else if (arg == "--emit-input") {
            options.emit_input = true;
        } else if (arg == "--format") {
            const auto format = value("--format");
            if (format == "native") options.shim_format = false;
            else if (format == "shim") options.shim_format = true;
            else throw std::invalid_argument("format must be native or shim");
        } else if (arg == "--help" || arg == "-h") {
            std::cout
                << "usage: versus_tracks DAT_PATH [--course N | --all-tracks] "
                   "[--computers 0..7] [--max-ticks N] [--difficulty easy|medium|hard] "
                   "[--seed N] [--pilot-profile 0..63] [--pilot-start TICK] [--money N] "
                   "[--model 0..7] [--upgrade 0..5] [--armor 0..5] [--laps 1..8] "
                   "[--trace-direction] [--sample-direction THROUGH_TICK] [--emit-input] [--format native|shim]\n"
                << "native input lines are: start_tick end_tick mask; mask bits are "
                   "1=accelerate, 2=brake, 4=left, 8=right\n"
                << "shim input lines are: KEY=start:end:0xMASK\n";
            std::exit(0);
        } else {
            throw std::invalid_argument("unknown option: " + std::string(arg));
        }
    }
    if (all_tracks) {
        options.courses.resize(kCourseCount);
        for (std::size_t i = 0; i < kCourseCount; ++i) options.courses[i] = i;
    }
    if (options.courses.empty() || options.computers > kMaximumComputers ||
        options.money < 10000 || options.money > 162000 || options.model > 7 ||
        options.laps < 1 || options.laps > 8 || options.upgrade > 5 || options.armor > 5 ||
        options.pilot_profile > 63 || options.pilot_start >= options.max_ticks ||
        options.max_ticks >= std::uint32_t(std::numeric_limits<std::int32_t>::max()) || (options.emit_input && options.courses.size() != 1U)) {
        throw std::invalid_argument("invalid track, roster, tick limit or input-output combination");
    }
    for (const auto course : options.courses)
        if (course >= kCourseCount) throw std::invalid_argument("course id must be in 0..34");
    return options;
}

class DatReader {
public:
    explicit DatReader(const std::string& path)
        : file_(path, std::ios::binary | std::ios::ate) {
        if (!file_) throw std::runtime_error("cannot open DAT file: " + path);
        const auto end = file_.tellg();
        if (end < 0) throw std::runtime_error("cannot size DAT file");
        size_ = static_cast<std::uint64_t>(end);
        std::array<std::byte, formats::datfile_index_size> header{};
        file_.seekg(0);
        if (!file_.read(reinterpret_cast<char*>(header.data()),
                        static_cast<std::streamsize>(header.size())))
            throw std::runtime_error("cannot read DAT index");
        auto decoded = formats::parse_datfile_index(header, size_);
        const auto* index = std::get_if<formats::DatfileIndex>(&decoded);
        if (!index) throw std::runtime_error("DAT index does not decode");
        index_ = *index;
    }

    [[nodiscard]] std::vector<std::byte> load(std::size_t id, std::size_t max_size) {
        const auto extent = index_.entry(id);
        if (!extent || extent->length > max_size) throw std::runtime_error("invalid DAT resource extent");
        std::vector<std::byte> bytes(extent->length);
        file_.clear();
        file_.seekg(static_cast<std::streamoff>(extent->offset));
        if (!file_.read(reinterpret_cast<char*>(bytes.data()),
                        static_cast<std::streamsize>(bytes.size())))
            throw std::runtime_error("short DAT resource read");
        return bytes;
    }

private:
    std::ifstream file_;
    std::uint64_t size_{};
    formats::DatfileIndex index_{};
};

[[nodiscard]] unsigned keyboard_mask(OriginalVehicleInput input) noexcept {
    unsigned mask = 0U;
    if (input.throttle > kThrottleKeyThreshold) mask |= 0x01U;
    if (input.throttle < -kThrottleKeyThreshold) mask |= 0x02U;
    if (input.steering < -kSteeringKeyThreshold) mask |= 0x04U;
    if (input.steering > kSteeringKeyThreshold) mask |= 0x08U;
    return mask;
}

struct Span {
    std::uint32_t start{};
    std::uint32_t end{};
    unsigned mask{};
};

[[nodiscard]] std::vector<Span> compress_masks(std::span<const unsigned> masks) {
    std::vector<Span> spans;
    unsigned active_mask = 0U;
    std::uint32_t active_start = 0U;
    for (std::size_t tick = 0; tick < masks.size(); ++tick) {
        const auto mask = masks[tick];
        if (mask == active_mask) continue;
        if (active_mask != 0U) {
            spans.push_back({active_start, static_cast<std::uint32_t>(tick), active_mask});
        }
        active_mask = mask;
        active_start = static_cast<std::uint32_t>(tick);
    }
    if (active_mask != 0U) {
        spans.push_back({active_start, static_cast<std::uint32_t>(masks.size()), active_mask});
    }
    return spans;
}

struct RunSummary {
    std::size_t course{};
    std::size_t computers{};
    std::int32_t exit_tick{-1};
    bool race_finished{};
    std::size_t human_place{};
    bool human_finished{};
    std::size_t computer_finishers{}, computers_moved{}, damage{}, pickups{}, fired{}, rear{}, extra{};
    [[nodiscard]] bool complete() const noexcept {
        return human_finished && race_finished && computers_moved == computers;
    }
    std::vector<unsigned> input_masks;
};

[[nodiscard]] RunSummary run_course(DatReader& dat, std::size_t course_id,
                                    const Options& options) {
    const auto computers = options.computers;
    const auto difficulty = options.difficulty;
    const auto max_ticks = options.max_ticks;
    const bool retain_input = options.emit_input;
    auto course_storage = dat.load(course_id, formats::asphalt_duell_course_max_payload_size);
    const auto decoded_course = formats::decode_asphalt_duell_course_payload(course_storage);
    const auto* course = std::get_if<formats::AsphaltDuellCoursePayloadView>(&decoded_course);
    if (!course || !course->has_face_grid || course->checkpoint_segment_count == 0U)
        throw std::runtime_error("course resource failed to decode into a race world");
    auto world = CourseCollisionWorld::from_course_payload(*course);
    auto navigation = build_opponent_course_navigation(*course, world);

    const std::size_t participants = computers + 1U;
    std::array<RaceDriverSetup, kMaximumParticipants> grid{};
    auto roster = make_versus_roster(computers, options.money, options.seed);
    const auto controller_profile = original_cpu_parameters(options.pilot_profile, difficulty);
    if (!controller_profile) throw std::runtime_error("pilot profile is unavailable");
    for (std::size_t i = 0; i < participants; ++i) {
        const auto resource = i ? roster.computers.at(i - 1).vehicle_resource_id
            : formats::asphalt_duell_vehicle_model_resource_id(options.model, 0).value();
        auto storage = dat.load(resource, formats::asphalt_duell_mesh_max_payload_size);
        const auto decoded = formats::decode_asphalt_duell_mesh_payload(storage);
        const auto* mesh = std::get_if<formats::AsphaltDuellMeshPayloadView>(&decoded);
        if (!mesh) throw std::runtime_error("vehicle mesh failed to decode");
        if (i) {
            grid[i] = make_versus_cpu(*course, *mesh, roster.computers[i - 1], difficulty, options.laps);
        } else {
            const auto u = options.upgrade;
            grid[i] = make_race_driver(*course, *mesh, 0, options.model, 0, options.laps,
                OriginalVehicleParameters::from_model_index(options.model, u, u,
                                                            options.armor.value_or(u)));
        }
    }
    RaceDrivers race(world, std::span(grid).first(participants), navigation);
    race.initialize_objects(roster.final_rng_state);
    std::array<bool, kMaximumParticipants> moved{};
    std::array<FunRefillState, kMaximumParticipants> prior{};
    CpuDriver pilot_assist(*controller_profile, race.parameters(0U));
    std::array<RaceRequest, kMaximumParticipants> requests{};
    std::array<CpuVehicle, kMaximumParticipants> vehicles{};
    RunSummary summary{};
    summary.course = course_id;
    summary.computers = computers;
    if (retain_input) summary.input_masks.reserve(max_ticks);

    unsigned held_key_mask = 0U;
    for (std::int32_t tick = -1; tick < static_cast<std::int32_t>(max_ticks); ++tick) {
        for (std::size_t i = 0; i < participants; ++i)
            vehicles[i] = cpu_vehicle(race.car(i), race.parameters(i));
        const bool refresh = tick < 0 || (tick % 4) == 0;
        // P0 receives keys only. A human has no controller to consume +a39,
        // so the keyboard generator must not react to that persistent byte.
        // Leave the actual P0 car and all opponent observations untouched.
        auto keyboard_view = race.observe_cpu(0U);
        keyboard_view.tactics.positive_contact_latched = false;
        const auto assisted = pilot_assist.decide(
            refresh, keyboard_view, std::span(vehicles).first(participants), 0U,
            navigation);

        if (tick >= 0 && (tick % 6) == 0) {
            held_key_mask = race.session(0U).green() && std::uint32_t(tick) >= options.pilot_start
                ? keyboard_mask(assisted) : 0U;
        }
        if (tick >= 0 && retain_input) summary.input_masks.push_back(held_key_mask);
        requests[0].input = original_input_from_drive_keys(
            (held_key_mask & 0x04U) != 0U, (held_key_mask & 0x08U) != 0U,
            (held_key_mask & 0x01U) != 0U, (held_key_mask & 0x02U) != 0U);
        const auto collisions = race.step(std::span(requests).first(participants));
        const bool sample = tick >= 0 && options.sample_direction >= std::uint32_t(tick);
        if (options.trace_direction || sample) {
            for (std::size_t i = 0; i < participants; ++i) {
                const auto& d = race.session(i).driver();
                const auto& car = race.car(i);
                if (!sample && (!options.trace_direction || !car.car_active ||
                    (d.wrong_way_ticks != 1 && d.wrong_way_ticks != 241)))
                    continue;
                double along = 0.;
                if (d.last_segment >= 0) {
                    const auto& line = race.session(i).config().segments.at(d.last_segment);
                    along = (line.x1 - line.x0) * car.vel_y - (line.y1 - line.y0) * car.vel_x;
                }
                std::cerr << std::setprecision(17) << "course=" << course_id
                          << " tick=" << tick << " driver=" << i << " count=" << d.wrong_way_ticks
                          << " segment=" << d.last_segment << " cp=" << d.checkpoint_progress
                          << " lap=" << d.laps_started << " keys=" << (i ? 0 : held_key_mask)
                          << " xyz=" << car.pos_x << ',' << car.pos_y << ',' << car.pos_z
                          << " vx=" << car.vel_x << " vy=" << car.vel_y
                          << " flag=" << d.crossing_flag << " yaw=" << car.yaw
                          << " along=" << along << '\n';
            }
        }
        summary.damage += collisions.damage.size() + race.projectiles().hits().size();
        summary.pickups += race.collected().total();
        for (std::size_t i = 1; i < participants; ++i) {
            const auto& car = race.car(i);
            if (!std::isfinite(car.pos_x) || !std::isfinite(car.pos_y) || !std::isfinite(car.pos_z))
                throw std::runtime_error("nonfinite CPU position");
            const double dx = car.pos_x - grid[i].car.pos_x, dy = car.pos_y - grid[i].car.pos_y;
            if (dx * dx + dy * dy > 1.0) moved[i] = true;
            const auto& current = race.inventory(i);
            for (std::size_t j = 0; j < current.front.size(); ++j)
                summary.fired += current.front[j].remaining < prior[i].front[j].remaining;
            summary.rear += current.rear_remaining < prior[i].rear_remaining;
            summary.extra += current.extra_remaining < prior[i].extra_remaining;
            prior[i] = current;
        }

        if (options.sample_direction &&
            tick == static_cast<std::int32_t>(*options.sample_direction)) break;
        if (tick >= 0 && race.results().race_finished()) {
            summary.exit_tick = tick;
            summary.race_finished = true;
            break;
        }
    }

    summary.human_finished = race.results().place(0U).has_value();
    summary.human_place = race.results().place(0U).value_or(0U);
    for (std::size_t i = 1U; i < participants; ++i)
    {
        summary.computers_moved += moved[i];
        if (race.results().place(i)) ++summary.computer_finishers;
    }
    return summary;
}

void print_summary(std::ostream& out, const RunSummary& summary) {
    out << "course=" << summary.course
        << " computers=" << summary.computers
        << " participants=" << summary.computers + 1U
        << " human_finished=" << (summary.human_finished ? 1 : 0)
        << " human_place=";
    if (summary.human_finished) out << summary.human_place + 1U;
    else out << "unranked";
    out << " computer_finishers=" << summary.computer_finishers << '/' << summary.computers
        << " moved=" << summary.computers_moved << " damage_or_hits=" << summary.damage
        << " pickups=" << summary.pickups << " spent_front=" << summary.fired
        << " spent_rear=" << summary.rear << " spent_extra=" << summary.extra
        << " race_finished=" << (summary.race_finished ? 1 : 0)
        << " exit_tick=" << summary.exit_tick
        << " status=" << (summary.complete() ? "PASS" : "INCOMPLETE")
        << '\n';
}

void emit_spans(const RunSummary& summary, bool shim_format) {
    for (const auto& span : compress_masks(summary.input_masks)) {
        if (shim_format) {
            std::cout << "KEY=" << span.start << ':' << span.end << ":0x"
                      << std::hex << std::setw(2) << std::setfill('0') << span.mask
                      << std::dec << std::setfill(' ') << '\n';
        } else {
            std::cout << span.start << ' ' << span.end << ' ' << span.mask << '\n';
        }
    }
}

} // namespace

int main(int argc, char** argv) try {
    const auto options = parse_options(argc, argv);
    DatReader dat(options.dat_path);
    std::vector<RunSummary> summaries;
    summaries.reserve(options.courses.size());
    for (const auto course : options.courses) {
        auto summary = run_course(dat, course, options);
        summaries.push_back(std::move(summary));
        if (!options.emit_input) print_summary(std::cout, summaries.back());
        else print_summary(std::cerr, summaries.back());
    }
    if (options.emit_input) emit_spans(summaries.front(), options.shim_format);
    const bool all_passed = std::all_of(summaries.begin(), summaries.end(), [](const auto& run) {
        return run.complete();
    });
    return (all_passed || (options.sample_direction &&
                           *options.sample_direction < options.max_ticks)) ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << "versus_tracks: " << error.what() << '\n';
    return 2;
}
