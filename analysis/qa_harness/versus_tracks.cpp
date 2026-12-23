// Local DAT-backed Versus route and roster smoke runner. It uses the production
// RaceDrivers simulation. The optional P0 assist only derives a human keyboard
// script; the grid keeps P0 human-controlled and the emitted script contains no
// state writes or controller commands.
//
// Examples (after building the core preset):
//   build/core/mcr_versus_tracks /mnt/asphalt/datfile.dat --course 0 --computers 1 --emit-input
//   build/core/mcr_versus_tracks /mnt/asphalt/datfile.dat --all-tracks --computers 7

#include "championship_ledger.hpp"
#include "versus_setup.hpp"
#include "mcr/simulation/championship_restore.hpp"
#include "mcr/app/championship_session.hpp"
#include "mcr/lan/checkpoint.hpp"
#include "mcr/simulation/deterministic_math.hpp"
#include "mcr/app/frontend_profile.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/cpu_driver.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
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

enum class CpuProbe { none, recorded, live };

struct ProfileControl {
    std::size_t row;
    std::uint32_t profile;
};

struct Options {
    std::string dat_path;
    std::vector<std::size_t> courses{0U};
    std::size_t computers{1U};
    std::uint32_t max_ticks{kDefaultMaximumTicks};
    CpuDifficulty difficulty{CpuDifficulty::easy};
    std::uint32_t seed{10000}, money{11000}, model{}, laps{1}, upgrade{};
    std::uint32_t pilot_profile{24};
    std::uint32_t pilot_start{};
    std::array<std::optional<std::uint32_t>,
               championship_leagues * championship_races_per_league> season_starts{};
    std::optional<std::uint32_t> armor;
    std::optional<std::uint32_t> sample_direction;
    CpuProbe cpu_probe{};
    std::optional<ProfileControl> profile_control;
    bool championship{};
    bool season{};
    std::size_t local_seats{};
    std::size_t moon_trade{};
    bool sample_objects{};
    std::string promotion;
    std::filesystem::path checkpoints;
    std::filesystem::path ledger;
    std::filesystem::path league_record;
    bool whole_season{};
    bool lan_pilot{};
    bool shared_math{};
    std::uint32_t resume_check{};
    std::filesystem::path digests;
    std::optional<std::size_t> retire_slot;
    bool stock{};
    bool trace_direction{};
    bool prepared_lunar_resource{};
    bool trace_finish{};
    std::optional<std::uint32_t> cancel_after;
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
        } else if (arg == "--record-league" || arg == "--record-season") {
            if (!options.league_record.empty()) throw std::invalid_argument("duplicate journal");
            options.league_record = value("--record-league or --record-season");
            if (options.league_record.empty()) throw std::invalid_argument("missing journal path");
            options.whole_season = arg == "--record-season";
        } else if (arg == "--lan-pilot") {
            options.lan_pilot = true;
        } else if (arg == "--shared-math") {
            options.shared_math = true;
        } else if (arg == "--resume-check") {
            options.resume_check = parse_u32(value("--resume-check"), "resume interval");
        } else if (arg == "--digests") {
            options.digests = value("--digests");
        } else if (arg == "--retire-slot") {
            options.retire_slot = parse_size(value("--retire-slot"), "profile slot");
        } else if (arg == "--cancel-after") {
            options.cancel_after = parse_u32(value("--cancel-after"), "cancellation boundary");
        } else if (arg == "--stock") {
            options.stock = true;
        } else if (arg == "--record-promotions") {
            options.checkpoints = value("--record-promotions");
        } else if (arg == "--load-promotion") {
            options.promotion = value("--load-promotion");
        } else if (arg == "--sample-objects") {
            options.sample_objects = true;
        } else if (arg == "--championship") {
            options.championship = true;
        } else if (arg == "--profile-control") {
            if (options.profile_control) throw std::invalid_argument("duplicate profile control");
            options.profile_control = ProfileControl{
                parse_size(value("--profile-control"), "CPU row"),
                parse_u32(value("--profile-control"), "trial profile")};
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
        } else if (arg == "--pilot-start-at") {
            const auto race = parse_size(value("--pilot-start-at"), "race number");
            if (!race || race > options.season_starts.size() || options.season_starts[race - 1])
                throw std::invalid_argument("expected a unique season race number in 1..80");
            options.season_starts[race - 1] =
                parse_u32(value("--pilot-start-at"), "first allowed input tick");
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
        } else if (arg == "--trade-at-moon") {
            options.moon_trade = parse_size(value("--trade-at-moon"), "trade-in model");
        } else if (arg == "--local-season") {
            options.championship = options.season = true;
            options.local_seats = parse_size(value("--local-season"), "local seats");
            if (!options.local_seats || options.local_seats > app::frontend_local_player_limit)
                throw std::invalid_argument("expected one through four local players");
        } else if (arg == "--season") {
            options.championship = options.season = true;
        } else if (arg == "--replay-cpus" || arg == "--trace-cpus") {
            if (options.cpu_probe != CpuProbe::none)
                throw std::invalid_argument("select one CPU probe");
            options.cpu_probe = arg == "--replay-cpus" ? CpuProbe::recorded : CpuProbe::live;
        } else if (arg == "--prepared-lunar-resource") {
            options.prepared_lunar_resource = true;
        } else if (arg == "--ledger") {
            options.ledger = value("--ledger");
        } else if (arg == "--trace-finish") {
            options.trace_finish = true;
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
            std::cout << "usage: versus_tracks DAT_PATH [--course N | --all-tracks] "
                         "[--lan-pilot [--retire-slot N]] [--record-promotions NEW_DIR] "
                         "[--load-promotion PROFILE] "
                         "[--record-league PATH | --record-season PATH] [--cancel-after UPDATES] "
                         "[--stock] [--ledger PATH] [--shared-math] [--digests PATH] [--resume-check TICKS] "
                         "[--championship | --season | --local-season 1..4] [--trade-at-moon 1..7] "
                         "[--computers 0..7] [--max-ticks N] [--difficulty easy|medium|hard] "
                         "[--seed N] [--pilot-profile 0..63] [--pilot-start TICK] "
                         "[--pilot-start-at RACE TICK] [--money N] "
                         "[--model 0..7] [--upgrade 0..5] [--armor 0..5] [--laps 1..8] "
                         "[--prepared-lunar-resource] [--trace-direction] [--trace-finish] "
                         "[--sample-direction THROUGH_TICK] "
                         "[--replay-cpus | --trace-cpus] [--emit-input] [--format native|shim]\n"
                      << "CPU replay reads tick row steering throttle buttons clear_contact from "
                         "stdin, starting at tick -1\n"
                      << "native input lines are: start_tick end_tick mask; mask bits are "
                         "1=accelerate, 2=brake, 4=left, 8=right\n"
                      << "shim input lines are: KEY=start:end:0xMASK\n";
            std::exit(0);
        } else {
            throw std::invalid_argument("unknown option: " + std::string(arg));
        }
    }
    const auto count = options.championship ? championship_leagues * 5 : kCourseCount;
    if (options.championship) {
        options.computers = 7;
        options.laps = app::ChampionshipSession::laps;
    }
    if (all_tracks) {
        options.courses.resize(count);
        for (std::size_t i = 0; i < count; ++i) options.courses[i] = i;
    }
    if (options.cpu_probe != CpuProbe::none &&
        (!options.championship || !options.sample_direction || options.courses.size() != 1 ||
         *options.sample_direction >= options.max_ticks || options.emit_input ||
         options.trace_finish || options.cancel_after || !options.league_record.empty()))
        throw std::invalid_argument("CPU probe requires one sampled Championship launch");
    if (const auto control = options.profile_control; control &&
        (!options.championship || options.season || options.emit_input || options.sample_direction ||
         !options.promotion.empty() || control->row < 1 || control->row > kMaximumComputers ||
         control->profile >= 64))
        throw std::invalid_argument("profile control requires a standalone Championship CPU row and profile 0..63");
    if (options.prepared_lunar_resource &&
        (!options.championship || options.promotion.empty() || !options.sample_direction ||
         options.courses.size() != 1 || options.courses.front() < 36))
        throw std::invalid_argument("prepared resource requires League H and course 36..39");
    if (!options.league_record.empty() &&
        (!options.season || options.emit_input || options.sample_direction || options.moon_trade))
        throw std::invalid_argument("a journal requires a season without a probe or trade");
    if (options.lan_pilot && (!options.whole_season || options.local_seats < 2))
        throw std::invalid_argument("--lan-pilot requires a multiplayer season journal");
    if (options.retire_slot && (!options.lan_pilot || *options.retire_slot >= options.local_seats))
        throw std::invalid_argument("--retire-slot needs a LAN pilot's profile");
    if (!options.ledger.empty() && options.ledger == options.league_record)
        throw std::invalid_argument("journal and ledger need separate outputs");
    if (options.cancel_after && (options.league_record.empty() || options.whole_season ||
        !*options.cancel_after || *options.cancel_after >= options.max_ticks))
        throw std::invalid_argument("--cancel-after requires a league journal and an in-race boundary");
    if (options.stock && options.league_record.empty())
        throw std::invalid_argument("--stock requires a league or season journal");
    if (!options.ledger.empty() && ((!options.emit_input && options.league_record.empty()) || !options.season))
        throw std::invalid_argument("--ledger requires a Championship input replay");
    if (!options.checkpoints.empty() && (!options.season || options.local_seats || options.emit_input))
        throw std::invalid_argument("record promotions only for Single Player seasons");
    if (options.moon_trade > 7 || (options.moon_trade && !options.season))
        throw std::invalid_argument("trade-in is available only in season runs");
    if (options.season && (options.courses != std::vector<std::size_t>{0U} || options.model ||
                           options.upgrade || options.armor ||
                           (!options.promotion.empty() && (options.local_seats || options.emit_input)) ||
                           (options.sample_direction && (!options.local_seats || options.moon_trade ||
                                                         *options.sample_direction >= options.max_ticks)) ||
                           (options.emit_input && options.sample_direction)))
        throw std::invalid_argument("--season owns course, stock purchase and upgrade progression");
    for (const auto start : options.season_starts)
        if (start && (!options.whole_season || *start >= options.max_ticks))
            throw std::invalid_argument("--pilot-start-at requires a season journal and an in-range tick");
    if (options.courses.empty() || options.computers > kMaximumComputers ||
        options.money < 10000 || options.money > 162000 || options.model > 7 ||
        options.laps < 1 || options.laps > 8 || options.upgrade > 5 || options.armor > 5 ||
        options.pilot_profile > 63 || options.pilot_start >= options.max_ticks ||
        options.max_ticks >= std::uint32_t(std::numeric_limits<std::int32_t>::max()) || (options.emit_input && options.courses.size() != 1U)) {
        throw std::invalid_argument("invalid track, roster, tick limit or input-output combination");
    }
    for (const auto course : options.courses)
        if (course >= count) throw std::invalid_argument("course outside selected mode");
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

