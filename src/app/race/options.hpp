#pragma once

#include "mcr/app/game_data.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/hd/lighting.hpp"
#include "mcr/render/presentation.hpp"
#include "mcr/render/sample_grid.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace mcr::platform {
class SdlGamepads;
}

namespace mcr::app {
struct RaceLaunch;
}

namespace mcr::app::race {

inline constexpr std::uint32_t canonical_course_resource = 0U;
inline constexpr std::size_t canonical_vehicle_model = 2U;
inline constexpr std::int32_t canonical_vehicle_variant = 8;

struct DriveCaptureRequest {
    std::uint64_t tick{};
    std::filesystem::path path;
    bool captured{};
    bool operator==(const DriveCaptureRequest &) const = default;
};

struct Options {
    std::filesystem::path dat_path{"extracted/asphalt-duell/datfile.dat"};
    std::filesystem::path executable_path{"original/asphalt-duell/AsphaltDuell.exe"};
    std::filesystem::path system_font8_path{
        "extracted/asphalt-duell/resources/GDATA_CGSYSTEMFONT8.bin"};
    bool executable_explicit{};
    bool frontend_session{};
    bool sandbox_course{};
    bool championship_course{};
    bool course_explicit{};
    std::size_t initial_course{canonical_course_resource};
    // A course in the original's format that is not in the archive. Its number is
    // initial_course, from experimental_course_base on.
    std::optional<std::filesystem::path> course_file;
    std::filesystem::path course_art; // its enhanced pictures, if there are any
    std::optional<std::filesystem::path> lighting_file; // optional .lighting.json override
    bool disable_lighting{};
    hd::LightingQuality lighting_quality{hd::LightingQuality::high};
    std::size_t versus_cpu_count{}; // optional CLI CPU opponents for --drive (0 = solo)
    std::uint32_t versus_cpu_seed{1U};
    // Original weapon IDs of the player's car in that race; empty for an unarmed car.
    std::vector<std::uint8_t> versus_weapons;
    std::optional<std::uint8_t> versus_rear;
    bool versus_nitro{};
    std::vector<simulation::RouteSeam> seams; // of that course
    std::string track_id;
    std::string track_name;
    std::string series_name;
    std::size_t experimental_track_index{};
    std::optional<std::filesystem::path> review_dir;
    std::optional<std::filesystem::path> review_inputs_path;
    std::optional<std::uint64_t> review_start_sim_tick;
    std::optional<std::uint64_t> review_stop_ticks;
    std::size_t initial_model{canonical_vehicle_model};
    std::int32_t initial_variant{canonical_vehicle_variant};
    std::optional<std::filesystem::path> capture_path;
    std::optional<std::filesystem::path> original_record_trace_path;
    std::optional<std::filesystem::path> original_replay_path;
    std::optional<std::filesystem::path> original_live_replay_path;
    std::optional<std::filesystem::path> legacy_record_trace_path;
    std::optional<std::filesystem::path> legacy_replay_path;
    std::optional<std::filesystem::path> legacy_live_replay_path;
    std::optional<std::filesystem::path> drive_diagnostic_trace_path;
    std::vector<DriveCaptureRequest> drive_captures;
    std::int32_t projected_culling_mode{1};
    // Options "Car Graphics": 0 Normal, 1 Good, 2 Excellent. The Time Trial
    // draws Normal as Good (0x41eed3..0x41eeee).
    std::size_t car_graphics{1U};
    bool realistic_car_shadow{};
    bool drive_mode{};
    bool no_audio{};
    unsigned master_volume{100U}; // original 0..100 Sound-Volume
    bool time_trial{};
    std::size_t time_trial_laps{1}; // observed in the original Time Trial: [coord+0x41420] = 1
    std::size_t time_trial_start_stage{0}; // QA: retained green-start replays
    int best_time_centis{};                // --best-time-centis (profile record, see HUD evidence)
    bool best_time_centis_set{};
    std::optional<std::int32_t> best_record_ticks;
    std::optional<std::filesystem::path> profile_path; // AsphaltDuell.ini
    bool legacy_drive_mode{};
    bool drive_diagnostics{};
    int width{1280};
    int height{800};
    render::OutputPolicy output{};
    RuntimeEnhancements runtime{};
    platform::SdlGamepads *gamepads{}; // owned by native_frontend for the application session

    bool operator==(const Options &) const = default;
};

[[nodiscard]] Options parse_options(int argc, char **argv);
// Uses only the given files: a missing executable selects the documented
// fallbacks, never a copy from the current directory.
[[nodiscard]] Options frontend_options(const RaceLaunch &race, const GameFiles &files);
// The race mesh sample grid for the stored "Car Graphics" setting, after the
// Time Trial override (render::race_view_car_graphics).
[[nodiscard]] constexpr render::SampleGrid race_sample_grid(const Options &options) noexcept {
    return render::SampleGrid::for_level(render::race_view_car_graphics(
        static_cast<std::uint32_t>(options.car_graphics), options.time_trial));
}

} // namespace mcr::app::race
