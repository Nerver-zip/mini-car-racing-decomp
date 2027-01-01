#include "options.hpp"

#include "mcr/app/course_viewer_navigation.hpp"
#include "mcr/app/experimental_league.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/core/vehicle_catalog.hpp"
#include "mcr/formats/asphalt_duell_profile.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <variant>

namespace mcr::app::race {
namespace {

[[nodiscard]] bool parse_size(std::string_view text, std::size_t &value) {
    if (text.empty()) return false;
    std::size_t parsed{};
    const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) return false;
    value = parsed;
    return true;
}

[[nodiscard]] bool parse_positive_int(std::string_view text, int &value) {
    std::size_t parsed{};
    if (!parse_size(text, parsed) || parsed == 0U || parsed > 16384U) return false;
    value = static_cast<int>(parsed);
    return true;
}

// Both entry points validate the same selections. CLI parsing still
// rejects the first invalid argument, even if the option occurs again.
struct SelectionRange {
    std::size_t first;
    std::size_t last;
    const char *error;

    [[nodiscard]] std::size_t checked(std::size_t value) const {
        if (value < first || value > last) throw std::runtime_error(error);
        return value;
    }

    [[nodiscard]] std::size_t parse(std::string_view text) const {
        std::size_t value{};
        if (!parse_size(text, value)) throw std::runtime_error(error);
        return checked(value);
    }
};

constexpr SelectionRange course{0, confirmed_liga_stage_count - 1,
                                "--course must select a confirmed Liga A-G resource (0-34)"};
constexpr SelectionRange sandbox{41, 51, "--sandbox-course must be a candidate resource in 41..51"};
constexpr SelectionRange model{0, formats::asphalt_duell_vehicle_model_count - 1,
                               "--model must be in the range 0-7"};
constexpr SelectionRange paint{0, formats::asphalt_duell_vehicle_variant_count - 1,
                               "--variant must be in the range 0-12"};
constexpr SelectionRange quality{0, 2, "--car-graphics must be 0, 1 or 2"};
constexpr SelectionRange volume{0, 100, "--master-volume must be 0..100"};

void print_usage(std::ostream &out, const char *executable) {
    out << "Usage: " << executable
        << " [--dat PATH] [--exe PATH] [--course 0-34 | --sandbox-course 41-51 | --course-file "
           "PATH [--course-art PATH]] [--model 0-7]"
        << " [--variant 0-12] [--capture PATH.ppm] [--size WIDTH HEIGHT]\n"
        << " [--projected-culling off|normal|reversed] [--drive]"
        << " [--record-original-trace PATH.mcrtrace]"
        << " [--original-drive-replay PATH.mcrtrace]"
        << " [--original-drive-live-replay PATH.mcrtrace]\n"
        << " [--legacy-drive] [--legacy-record-trace PATH.mcrtrace]"
        << " [--legacy-drive-replay PATH.mcrtrace]"
        << " [--legacy-drive-live-replay PATH.mcrtrace]\n"
        << " [--time-trial] [--time-trial-laps N] [--time-trial-start-stage 0..3]"
        << " [--drive-diagnostics] [--drive-diagnostic-trace PATH.csv]"
        << " [--drive-capture-at TICK PATH.ppm]... [--no-audio] [--master-volume 0..100]\n"
        << " [--review-dir DIR] [--review-inputs PATH.jsonl] [--review-start-tick N]"
        << " [--review-stop-ticks N] [--track-id ID] [--laps N] [--seam x0,y0,x1,y1,z,mx,my,mz]\n"
        << " [--graphics native,wide,textures,filter] [--art-cache DIR --art RECIPE/SCALE]\n"
        << " [--lighting PATH | --no-lighting] [--lighting-quality low|medium|high]\n"
        << " [--versus-cpu 1-7] [--versus-seed N] [--versus-weapons ID[,ID[,ID]]]"
        << " [--versus-rear ID] [--versus-nitro]\n"
        << "Displays the decoded original course raster with an original DAT vehicle.\n"
        << "Default reference: A1 resource 0, vehicle row 2 variant 8 (DAT 261).\n"
        << "Mode-1 vehicles default to the captured A1 matrix projection; exact vertex replay is "
           "verified only for the A1 reference.\n"
        << "Other vehicle rows and courses use this matrix diagnostically; P toggles the "
           "inspection orbit.\n"
        << "Diagnostic controls: 0-7 select vehicle row; Left/Right select variant;"
        << " comma/period select course; left-drag orbits the vehicle; wheel zooms;"
        << " R restores the A1 reference; Escape exits.\n"
        << "The A1 vehicle uses captured zero-angle body and wheel projection vertices."
        << " Non-A1 selections retain the A1 matrix as a diagnostic preview; their"
        << " original pose and Z alignment are unverified. P shows the centered"
        << " inspection orbit.\n"
        << "A1 background uses the observed raster camera (5143,1925). Other observed"
        << " states are A2 (5751,2261) and A3 (5914,1463); remaining course starts"
        << " are tile-coverage navigation positions.\n"
        << "--capture renders one hidden diagnostic frame and writes a PPM.\n"
        << "--sandbox-course loads a candidate DAT course for exploration; "
        << "its start slot and Fun-mode behavior are unverified. Requires --drive.\n"
        << "--drive starts keyboard driving on the selected course and vehicle"
        << " (W/Up, S/Down, A/Left, D/Right, R reset, Escape exit; 0-7 model,"
        << " [/] or PageUp/PageDown variant, comma/period course).\n"
        << "--record-original-trace writes an OriginalVehicleState replay.\n"
        << "--original-drive-replay plays an original-state tick trace as fast as rendering "
           "allows.\n"
        << "--original-drive-live-replay schedules original-state inputs on the live 120 Hz "
           "clock.\n"
        << "--legacy-drive explicitly selects the old VehicleState viewer path. Its v2 options are "
           "prefixed --legacy-.\n"
        << "--drive-diagnostics reports fixed-step, motion and render timings.\n"
        << "--drive-diagnostic-trace writes per-tick motion diagnostics to CSV.\n"
        << "--drive-capture-at captures a replay/live pose once its tick is reached.\n"
        << "--profile <AsphaltDuell.ini> reads the persisted 200-entry best-time table;\n"
        << "  course N uses tick index 160+N and ticks*100/120 centiseconds.\n";
}

[[nodiscard]] formats::AsphaltDuellProfile
read_asphalt_duell_profile(const std::filesystem::path &path) {
    constexpr std::uintmax_t maximum_profile_bytes = 64U * 1024U;
    const auto size = std::filesystem::file_size(path);
    if (size > maximum_profile_bytes) {
        throw std::runtime_error("profile exceeds the 64 KiB input limit: " + path.string());
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not open profile: " + path.string());
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    if (!bytes.empty()) {
        file.read(reinterpret_cast<char *>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
    }
    if (!file) throw std::runtime_error("could not read profile: " + path.string());

    const auto parsed = formats::parse_asphalt_duell_profile(bytes);
    if (const auto *profile = std::get_if<formats::AsphaltDuellProfile>(&parsed)) {
        return *profile;
    }
    const auto &error = std::get<formats::AsphaltDuellProfileError>(parsed);
    if (error.code == formats::AsphaltDuellProfileErrorCode::too_small) {
        throw std::runtime_error("profile is smaller than the 0x1a54-byte "
                                 "AsphaltDuell.ini format: " +
                                 path.string());
    }
    throw std::runtime_error("unsupported profile version " + std::to_string(error.version) +
                             " (expected 2): " + path.string());
}

void validate_options(const Options &options) {
    const bool original_trace = options.original_record_trace_path ||
                                options.original_replay_path || options.original_live_replay_path;
    const bool legacy_trace = options.legacy_record_trace_path || options.legacy_replay_path ||
                              options.legacy_live_replay_path;
    if (options.sandbox_course && (!options.drive_mode || options.course_explicit ||
                                   options.time_trial || options.profile_path)) {
        throw std::runtime_error("--sandbox-course requires --drive and cannot be combined with "
                                 "--course, --time-trial or --profile");
    }
    if (options.drive_mode && options.legacy_drive_mode) {
        throw std::runtime_error("--drive and --legacy-drive are mutually exclusive");
    }
    if (options.time_trial && !options.drive_mode) {
        throw std::runtime_error("--time-trial requires --drive");
    }
    if (original_trace && !options.drive_mode) {
        throw std::runtime_error("original trace options require --drive");
    }
    if (legacy_trace && !options.legacy_drive_mode) {
        throw std::runtime_error("legacy v2 trace options require --legacy-drive");
    }
    if (options.original_record_trace_path &&
        (options.original_replay_path || options.original_live_replay_path)) {
        throw std::runtime_error("original replay cannot be combined with recording");
    }
    if (options.original_replay_path && options.original_live_replay_path) {
        throw std::runtime_error("original replay modes are mutually exclusive");
    }
    if (options.legacy_record_trace_path &&
        (options.legacy_replay_path || options.legacy_live_replay_path)) {
        throw std::runtime_error("legacy replay cannot be combined with recording");
    }
    if (options.legacy_replay_path && options.legacy_live_replay_path) {
        throw std::runtime_error("legacy replay modes are mutually exclusive");
    }
    if ((options.drive_diagnostics || options.drive_diagnostic_trace_path ||
         !options.drive_captures.empty()) &&
        !(options.drive_mode || options.legacy_drive_mode)) {
        throw std::runtime_error("drive diagnostics and captures require a drive mode");
    }
    if ((options.drive_mode || options.legacy_drive_mode) && options.capture_path) {
        throw std::runtime_error("--capture cannot be combined with drive mode");
    }
    for (const auto *path : {&options.original_record_trace_path, &options.original_replay_path,
                             &options.original_live_replay_path, &options.legacy_record_trace_path,
                             &options.legacy_replay_path, &options.legacy_live_replay_path}) {
        if (*path && (*path)->empty()) {
            throw std::runtime_error("replay/record path must not be empty");
        }
    }
    if (options.drive_diagnostic_trace_path && options.drive_diagnostic_trace_path->empty()) {
        throw std::runtime_error("--drive-diagnostic-trace requires a non-empty path");
    }
    if (!options.versus_weapons.empty() || options.versus_rear || options.versus_nitro) {
        const std::string words = "--versus-weapons, --versus-rear and --versus-nitro ";
        if (options.versus_cpu_count == 0U || !options.drive_mode)
            throw std::runtime_error(words + "require --versus-cpu");
        const auto model = options.initial_model;
        if (model >= vehicle_catalog::equipment.size())
            throw std::runtime_error(words + "need a model from 0 to 7");
        const auto carries = [&](std::size_t category, std::uint8_t id) {
            return vehicle_catalog::equipment[model][category][id] == '1';
        };
        const std::string car = "model " + std::to_string(model);
        if (options.versus_weapons.size() > vehicle_catalog::front_mounts[model])
            throw std::runtime_error("--versus-weapons: " + car + " has " +
                                     std::to_string(vehicle_catalog::front_mounts[model]) +
                                     " places for weapons");
        for (const auto id : options.versus_weapons)
            if (!carries(0U, id))
                throw std::runtime_error("--versus-weapons: " + car + " cannot carry weapon " +
                                         std::to_string(id));
        if (options.versus_rear && !carries(1U, *options.versus_rear))
            throw std::runtime_error("--versus-rear: " + car + " cannot carry rear weapon " +
                                     std::to_string(*options.versus_rear));
        if (options.versus_nitro && !carries(2U, garage_nitro_cell))
            throw std::runtime_error("--versus-nitro: " + car + " cannot carry Nitro");
    }
    for (const auto &capture : options.drive_captures) {
        if (capture.path.empty()) {
            throw std::runtime_error("--drive-capture-at requires a non-empty path");
        }
    }
}

[[nodiscard]] std::uint8_t read_weapon(std::string_view text, const std::string &option,
                                       std::size_t known) {
    std::size_t id{};
    if (!parse_size(text, id) || id >= known)
        throw std::runtime_error(option + " takes IDs from 0 to " + std::to_string(known - 1U));
    return static_cast<std::uint8_t>(id);
}

[[nodiscard]] std::vector<std::uint8_t> read_weapons(std::string_view text) {
    std::vector<std::uint8_t> ids;
    for (;;) {
        const auto comma = text.find(',');
        ids.push_back(read_weapon(text.substr(0, comma), "--versus-weapons", 9U));
        if (comma == std::string_view::npos) return ids;
        text.remove_prefix(comma + 1U);
    }
}

// Words of --graphics, for tests and comparisons. The game itself takes its
// choices from the Enhanced settings.
void read_graphics(std::string_view text, EnhancedGraphics &graphics) {
    while (!text.empty()) {
        const auto word = text.substr(0, text.find(','));
        if (word == "native") graphics.native = true;
        else if (word == "wide") graphics.wide = true;
        else if (word == "textures") graphics.art = true;
        else if (word == "filter") graphics.filtered = true;
        else throw std::runtime_error("--graphics takes native, wide, textures and filter");
        text.remove_prefix(std::min(text.size(), word.size() + 1U));
    }
}

} // namespace

Options frontend_options(const RaceLaunch &race, const GameFiles &files) {
    Options options;
    options.runtime = race.runtime;
    options.dat_path = files.dat;
    options.executable_path = files.executable;
    options.system_font8_path = files.font8;
    options.drive_mode = true;
    options.frontend_session = true;
    options.width = 640;
    options.height = 480;
    options.sandbox_course = race.fun();
    options.course_explicit = !race.fun();
    options.championship_course = race.record.championship || race.record.circuit;
    if (race.experimental) {
        options.initial_course = race.course;
        options.course_file = race.experimental->file;
        options.course_art = race.experimental->art;
        options.time_trial_laps = race.experimental->laps;
        options.seams = race.experimental->seams;
        options.track_id = race.experimental->id;
        options.track_name = race.experimental->name;
        options.series_name = race.experimental->series;
        options.experimental_track_index = race.experimental->track;
    } else if (options.championship_course) {
        if (race.record.championship && race.course != race.record.championship->course())
            throw std::invalid_argument("Championship course does not match the active race");
        options.initial_course = race.course;
    } else {
        options.initial_course = (race.fun() ? sandbox : course).checked(race.course);
    }
    options.initial_model = model.checked(race.model);
    options.initial_variant = static_cast<std::int32_t>(paint.checked(race.paint));
    options.master_volume = static_cast<unsigned>(volume.checked(race.master_volume));
    options.car_graphics = quality.checked(static_cast<std::size_t>(race.car_graphics));
    options.time_trial = race.time_trial();
    options.realistic_car_shadow = race.realistic_car_shadow;
    validate_options(options);
    return options;
}

[[nodiscard]] Options parse_options(int argc, char **argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        const auto take = [&](const char *name) -> std::string_view {
            if (i + 1 >= argc) throw std::runtime_error(std::string("missing value for ") + name);
            return argv[++i];
        };
        if (arg == "--help" || arg == "-h") {
            print_usage(std::cout, argv[0]);
            std::exit(0);
        } else if (arg == "--frontend-session") {
            options.frontend_session = true;
        } else if (arg == "--font8") {
            options.system_font8_path = take("--font8");
        } else if (arg == "--drive") {
            options.drive_mode = true;
        } else if (arg == "--master-volume") {
            options.master_volume = static_cast<unsigned>(volume.parse(take("--master-volume")));
        } else if (arg == "--no-audio") {
            options.no_audio = true;
        } else if (arg == "--time-trial") {
            options.time_trial = true;
        } else if (arg == "--time-trial-laps") {
            std::size_t laps{};
            if (!parse_size(take("--time-trial-laps"), laps) || laps == 0U || laps > 99U)
                throw std::runtime_error("--time-trial-laps must be 1..99");
            options.time_trial_laps = laps;
        } else if (arg == "--time-trial-start-stage") {
            std::size_t stage{};
            if (!parse_size(take("--time-trial-start-stage"), stage) || stage > 3U)
                throw std::runtime_error("--time-trial-start-stage must be 0..3");
            options.time_trial_start_stage = stage;
        } else if (arg == "--best-time-centis") {
            std::size_t centis{};
            if (!parse_size(take("--best-time-centis"), centis) || centis > 9'999'999U)
                throw std::runtime_error("--best-time-centis must be 0..9999999");
            options.best_time_centis = static_cast<int>(centis);
            options.best_time_centis_set = true;
        } else if (arg == "--profile") {
            options.profile_path = std::filesystem::path(take("--profile"));
        } else if (arg == "--legacy-drive") {
            options.legacy_drive_mode = true;
        } else if (arg == "--record-original-trace") {
            options.original_record_trace_path =
                std::filesystem::path(take("--record-original-trace"));
        } else if (arg == "--original-drive-replay") {
            options.original_replay_path = std::filesystem::path(take("--original-drive-replay"));
        } else if (arg == "--original-drive-live-replay") {
            options.original_live_replay_path =
                std::filesystem::path(take("--original-drive-live-replay"));
        } else if (arg == "--legacy-record-trace") {
            options.legacy_record_trace_path = std::filesystem::path(take("--legacy-record-trace"));
        } else if (arg == "--legacy-drive-replay") {
            options.legacy_replay_path = std::filesystem::path(take("--legacy-drive-replay"));
        } else if (arg == "--legacy-drive-live-replay") {
            options.legacy_live_replay_path =
                std::filesystem::path(take("--legacy-drive-live-replay"));
        } else if (arg == "--drive-diagnostics") {
            options.drive_diagnostics = true;
        } else if (arg == "--drive-diagnostic-trace") {
            options.drive_diagnostic_trace_path =
                std::filesystem::path(take("--drive-diagnostic-trace"));
        } else if (arg == "--review-dir") {
            options.review_dir = std::filesystem::path(take("--review-dir"));
        } else if (arg == "--review-inputs") {
            options.review_inputs_path = std::filesystem::path(take("--review-inputs"));
        } else if (arg == "--review-start-tick") {
            std::size_t val{};
            if (!parse_size(take("--review-start-tick"), val))
                throw std::runtime_error("--review-start-tick must be an unsigned integer");
            options.review_start_sim_tick = static_cast<std::uint64_t>(val);
        } else if (arg == "--review-stop-ticks") {
            std::size_t val{};
            if (!parse_size(take("--review-stop-ticks"), val))
                throw std::runtime_error("--review-stop-ticks must be an unsigned integer");
            options.review_stop_ticks = static_cast<std::uint64_t>(val);
        } else if (arg == "--track-id") {
            options.track_id = std::string(take("--track-id"));
        } else if (arg == "--laps") {
            std::size_t laps{};
            if (!parse_size(take("--laps"), laps) || laps == 0U || laps > 99U)
                throw std::runtime_error("--laps must be 1..99");
            options.time_trial_laps = laps;
        } else if (arg == "--seam") {
            const std::string text(take("--seam"));
            std::array<float, 8U> n{};
            std::size_t start = 0U;
            for (std::size_t k = 0U; k < 8U; ++k) {
                const std::size_t comma = text.find(',', start);
                if (k < 7U && comma == std::string::npos)
                    throw std::runtime_error("--seam expects 8 comma-separated floats");
                const std::string part =
                    text.substr(start, comma == std::string::npos ? text.size() - start : comma - start);
                char *end = nullptr;
                n[k] = std::strtof(part.c_str(), &end);
                if (!end || *end != '\0')
                    throw std::runtime_error("--seam expects 8 comma-separated floats");
                start = comma == std::string::npos ? text.size() : comma + 1U;
            }
            if (start != text.size())
                throw std::runtime_error("--seam expects exactly 8 comma-separated floats");
            options.seams.push_back({n[0], n[1], n[2], n[3], n[4], {n[5], n[6], n[7]}});
        } else if (arg == "--drive-capture-at") {
            std::size_t tick{};
            if (!parse_size(take("--drive-capture-at"), tick))
                throw std::runtime_error("--drive-capture-at tick must be an unsigned integer");
            options.drive_captures.push_back({static_cast<std::uint64_t>(tick),
                                              std::filesystem::path(take("--drive-capture-at")),
                                              false});
        } else if (arg == "--dat") {
            options.dat_path = take("--dat");
        } else if (arg == "--exe") {
            options.executable_path = take("--exe");
            options.executable_explicit = true;
        } else if (arg == "--sandbox-course") {
            options.sandbox_course = true;
            options.initial_course = sandbox.parse(take("--sandbox-course"));
        } else if (arg == "--course-art") {
            options.course_art = take("--course-art");
        } else if (arg == "--lighting") {
            options.lighting_file = std::filesystem::path(take("--lighting"));
        } else if (arg == "--no-lighting") {
            options.disable_lighting = true;
        } else if (arg == "--lighting-quality") {
            const auto q = take("--lighting-quality");
            if (q == "low") options.lighting_quality = hd::LightingQuality::low;
            else if (q == "medium") options.lighting_quality = hd::LightingQuality::medium;
            else if (q == "high") options.lighting_quality = hd::LightingQuality::high;
            else throw std::runtime_error("--lighting-quality must be low, medium, or high");
        } else if (arg == "--versus-cpu") {
            std::size_t count{};
            if (!parse_size(take("--versus-cpu"), count) || count == 0U || count > 7U)
                throw std::runtime_error("--versus-cpu must be 1..7");
            options.versus_cpu_count = count;
        } else if (arg == "--versus-seed") {
            std::size_t seed{};
            if (!parse_size(take("--versus-seed"), seed) || seed > 0xffffffffU)
                throw std::runtime_error("--versus-seed must be a 32-bit unsigned integer");
            options.versus_cpu_seed = static_cast<std::uint32_t>(seed);
        } else if (arg == "--versus-weapons") {
            options.versus_weapons = read_weapons(take("--versus-weapons"));
        } else if (arg == "--versus-rear") {
            options.versus_rear = read_weapon(take("--versus-rear"), "--versus-rear", 5U);
        } else if (arg == "--versus-nitro") {
            options.versus_nitro = true;
        } else if (arg == "--course-file") {
            options.course_file = take("--course-file");
            options.initial_course = experimental_course_base;
        } else if (arg == "--course") {
            options.course_explicit = true;
            options.initial_course = course.parse(take("--course"));
        } else if (arg == "--model") {
            options.initial_model = model.parse(take("--model"));
        } else if (arg == "--car-graphics") {
            options.car_graphics = quality.parse(take("--car-graphics"));
        } else if (arg == "--realistic-car-shadow") {
            options.realistic_car_shadow = true;
        } else if (arg == "--variant") {
            options.initial_variant = static_cast<std::int32_t>(paint.parse(take("--variant")));
        } else if (arg == "--capture") {
            options.capture_path = std::filesystem::path(take("--capture"));
        } else if (arg == "--projected-culling") {
            const auto mode = take("--projected-culling");
            if (mode == "off")
                options.projected_culling_mode = 0;
            else if (mode == "normal")
                options.projected_culling_mode = 1;
            else if (mode == "reversed")
                options.projected_culling_mode = 2;
            else
                throw std::runtime_error("--projected-culling must be off, normal, or reversed");
        } else if (arg == "--graphics") {
            read_graphics(take("--graphics"), options.runtime.graphics);
        } else if (arg == "--art-cache") {
            options.runtime.graphics.cache = take("--art-cache");
        } else if (arg == "--art") {
            // RECIPE/SCALE, the folders below the cache
            const std::string_view art = take("--art");
            const auto slash = art.find('/');
            std::size_t scale{};
            if (slash == 0 || slash == art.npos || !parse_size(art.substr(slash + 1U), scale) ||
                (scale != 2U && scale != 4U))
                throw std::runtime_error("--art must be RECIPE/2 or RECIPE/4");
            options.runtime.graphics.recipe = art.substr(0, slash);
            options.runtime.graphics.scale = static_cast<std::uint32_t>(scale);
        } else if (arg == "--size") {
            const auto width = take("--size");
            const auto height = take("--size");
            if (!parse_positive_int(width, options.width) ||
                !parse_positive_int(height, options.height))
                throw std::runtime_error("--size dimensions must be in the range 1-16384");
        } else {
            print_usage(std::cerr, argv[0]);
            throw std::runtime_error("unknown argument: " + std::string(arg));
        }
    }
    validate_options(options);
    if (options.profile_path) {
        const auto profile = read_asphalt_duell_profile(*options.profile_path);
        options.best_record_ticks =
            formats::asphalt_duell_profile_course_tick(profile, options.initial_course);
        if (!options.best_time_centis_set) {
            if (const auto best =
                    formats::asphalt_duell_profile_best_centis(profile, options.initial_course)) {
                options.best_time_centis = *best;
            }
        }
    }
    return options;
}

} // namespace mcr::app::race