using LocalKeys = std::array<std::vector<unsigned>, app::frontend_local_player_limit>;

struct RunSummary {
    std::size_t course{};
    std::size_t computers{}, humans{1};
    std::int32_t exit_tick{-1};
    bool race_finished{};
    bool cancelled{};
    std::size_t human_place{};
    bool human_finished{};
    std::size_t computer_finishers{}, computers_moved{}, damage{}, pickups{}, fired{}, rear{}, extra{};
    [[nodiscard]] bool complete() const noexcept {
        return human_finished && race_finished && computers_moved == computers;
    }
    LocalKeys input_masks;
};

void load_promotion(const std::string& path, app::FrontendNavigationState& state) {
    std::ifstream file(path, std::ios::binary);
    formats::AsphaltDuellSaveFile::Bytes bytes;
    if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size()) || file.peek() != EOF)
        throw std::runtime_error("invalid promotion profile");
    app::load_frontend_profile(formats::AsphaltDuellSaveFile::load(bytes).value(), state);
}

// Preserve the CPU role, equipment and four-tick refresh. The recorded
// latch replaces only the decision source. RaceDrivers consumes the rear
// acknowledgement on refresh and validates the contact clear and inputs.
void read_cpu_command(std::istream& stream, int tick, std::size_t row, RaceRequest& request) {
    int recorded_tick{};
    std::size_t recorded_row{};
    auto& input = request.input;
    if (!(stream >> recorded_tick >> recorded_row >> input.steering >> input.throttle
                 >> input.buttons >> request.clear_contact) ||
        recorded_tick != tick || recorded_row != row)
        throw std::runtime_error("missing or misordered CPU command at tick " +
                                 std::to_string(tick) + " row " + std::to_string(row));
}

[[nodiscard]] RunSummary run_course(DatReader& dat, std::size_t course_id,
                                    const Options& options, app::RaceLaunch* launch = nullptr,
                                    const LocalKeys* replay = nullptr, std::ostream* ledger = nullptr,
                                    unsigned match = 1) {
    const auto computers = options.computers;
    const auto difficulty = options.difficulty;
    const auto max_ticks = options.max_ticks;
    const bool retain_input = options.emit_input || !options.league_record.empty();
    auto course_storage = dat.load(course_id, formats::asphalt_duell_course_max_payload_size);
    const auto decoded_course = formats::decode_asphalt_duell_course_payload(course_storage);
    const auto* course = std::get_if<formats::AsphaltDuellCoursePayloadView>(&decoded_course);
    if (!course || !course->has_face_grid || course->checkpoint_segment_count == 0U)
        throw std::runtime_error("course resource failed to decode into a race world");
    auto world = CourseCollisionWorld::from_course_payload(*course);
    auto navigation = build_opponent_course_navigation(*course, world);

    const std::size_t participants = computers + 1U;
    std::array<RaceDriverSetup, kMaximumParticipants> grid{};
    OriginalVersusCpuRoster roster;
    VersusGridState starts;
    const bool recorded = options.cpu_probe == CpuProbe::recorded;
    const bool trace_cpus = options.cpu_probe == CpuProbe::live;
    const bool trace_setup = trace_cpus ||
                             (options.championship && options.sample_direction && !launch && !recorded);
    std::vector<OriginalVersusSetupDraw> provisional;
    std::optional<app::ChampionshipParticipant> restored_player;
    auto* campaign = launch ? &launch->record.championship.value() : nullptr;
    qa::CircuitGrid resources{};
    qa::CircuitPickups pickups{};
    if (campaign) {
        if (ledger && !options.whole_season)
            qa::circuit_accounts(*ledger, replay || match == 11 ? 2 : 0, *campaign);
        starts = campaign->starts;
        roster.final_rng_state = campaign->objects_rng;
    } else if (options.championship) {
        app::FrontendNavigationState state;
        state.player_emblems[0] = 0;
        state.championship_difficulty = static_cast<app::ChampionshipDifficulty>(
            static_cast<unsigned>(difficulty) + 1);
        if (!options.promotion.empty()) load_promotion(options.promotion, state);
        auto game = options.promotion.empty()
            ? app::ChampionshipSession::create(state, options.seed)
            : app::ChampionshipSession::restore(state, options.seed);
        if (!options.promotion.empty()) {
            if (game.course() != (options.prepared_lunar_resource ? 35U : course_id) ||
                game.progress.difficulty != difficulty)
                throw std::runtime_error("promotion does not match course or difficulty");
            // Use the same human loadout as a full season. Earned saves
            // may have upgraded since the initial purchase.
            restored_player = game.participants.front();
        }
        if (trace_setup && !options.promotion.empty()) {
            // Production retains only the loaded roster. Recover the temporary
            // rows for the setup trace without consuming the live RNG again.
            auto loaded = original_championship_restore(
                *state.saved_championships.at(state.selected_driver_slot).roster, options.seed);
            if (!loaded || loaded->rng_state_after != game.objects_rng)
                throw std::runtime_error("inconsistent provisional CPU setup");
            provisional = std::move(loaded->provisional_setup_draws);
        }
        starts = game.starts;
        game.prepare_cpus();
        for (const auto& participant : game.participants)
            if (participant.cpu) roster.computers.push_back(*participant.cpu);
        roster.final_rng_state = game.objects_rng;
    } else {
        roster = make_versus_roster(computers, options.money, options.seed);
    }
    const auto controller_profile = original_cpu_parameters(options.pilot_profile, difficulty);
    const auto pilot_start = options.whole_season
        ? options.season_starts.at(match - 1).value_or(options.pilot_start)
        : options.pilot_start;
    if (!controller_profile) throw std::runtime_error("pilot profile is unavailable");
    for (std::size_t i = 0; i < participants; ++i) {
        const auto* row = campaign ? &campaign->participants[i]
                                   : (i == 0 && restored_player ? &*restored_player : nullptr);
        const auto* cpu = row ? (row->cpu ? &*row->cpu : nullptr)
                              : (i ? &roster.computers.at(i - 1) : nullptr);
        const auto paint = row ? row->paint : 0U;
        const auto model = row ? row->car.model : options.model;
        const auto resource = cpu ? cpu->vehicle_resource_id
            : formats::asphalt_duell_vehicle_model_resource_id(model, paint).value();
        resources[i] = static_cast<std::int32_t>(resource);
        if (options.championship && options.sample_direction)
            std::cout << "driver=" << i << " resource=" << resource << " profile="
                      << (cpu ? int(cpu->profile_id) : -1)
                      << " laps=" << options.laps << '\n';
        auto storage = dat.load(resource, formats::asphalt_duell_mesh_max_payload_size);
        const auto decoded = formats::decode_asphalt_duell_mesh_payload(storage);
        const auto* mesh = std::get_if<formats::AsphaltDuellMeshPayloadView>(&decoded);
        if (!mesh) throw std::runtime_error("vehicle mesh failed to decode");
        if (cpu) {
            grid[i] = make_versus_cpu(*course, *mesh, *cpu, difficulty, options.laps, starts);
            if (recorded) grid[i].controller.reset();
            if (trace_cpus && campaign) roster.computers.push_back(*cpu);
        } else {
            const auto u = options.upgrade;
            const auto* car = row ? &row->car : nullptr;
            grid[i] = make_race_driver(*course, *mesh, i, model, paint, options.laps,
                OriginalVehicleParameters::from_model_index(model, car ? car->motor : u,
                    car ? car->tires : u, car ? car->armor : options.armor.value_or(u),
                    course->course_theme()), starts);
        }
    }
    // Prepared control only. The same driver buys the same car on the same
    // grid. Replace the controller parameters after all shopping draws.
    if (const auto control = options.profile_control)
        grid[control->row].controller = original_cpu_parameters(control->profile, difficulty).value();
    RaceDrivers race(world, std::span(grid).first(participants), navigation);
    // A second race over the same grid takes over the first one's state every
    // few ticks and must then reach every following state on its own.
    std::optional<RaceDrivers> twin;
    std::chrono::nanoseconds adopting{};
    std::uint32_t adoptions{};
    if (options.resume_check) twin.emplace(world, std::span(grid).first(participants), navigation);
    // One line per update: tick, the LAN peers' digest of the whole state, then
    // the position of every car. Two processors must write the same file.
    std::ofstream digests;
    if (!options.digests.empty()) {
        digests.open(options.digests, std::ios::out | std::ios::app | std::ios::binary);
        if (!digests) throw std::runtime_error("cannot open digest file");
        digests << "course " << course_id << '\n' << std::hexfloat;
    }
    if (trace_setup) std::cout << std::setprecision(17);
    if (trace_setup) {
        for (const auto& draw : provisional) qa::emit_setup_draw(draw);
        roster.final_rng_state = qa::trace_versus_setup(race, roster);
    } else if (ledger) {
        qa::trace_versus_objects(race, roster.final_rng_state, *ledger);
    } else {
        race.initialize_objects(roster.final_rng_state);
    }
    if (trace_setup) {
        qa::emit_live_roster(race, grid, roster);
        qa::emit_versus_equipment(-2, race, grid);
    }
    if (trace_cpus) {
        for (std::size_t i = 0; i < participants; ++i)
            if (grid[i].controller) qa::emit_cpu_parameters(i, *grid[i].controller);
    }
    std::array<bool, kMaximumParticipants> moved{};
    std::array<FunRefillState, kMaximumParticipants> prior{};
    std::array<std::optional<CpuDriver>, kMaximumParticipants> pilots;
    std::size_t first_human = participants;
    for (std::size_t i = 0; i < participants; ++i) {
        if (grid[i].computer_controlled) continue;
        first_human = std::min(first_human, i);
        pilots[i].emplace(*controller_profile, race.parameters(i));
    }
    std::array<RaceRequest, kMaximumParticipants> requests{};
    std::array<CpuVehicle, kMaximumParticipants> vehicles{};
    RunSummary summary{};
    summary.course = course_id;
    summary.humans = std::count_if(pilots.begin(), pilots.end(),
                                   [](const auto& pilot) { return pilot.has_value(); });
    summary.computers = participants - summary.humans;
    if (retain_input)
        for (std::size_t seat = 0; seat < summary.humans; ++seat)
            summary.input_masks.at(seat).reserve(max_ticks);
    // A replay is per local seat. The next grid can place that driver in
    // another starting slot, without changing its owner.
    std::array<std::size_t, kMaximumParticipants> seat_for_row{};
    if (launch)
        for (std::size_t seat = 0; seat < summary.humans; ++seat)
            seat_for_row.at(launch->record.local_inputs.at(seat).race_row) = seat;

    std::array<unsigned, kMaximumParticipants> held_keys{};
    std::optional<std::int32_t> control_finish;
    for (std::int32_t tick = -1; tick < static_cast<std::int32_t>(max_ticks); ++tick) {
        for (std::size_t i = 0; i < participants; ++i)
            vehicles[i] = cpu_vehicle(race.car(i), race.parameters(i));
        const bool refresh = tick < 0 || (tick % 4) == 0;
        // A keyboard driver has no controller to consume +a39. Clear it
        // only in the pilot observation, leaving the live car untouched.
        for (std::size_t i = 0; i < participants; ++i) {
            if (!pilots[i]) {
                if (recorded) read_cpu_command(std::cin, tick, i, requests[i]);
                if (trace_cpus) qa::emit_live_observation(tick, i, race);
                continue;
            }
            auto view = race.observe_cpu(i);
            view.tactics.positive_contact_latched = false;
            const auto assisted = pilots[i]->decide(
                refresh, view, std::span(vehicles).first(participants), i, navigation);
            if (options.lan_pilot) {
                // Generate keyboard spans for a later replay. Only the
                // headless producer can observe driver decisions. The
                // desktop peers receive four-tick commands through MCRL.
                requests[i].network = true;
                if (!refresh)
                    continue;
                if (options.retire_slot &&
                    launch->record.local_inputs[seat_for_row[i]].profile_slot ==
                        *options.retire_slot && tick >= 760) {
                    // Desktop script opens the shared panel on this input
                    // boundary, selects Surrender and resumes normally.
                    requests[i].retire = true;
                    held_keys[i] = 0;
                    continue;
                }
            } else if (!app::championship_input_sample_tick(tick))
                continue;
            const auto mask = replay && tick >= 0
                ? replay->at(seat_for_row[i]).at(static_cast<std::size_t>(tick))
                : race.session(i).green() && std::uint32_t(tick) >= pilot_start
                      ? keyboard_mask(assisted) : 0U;
            held_keys[i] = mask;
            requests[i].input = original_input_from_drive_keys(
                (mask & 0x04U) != 0U, (mask & 0x08U) != 0U,
                (mask & 0x01U) != 0U, (mask & 0x02U) != 0U);
        }
        if (tick >= 0 && retain_input)
            for (std::size_t i = 0; i < participants; ++i)
                if (pilots[i]) summary.input_masks.at(seat_for_row[i]).push_back(held_keys[i]);
        if (options.trace_finish) qa::emit_versus_finish(tick, race);
        const auto places = ledger ? qa::circuit_places(race) : qa::CircuitGrid{};
        if (twin && tick >= 0 && tick % static_cast<int>(options.resume_check) == 0) {
            const auto begin = std::chrono::steady_clock::now();
            twin->resume_from(race);
            adopting += std::chrono::steady_clock::now() - begin;
            ++adoptions;
        }
        const auto collisions = race.step(std::span(requests).first(participants));
        if (twin && tick >= 0) {
            const auto repeated = twin->step(std::span(requests).first(participants));
            lan::Checkpoint expected, actual;
            expected.circuit(race);
            expected.contacts(collisions);
            actual.circuit(*twin);
            actual.contacts(repeated);
            if (expected.digest() != actual.digest())
                throw std::runtime_error("resumed race diverged at tick " + std::to_string(tick));
        }
        if (options.lan_pilot || digests.is_open())
            race.publish_render_anchors();
        if (digests.is_open()) {
            lan::Checkpoint check;
            check.circuit(race);
            check.contacts(collisions);
            digests << tick << ' ' << std::hex << check.digest() << std::dec;
            for (std::size_t i = 0; i < participants; ++i)
                digests << ' ' << race.car(i).pos_x << ' ' << race.car(i).pos_y;
            digests << '\n';
        }
        if (options.profile_control && !control_finish && race.results().place(options.profile_control->row))
            control_finish = tick;
        if (ledger && tick >= 0) {
            qa::circuit_tick(*ledger, course_id, tick, race, places, resources, *campaign);
            pickups.observe(*ledger, match, tick, race);
        }
        if (trace_setup) {
            for (std::size_t i = 0; i < participants; ++i)
                if (!pilots[i]) qa::emit_circuit_decision(tick, i, race.decision(i));
            qa::emit_versus_equipment(tick, race, grid);
            if (options.sample_objects && tick >= 0) {
                std::cout << std::setprecision(17);
                qa::emit_circuit_objects(tick, race);
            }
        }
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
                          << " lap=" << d.laps_started << " keys=" << held_keys[i]
                          << " xyz=" << car.pos_x << ',' << car.pos_y << ',' << car.pos_z
                          << " vx=" << car.vel_x << " vy=" << car.vel_y
                          << " flag=" << d.crossing_flag << " yaw=" << car.yaw
                          << " along=" << along << '\n';
            }
        }
        summary.damage += collisions.damage.size() + race.projectiles().hits().size();
        summary.pickups += race.collected().total();
        for (std::size_t i = 0; i < participants; ++i) {
            if (pilots[i]) continue;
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

        if (options.championship && options.sample_direction &&
            tick == static_cast<std::int32_t>(*options.sample_direction)) break;
        if (tick >= 0 && race.results().race_finished()) {
            summary.exit_tick = tick;
            summary.race_finished = true;
            break;
        }
        if (options.cancel_after && tick + 1 == static_cast<std::int32_t>(*options.cancel_after)) {
            summary.exit_tick = tick;
            summary.cancelled = true;
            break;
        }
    }

    if (recorded && !(std::cin >> std::ws).eof())
        throw std::runtime_error("trailing CPU commands");
    if (const auto control = options.profile_control) {
        const auto row = control->row;
        const auto& original = roster.computers.at(row - 1);
        const auto place = race.results().place(row);
        std::cout << "prepared_profile_control course=" << course_id << " row=" << row
                  << " original=" << original.profile_id << " profile=" << control->profile
                  << " resource=" << resources[row] << " finish_tick=" << control_finish.value_or(-1)
                  << " place=" << (place ? *place + 1 : 0) << '\n';
    }
    if (campaign && (summary.race_finished || summary.cancelled)) {
        campaign->objects_rng = roster.final_rng_state;
        for (const auto& [standing, award] : race.circuit_results(campaign->starts))
            launch->record.circuit_finish.push_back({standing.participant, award, "CPU"});
    }
    if (adoptions)
        std::cerr << "resumed " << adoptions << " times, "
                  << adopting.count() / adoptions / 1000 << " us each\n";
    summary.human_finished = race.results().place(first_human).has_value();
    summary.human_place = race.results().place(first_human).value_or(0U);
    for (std::size_t i = 0; i < participants; ++i) {
        if (pilots[i]) continue;
        summary.computers_moved += moved[i];
        if (race.results().place(i)) ++summary.computer_finishers;
    }
    return summary;
}

void print_summary(std::ostream& out, const RunSummary& summary) {
    out << "course=" << summary.course
        << " computers=" << summary.computers
        << " participants=" << summary.computers + summary.humans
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
        << " status=" << (summary.cancelled ? "CANCELLED" : summary.complete() ? "PASS" : "INCOMPLETE")
        << '\n';
}

void emit_spans(const RunSummary& summary, bool shim_format, std::ostream& output = std::cout) {
    constexpr std::array channels{"KEY=", "P1KEY=", "P2KEY=", "P3KEY="};
    for (std::size_t seat = 0; seat < summary.humans; ++seat) {
        for (const auto& span : compress_masks(summary.input_masks.at(seat))) {
            if (shim_format) {
                // P3KEY is logical. championship_local encodes it on the two spare key pairs.
                output << channels.at(seat) << span.start << ':' << span.end << ":0x"
                          << std::hex << std::setw(2) << std::setfill('0') << span.mask
                          << std::dec << std::setfill(' ') << '\n';
            } else {
                if (summary.humans > 1) output << seat << ' ';
                output << span.start << ' ' << span.end << ' ' << span.mask << '\n';
            }
        }
    }
}

// Campaign endurance check. The only aid is the same keyboard pilot
// used by the course sweep. No injected finishes, car levels or balances.
bool run_season(DatReader& dat, const Options& options) {
    using namespace app;
    using A = FrontendAction;
    using S = FrontendScreen;
    FrontendNavigationState state;
    state.driver_names = {"Alpha", "Bravo", "Charlie", "Delta"};
    state.selected_driver_slot = 0;
    state.player_emblems = {0, 1, 2, 3};
    state.split_championship = options.local_seats != 0U;
    state.local_player_count = static_cast<std::uint8_t>(std::max<std::size_t>(1, options.local_seats));
    for (std::uint8_t i = 1; i < state.local_player_count; ++i)
        state.other_player_slots.at(i - 1) = i;
    state.screen = S::championship_options;
    const auto act = [&](A action) { (void)apply_frontend_action(state, action); };
    constexpr std::array levels{A::select_championship_easy, A::select_championship_medium,
                                A::select_championship_hard};
    const auto level = static_cast<std::size_t>(options.difficulty);
    if (options.promotion.empty()) {
        act(levels.at(level));
        act(A::confirm_championship_options);
    } else {
        load_promotion(options.promotion, state);
        state.screen = S::main_menu;
        act(A::open_single_player);
        act(A::confirm_selected_driver);
        if (state.single_player_choice != SinglePlayerChoice::load_championship)
            throw std::runtime_error("expected driver 0 promotion");
        act(A::confirm_single_player_setup);
        if (state.screen != S::championship_menu || state.championship_league == 0 ||
            static_cast<std::size_t>(state.championship_difficulty) != level + 1)
            throw std::runtime_error("mismatched promotion or difficulty");
    }
    if (!options.checkpoints.empty() && !std::filesystem::create_directory(options.checkpoints))
        throw std::runtime_error("expected a new checkpoint directory");
    std::ofstream journal;
    if (!options.league_record.empty()) {
        journal.exceptions(std::ios::failbit | std::ios::badbit);
        journal.open(options.league_record, std::ios::out | std::ios::trunc | std::ios::binary);
    }
    std::ofstream trace;
    if (!options.ledger.empty()) {
        trace.open(options.ledger, std::ios::out | std::ios::trunc | std::ios::binary);
        if (!trace) throw std::runtime_error("cannot open ledger");
    }
    auto* ledger = trace.is_open() ? &trace : nullptr;
    // The whole-season journal includes the sparse accounts, even when no
    // dense vehicle trace was requested. Never emit those accounts twice.
    auto* accounts = options.whole_season ? &journal : ledger;
    RaceSession session;
    session.begin_championship(state, options.seed);
    // Emit each CPU's original draws once, at creation. Visiting the
    // shop consumes a saved queue and does not roll a new one each race.
    std::array<int, 8> profiles{};
    profiles.fill(-1);
    const auto trace_created = [&] {
        if (!ledger) return;
        const auto& game = session.championship().value();
        for (std::size_t i = 0; i < game.participants.size(); ++i) {
            const auto& cpu = game.participants[i].cpu;
            if (!cpu || profiles[i] == int(cpu->profile_id)) continue;
            qa::emit_cpu_setup(*cpu, *ledger);
            profiles[i] = int(cpu->profile_id);
        }
    };
    if (ledger && !options.promotion.empty()) {
        auto loaded = original_championship_restore(
            *state.saved_championships.at(state.selected_driver_slot).roster, options.seed);
        if (!loaded || loaded->rng_state_after != session.championship()->objects_rng)
            throw std::runtime_error("inconsistent restored setup");
        for (const auto& draw : loaded->provisional_setup_draws) qa::emit_setup_draw(draw, *ledger);
    }
    trace_created();
    for (unsigned index = state.championship_league * 10U; index < championship_leagues * 10U; ++index) {
        if (journal.is_open()) journal << "C," << index << ',' << +state.local_player_count << '\n';
        for (unsigned seat = 0; seat < state.local_player_count; ++seat) {
            if (!index) act(A::buy_selected_vehicle);
            if (state.screen != S::championship_menu || state.local_turn != seat)
                throw std::runtime_error("expected the next Championship garage");
            if (options.stock) {
                act(A::start_championship);
                continue;
            }
            // Use normal selector and garage actions. No injected purchases.
            const bool trade = options.moon_trade && state.championship_race == 0 &&
                               state.championship_league == championship_leagues - 1;
            if (trade) {
                act(A::open_championship_car_selector);
                for (std::size_t model = 0; model < options.moon_trade; ++model)
                    act(A::vehicle_next);
                act(A::buy_selected_vehicle);
                if (state.screen != S::championship_menu || state.loadout.model != options.moon_trade)
                    throw std::runtime_error("Moon trade-in failed");
            }
            act(A::open_championship_garage);
            for (int purchase = 0; purchase < (trade ? 15 : 1); ++purchase) {
                const auto prior = state.championship_credits;
                const auto upgrade = state.loadout.motor < 5 ? A::garage_slot_motor
                    : state.loadout.tires < 5 ? A::garage_slot_tire : A::garage_slot_armor;
                act(upgrade);
                if (state.funds_dialog_open) act(A::dismiss_funds_dialog);
                if (state.championship_credits == prior) break;
                if (journal.is_open())
                    journal << "U," << seat << ',' << (upgrade == A::garage_slot_motor ? "motor"
                        : upgrade == A::garage_slot_tire ? "tires" : "armor") << '\n';
            }
            act(A::close_garage);
            act(A::start_championship);
        }
        if (state.screen != S::championship_race) throw std::runtime_error("season launch failed");
        auto launch = session.prepare(state);
        if (options.sample_direction) {
            // Probe the first local launch through the same setup actions.
            (void)run_course(dat, launch.course, options, &launch);
            return true;
        }
        const auto first = launch.record.local_inputs[0].race_row;
        const auto& campaign = launch.record.championship.value();
        const auto& player = campaign.participants.at(first);
        if (!options.emit_input)
            std::cout << "race=" << index + 1 << " humans=" << +state.local_player_count
                  << " first_human_id=" << +first << " profile=" << +player.driver_slot
                  << " credits=" << campaign.progress.ledger[first].credits
                  << " model=" << +player.car.model << " motor=" << +player.car.motor << " tires=" << +player.car.tires
                  << " armor=" << +player.car.armor << " " << std::flush;
        if (journal.is_open() && ledger) *ledger << "C," << index << ',' << launch.course << '\n';
        if (options.whole_season) {
            for (unsigned seat = 0; seat < state.local_player_count; ++seat) {
                const auto& owner = launch.record.local_inputs.at(seat);
                journal << "D," << +owner.race_row << ',' << +owner.profile_slot << '\n';
            }
            qa::circuit_accounts(journal, 0, campaign);
        }
        const auto match = options.whole_season ? index + 1 : index % 10 + 1;
        auto result = run_course(dat, launch.course, options, &launch, nullptr, ledger, match);
        if (!options.emit_input) print_summary(std::cout, result);
        if (options.cancel_after ? !result.cancelled : !result.complete()) return false;
        if (accounts) {
            for (const auto& entry : launch.record.circuit_finish) {
                *accounts << "A," << entry.participant;
                for (auto field : entry.award.breakdown.fields) *accounts << ',' << field;
                *accounts << '\n';
            }
        }
        // Promotion can replace both a driver and its car. Capture the
        // finishing roster before complete() hands us the next league.
        std::optional<ChampionshipSession> finishing;
        if (accounts) finishing = campaign;
        const auto outcome = session.complete(state, std::move(launch),
            result.cancelled ? RaceExit::cancelled : RaceExit::finished);
        if (accounts) {
            finishing->progress.ledger = outcome.settled_accounts.value();
            qa::circuit_accounts(*accounts, 1, *finishing);
        }
        trace_created();
        if (journal.is_open())
            journal << (result.cancelled ? "X," : "F,") << result.course << ',' << result.exit_tick << '\n';
        std::ostream* output = journal.is_open() ? &journal : options.emit_input ? &std::cout : nullptr;
        if (output) {
            emit_spans(result, journal.is_open() || options.shim_format, *output);
            for (const auto &row : state.post_race.rows)
                *output << "R," << row.participant << ',' << row.kills << ',' << row.accidents
                          << ',' << row.extras << ',' << row.rank << ',' << row.total
                          << ',' << row.points << '\n';
        }
        act(A::championship_results_ok);
        if (output)
            for (const auto &row : state.post_race.rows)
                *output << "P," << row.participant << ',' << row.rating_points << '\n';
        if (journal.is_open()) {
            // +0x1f4c holds point-threshold flags even for rank-based displays.
            const auto threshold = championship_threshold(index / 10U, options.difficulty);
            journal << "Q";
            for (const auto& row : state.post_race.rows) journal << ',' << (row.rating_points >= threshold);
            journal << '\n';
            for (const auto& name : state.post_race.eliminated) journal << "L," << name << '\n';
        }
        if (options.emit_input) {
            act(A::overall_rating_ok);
            // The shim restarts the same key streams on the second launch.
            // Visit each ordinary garage without buying anything.
            for (std::size_t seat = 0; seat < result.humans; ++seat) {
                if (state.screen != S::championship_menu || state.local_turn != seat) return false;
                std::cout << "G," << state.championship_credits << ',' << state.championship_points[seat]
                          << ',' << +state.championship_rank[seat] << ',' << +state.championship_race << '\n';
                act(A::start_championship);
            }
            auto next = session.prepare(state);
            auto probe = options;
            probe.sample_direction = 480;
            probe.emit_input = false;
            probe.trace_finish = false;
            if (next.course != 1 || result.input_masks[0].size() <= *probe.sample_direction)
                throw std::runtime_error("incomplete second launch");
            (void)run_course(dat, next.course, probe, &next, &result.input_masks, ledger, 2);
            if (ledger) {
                ledger->close();
                if (!trace) throw std::runtime_error("incomplete ledger");
            }
            std::cout << "S," << next.course << ',' << *probe.sample_direction << '\n';
            return true;
        }
        if (index % 10 == 9)
            for (const auto& rating : state.post_race.rows)
                std::cout << "rating id=" << rating.participant << " owner=" << rating.name
                          << " points=" << rating.points << '\n';
        act(A::overall_rating_ok);
        for (unsigned i = 0; i < frontend_local_player_limit && state.screen == S::not_qualified; ++i)
            act(A::not_qualified_ok);
        if (state.screen == S::main_menu && !journal.is_open()) break;
        if (state.screen == S::new_league) {
            const auto& saved = state.saved_championships[0];
            if (!options.local_seats) {
                auto file = formats::AsphaltDuellSaveFile::defaults(0);
                store_frontend_profile(state, file);
                if (saved.league != index / 10 + 1 || !saved.roster ||
                    file.championship(0) != saved.roster)
                    throw std::runtime_error("invalid promotion checkpoint");
                if (!options.checkpoints.empty()) {
                    const auto name = "league-" + std::to_string(saved.league) + ".ini";
                    std::ofstream output(options.checkpoints / name, std::ios::binary);
                    const auto& bytes = file.bytes();
                    output.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
                    output.close();
                    if (!output) throw std::runtime_error("failed to save checkpoint");
                }
            } else if (saved.present) {
                throw std::runtime_error("local Championship wrote a save");
            }
            act(A::new_league_ok);
        }
        if (journal.is_open() && index % 10 == 9) {
            const auto terminal = state.screen == S::main_menu;
            journal << "T," << (terminal ? (state.post_race.ending_playbacks ? "winner" : "out")
                                          : "promotion")
                    << ',' << +state.local_player_count << '\n';
            if (options.whole_season) {
                journal.flush();
                if (terminal) return state.post_race.ending_playbacks > 0;
                continue;
            }
            if (!terminal) {
                // Drive the surviving humans through the green light. Each
                // seat goes through the ordinary garage and input mapping.
                for (unsigned seat = 0; seat < state.local_player_count; ++seat) {
                    if (state.screen != S::championship_menu || state.local_turn != seat)
                        throw std::runtime_error("missing promoted garage");
                    act(A::start_championship);
                }
                auto next = session.prepare(state);
                auto probe = options;
                probe.max_ticks = 481;
                if (ledger) *ledger << "C," << index + 1 << ',' << next.course << '\n';
                const auto opening = run_course(dat, next.course, probe, &next, nullptr, ledger, 11);
                journal << "N," << next.course << ',' << probe.max_ticks - 1 << '\n';
                for (std::size_t seat = 0; seat < opening.humans; ++seat) {
                    const auto& owner = next.record.local_inputs.at(seat);
                    journal << "D," << +owner.race_row << ',' << +owner.profile_slot << '\n';
                }
                emit_spans(opening, true, journal);
            }
            journal.close();
            if (ledger) {
                ledger->close();
                if (!trace) throw std::runtime_error("incomplete ledger");
            }
            return terminal || state.screen == S::championship_race;
        }
    }
    return state.screen == S::main_menu && state.post_race.ending_playbacks > 0;
}

} // namespace

int main(int argc, char** argv) try {
    if (argc == 2 && std::string_view(argv[1]) == "--profile-parameters") {
        for (auto difficulty : {CpuDifficulty::easy, CpuDifficulty::medium, CpuDifficulty::hard})
            for (std::uint32_t profile = 0; profile < 64; ++profile)
                qa::emit_cpu_parameters(profile, original_cpu_parameters(profile, difficulty).value());
        return 0;
    }
    const auto options = parse_options(argc, argv);
    DatReader dat(options.dat_path);
    std::optional<dmath::PortableTrigonometry> shared;
    if (options.shared_math) shared.emplace();
    if (!options.digests.empty()) std::ofstream(options.digests, std::ios::trunc);
    if (options.season) {
        const bool passed = run_season(dat, options);
        if (!options.emit_input && !options.sample_direction &&
            (options.league_record.empty() || options.whole_season))
            std::cout << "championship_won=" << passed << '\n';
        return passed ? 0 : 1;
    }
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
    return (all_passed || (options.championship && options.sample_direction &&
                           *options.sample_direction < options.max_ticks)) ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << "versus_tracks: " << error.what() << '\n';
    return 2;
}
