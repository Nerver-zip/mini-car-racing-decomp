#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_minimap.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/track_world_mesh.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {

constexpr int skip_code = 77;
constexpr std::uint64_t expected_archive_size = 475'009'693U;
constexpr std::array<std::size_t, 51> candidate_ids{
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9,
    10, 11, 12, 13, 14, 15, 16, 17, 18, 19,
    20, 21, 22, 23, 24, 25, 26, 27, 28, 29,
    30, 31, 32, 33, 34, 35, 36, 37, 38, 39,
    41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51,
};

int fail(const char* message) {
    std::cerr << "FAIL: " << message << '\n';
    return 1;
}

[[nodiscard]] std::optional<std::vector<std::byte>> read_file(
    const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream) return std::nullopt;
    const auto end = stream.tellg();
    if (end < 0) return std::nullopt;
    std::vector<std::byte> bytes(static_cast<std::size_t>(end));
    stream.seekg(0, std::ios::beg);
    if (!bytes.empty()) {
        stream.read(reinterpret_cast<char*>(bytes.data()),
                    static_cast<std::streamsize>(bytes.size()));
        if (stream.gcount() != static_cast<std::streamsize>(bytes.size())) {
            return std::nullopt;
        }
    }
    return bytes;
}

[[nodiscard]] bool matches_capture(
    const mcr::formats::AsphaltDuellCoursePayloadView& course,
    std::size_t row, std::int32_t column,
    const std::filesystem::path& capture_path) {
    const auto pattern = course.tile_pattern(row, column);
    const auto capture = read_file(capture_path);
    return pattern && capture && !capture->empty() &&
           pattern->encoded.size() >= capture->size() &&
           std::equal(capture->begin(), capture->end(),
                      pattern->encoded.begin());
}

struct CourseSurfaceMatch {
    double absolute_z_error{};
    double float32_scale{};
};

[[nodiscard]] std::optional<CourseSurfaceMatch> road_face_match(
    const mcr::simulation::CourseCollisionWorld& world,
    double x, double y, double z) {
    constexpr double barycentric_roundoff =
        8.0 * static_cast<double>(std::numeric_limits<float>::epsilon());
    std::optional<CourseSurfaceMatch> best;
    for (const auto& face : world.faces()) {
        // The observed face flag bit 0 selects the off-road surface profile.
        if ((face.flags & 1U) != 0U) continue;
        const auto& a = world.vertices()[static_cast<std::size_t>(face.vertices[0])];
        const auto& b = world.vertices()[static_cast<std::size_t>(face.vertices[1])];
        const auto& c = world.vertices()[static_cast<std::size_t>(face.vertices[2])];
        const double denominator =
            (static_cast<double>(b.y) - c.y) * (a.x - c.x) +
            (static_cast<double>(c.x) - b.x) * (a.y - c.y);
        if (std::abs(denominator) <= 1.0e-12) continue;
        const double wa =
            ((static_cast<double>(b.y) - c.y) * (x - c.x) +
             (static_cast<double>(c.x) - b.x) * (y - c.y)) /
            denominator;
        const double wb =
            ((static_cast<double>(c.y) - a.y) * (x - c.x) +
             (static_cast<double>(a.x) - c.x) * (y - c.y)) /
            denominator;
        const double wc = 1.0 - wa - wb;
        if (wa < -barycentric_roundoff || wb < -barycentric_roundoff ||
            wc < -barycentric_roundoff) {
            continue;
        }
        const double surface_z = wa * a.z + wb * b.z + wc * c.z;
        const double scale = std::max(
            {1.0, std::abs(z), std::abs(static_cast<double>(a.z)),
             std::abs(static_cast<double>(b.z)),
             std::abs(static_cast<double>(c.z))});
        const CourseSurfaceMatch candidate{
            std::abs(surface_z - z), scale};
        if (!best || candidate.absolute_z_error < best->absolute_z_error) {
            best = candidate;
        }
    }
    return best;
}

} // namespace

int main(int argc, char** argv) {
    std::optional<std::filesystem::path> runtime_capture_directory;
    if (argc == 4 && std::string_view(argv[2]) == "--runtime-capture") {
        runtime_capture_directory = argv[3];
    } else if (argc != 2) {
        return fail("expected DAT path [--runtime-capture DIRECTORY]");
    }

    const std::filesystem::path path(argv[1]);
    std::error_code error;
    if (!std::filesystem::exists(path, error) && !error) {
        std::cerr << "SKIP: local game data is missing: " << path << '\n';
        return skip_code;
    }
    if (error || !std::filesystem::is_regular_file(path, error) || error) {
        return fail("the local archive path is not a readable regular file");
    }
    const auto archive_size = std::filesystem::file_size(path, error);
    if (error || archive_size != expected_archive_size) {
        return fail("archive size does not match the documented Asphalt Duell build");
    }

    std::ifstream stream(path, std::ios::binary);
    if (!stream) return fail("could not open the local archive");
    std::array<std::byte, mcr::formats::datfile_index_size> index_bytes{};
    stream.read(reinterpret_cast<char*>(index_bytes.data()),
                static_cast<std::streamsize>(index_bytes.size()));
    if (stream.gcount() != static_cast<std::streamsize>(index_bytes.size())) {
        return fail("could not read the complete DAT index");
    }
    const auto parsed_index =
        mcr::formats::parse_datfile_index(index_bytes, archive_size);
    const auto* index =
        std::get_if<mcr::formats::DatfileIndex>(&parsed_index);
    if (index == nullptr) return fail("the DAT index failed bounds validation");

    constexpr std::size_t model_variant_count =
        mcr::formats::asphalt_duell_vehicle_model_count *
        mcr::formats::asphalt_duell_vehicle_variant_count;
    // Keep all mapped model/variant payloads alive while their borrowed views
    // are used for the complete 35-course, eight-slot start matrix.
    std::array<std::vector<std::byte>, model_variant_count> model_payloads;
    std::array<mcr::formats::AsphaltDuellMeshPayloadView,
               model_variant_count> model_views{};
    const auto original_camera_matrix =
        mcr::render::original_race_camera_matrix();
    for (std::size_t model_variant_index = 0;
         model_variant_index < model_payloads.size(); ++model_variant_index) {
        const auto model_index = model_variant_index /
            mcr::formats::asphalt_duell_vehicle_variant_count;
        const auto variant_index = model_variant_index %
            mcr::formats::asphalt_duell_vehicle_variant_count;
        const auto resource_id =
            mcr::formats::asphalt_duell_vehicle_model_resource_id(
                model_index, static_cast<std::int32_t>(variant_index));
        const auto extent = resource_id ? index->entry(*resource_id) : std::nullopt;
        if (!extent || extent->length >
                           mcr::formats::asphalt_duell_mesh_max_payload_size) {
            return fail("a canonical vehicle model has an invalid DAT extent");
        }
        auto& payload = model_payloads[model_variant_index];
        payload.resize(extent->length);
        stream.clear();
        stream.seekg(static_cast<std::streamoff>(extent->offset), std::ios::beg);
        if (!stream) return fail("could not seek to a canonical vehicle model");
        stream.read(reinterpret_cast<char*>(payload.data()),
                    static_cast<std::streamsize>(payload.size()));
        if (stream.gcount() != static_cast<std::streamsize>(payload.size())) {
            return fail("could not read a canonical vehicle model");
        }
        const auto model_decoded =
            mcr::formats::decode_asphalt_duell_mesh_payload(payload);
        const auto* model =
            std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(
                &model_decoded);
        if (model == nullptr || !std::isfinite(
                mcr::simulation::original_model_start_half_extent(*model))) {
            return fail("a canonical vehicle model start extent is invalid");
        }
        model_views[model_variant_index] = *model;
    }

    std::size_t populated_rows{};
    std::size_t mapped_cells{};
    std::size_t pattern_references{};
    std::size_t static_start_states{};
    std::size_t original_seed_references_checked{};
    std::size_t driving_checks{};
    std::size_t static_camera_origins{};
    std::size_t time_trial_start_states{};
    std::size_t time_trial_camera_origins{};
    std::size_t time_trial_reset_states{};
    std::size_t time_trial_false_starts{};
    std::size_t road_surface_start_slots{};
    std::size_t road_surface_model_starts{};
    double maximum_start_surface_z_error{};
    for (const auto resource_id : candidate_ids) {
        const auto extent = index->entry(resource_id);
        if (!extent || extent->length >
                           mcr::formats::asphalt_duell_course_max_payload_size) {
            return fail("a selector-table candidate has an invalid DAT extent");
        }

        std::vector<std::byte> payload(extent->length);
        stream.clear();
        stream.seekg(static_cast<std::streamoff>(extent->offset), std::ios::beg);
        if (!stream) return fail("could not seek to a candidate resource");
        stream.read(reinterpret_cast<char*>(payload.data()),
                    static_cast<std::streamsize>(payload.size()));
        if (stream.gcount() != static_cast<std::streamsize>(payload.size())) {
            return fail("could not read a complete candidate resource");
        }

        const auto decoded =
            mcr::formats::decode_asphalt_duell_course_payload(payload);
        const auto* course =
            std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
        if (course == nullptr || course->height_grid_dimension != 64U ||
            course->vertex_count == 0U || course->face_count == 0U ||
            course->tile_map_cell_count == 0U || !course->has_face_grid ||
            !course->has_checkpoint_tail ||
            course->checkpoint_segment_count == 0U ||
            course->minimap_rle_bytes().empty()) {
            return fail("a candidate did not match the recovered course payload layout");
        }
        if (resource_id == 30U) {
            // Prepared at a fork. The front probe cuts two lines in one
            // update. FUN_0044ce00 visits 163 before 89. See MCR-14-CPU.
            using namespace mcr::simulation;
            auto config = make_time_trial_config(*course, 0.0F, 1, 40);
            config.start_stage = kCountdownGreenStage;
            const auto corner = config.segments.at(89);
            TimeTrialSession session(std::move(config));
            OriginalVehicleState car{};
            car.car_active = true;
            car.rear_probe_offset = -0.245F;
            auto& rotation = car.movement_rotation.emplace();
            rotation[0][0] = 0.75F;
            rotation[1][0] = 0.66F;
            for (double t : {-0.01, 0.01}) {
                car.pos_x = corner.x0 + 0.003 + 0.75 * t;
                car.pos_y = corner.y0 - 0.003 + 0.66 * t;
                (void)session.begin_tick();
                (void)session.pre_step(car);
                session.post_step(car);
            }
            if (session.driver().last_segment != 89 ||
                std::bit_cast<std::uint32_t>(session.driver().last_segment_t) != 0x3bd201adU)
                return fail("course 30 simultaneous checkpoint order or fraction changed");
        }
        {
            // Every course minimap slice decodes to a non-empty outline mask.
            const auto mask = mcr::formats::decode_course_minimap_mask(
                course->minimap_rle_bytes());
            std::size_t lit = 0;
            if (mask) {
                for (const auto v : mask->pixels) lit += v != 0U ? 1U : 0U;
            }
            if (!mask || lit < 50U) return fail("a course minimap did not decode to an outline");
            // The fitted world->minimap transform puts the Time Trial start slot on the
            // outline (<= 3 px) for every Liga course (resource ids 0..34; 34 of 35 within 1 px).
            if (resource_id <= 34U) {
                const auto slot = course->start_slot(1U);
                if (!slot) return fail("a course has no Time Trial start slot");
                const auto at = mcr::formats::course_minimap_position(
                    slot->position.x, slot->position.y, course->minimap_world_scale());
                double best = 1.0e9;
                for (std::uint32_t row = 0; row < mask->height; ++row) {
                    for (std::uint32_t col = 0; col < mask->width; ++col) {
                        if (mask->pixels[static_cast<std::size_t>(row) * mask->width + col] == 0U) continue;
                        best = std::min(best, std::hypot(col - at.x, row - at.y));
                    }
                }
                if (best > 3.0) return fail("minimap marker transform misses the track outline");
            }
        }
        if (course->course_theme() > 9U) {
            return fail("a course had an out-of-range theme id");
        }
        for (std::size_t rec_i = 0; rec_i < course->opaque_prefix_record_count;
             ++rec_i) {
            const auto rec = course->interactive_record(rec_i);
            if (!rec || rec->record_type > 5U) {
                return fail("a course had an unknown interactive record type");
            }
        }
        bool has_start_finish_segment = false;
        for (std::size_t seg_i = 0; seg_i < course->checkpoint_segment_count;
             ++seg_i) {
            const auto seg = course->checkpoint_segment(seg_i);
            if (!seg || !std::isfinite(seg->t0) || !std::isfinite(seg->t1)) {
                return fail("a course checkpoint segment was invalid");
            }
            if (seg->kind == 2U) {
                has_start_finish_segment = true;
            }
        }
        if (!has_start_finish_segment) {
            return fail("a course lacked a start/finish checkpoint segment");
        }
        if (resource_id < 35U) {
            const auto collision_world =
                mcr::simulation::CourseCollisionWorld::from_course_payload(
                    *course);
            const std::array<float, 2U> course_camera_offsets{
                std::bit_cast<float>(course->metadata_words[0]),
                std::bit_cast<float>(course->metadata_words[1]),
            };
            for (std::size_t slot = 0;
                 slot < mcr::formats::asphalt_duell_course_start_slot_count;
                 ++slot) {
                const auto start = course->start_slot(slot);
                if (!start || !std::isfinite(start->position.x) ||
                    !std::isfinite(start->position.y) ||
                    !std::isfinite(start->position.z) ||
                    !std::isfinite(start->yaw)) {
                    return fail("an A-G course start slot was missing or non-finite");
                }
                const auto surface = road_face_match(
                    collision_world,
                    start->position.x, start->position.y, start->position.z);
                if (!surface) {
                    return fail("an A-G start slot did not lie on a road-profile face");
                }
                const double tolerance =
                    8.0 * static_cast<double>(
                              std::numeric_limits<float>::epsilon()) *
                    surface->float32_scale;
                if (surface->absolute_z_error > tolerance) {
                    return fail("an A-G start slot height disagreed with its road face");
                }
                maximum_start_surface_z_error = std::max(
                    maximum_start_surface_z_error,
                    surface->absolute_z_error);
                ++road_surface_start_slots;
            }
            for (std::size_t slot = 0;
                 slot < mcr::formats::asphalt_duell_course_start_slot_count;
                 ++slot) {
                const auto start = course->start_slot(slot);
                if (!start) return fail("an A-G course start slot disappeared");
                for (const auto& model : model_views) {
                    const auto state =
                        mcr::simulation::make_original_vehicle_start_state(
                            *start, model);
                    if (!std::isfinite(state.pos_x) ||
                        !std::isfinite(state.pos_y) ||
                        !std::isfinite(state.pos_z) ||
                        !std::isfinite(state.yaw) ||
                        state.pos_z != static_cast<double>(start->position.z)) {
                        return fail("a course/slot/model pair produced an invalid static start state");
                    }
                    const auto camera_center =
                        mcr::simulation::original_model_start_camera_center(model);
                    const auto camera_anchor =
                        mcr::render::original_race_camera_anchor(
                            {state.pos_x, state.pos_y, state.pos_z},
                            {state.forward_x, state.forward_y, state.forward_z},
                            camera_center);
                    if (!camera_anchor ||
                        !mcr::render::project_original_race_camera_anchor(
                            *camera_anchor, original_camera_matrix,
                            course_camera_offsets, 640, 460)) {
                        return fail("a course/slot/model start did not produce a bounded race-camera origin");
                    }
                    ++static_camera_origins;
                    const auto surface = road_face_match(
                        collision_world, state.pos_x, state.pos_y, state.pos_z);
                    if (!surface) {
                        return fail("a corrected course/slot/model start did not lie on a road-profile face");
                    }
                    const double tolerance =
                        8.0 * static_cast<double>(
                                  std::numeric_limits<float>::epsilon()) *
                        surface->float32_scale;
                    if (surface->absolute_z_error > tolerance) {
                        return fail("a corrected course/slot/model start height disagreed with its road face");
                    }
                    maximum_start_surface_z_error = std::max(
                        maximum_start_surface_z_error,
                        surface->absolute_z_error);
                    ++road_surface_model_starts;
                    ++static_start_states;
                }
            }

            const auto time_trial_slot_index =
                mcr::simulation::original_player_start_slot(
                    mcr::simulation::OriginalRaceMode::time_trial);
            if (!time_trial_slot_index || *time_trial_slot_index != 1U) {
                return fail("Time Trial did not resolve the observed player slot 1");
            }
            const auto time_trial_slot = course->start_slot(
                *time_trial_slot_index);
            if (!time_trial_slot) {
                return fail("a Time Trial course did not contain its selected slot");
            }
            // Original-runtime references (isolated Wine trace, pinned EXE,
            // seed call 0x4224bd descriptor 1, pre-FUN_0040d440 pose at
            // 0x420063 and camera view shift at coordinator+0x843c+0x1ac90).
            // See analysis/evidence/MCR-10-START-GRID-DATA.md (2026-11-17).
            struct OriginalSeedReference {
                std::uint32_t resource;
                float x, y, yaw;
                bool has_view_shift;
                float shift_x, shift_y;
            };
            constexpr std::array<OriginalSeedReference, 3U> original_seeds{{
                {0U, -0.021477982401847839F, -2.3499999046325684F,
                 1.5707963705062866F, false, 0.0F, 0.0F},
                {11U, 7.0579028129577637F, -8.2543764114379883F,
                 -3.1415927410125732F, true, -5973.63818F, 2617.61304F},
                {15U, -1.1554268598556519F, 8.5833988189697266F,
                 -0.39269909262657166F, true, -5973.63818F, 2251.87939F},
            }};
            for (const auto& ref : original_seeds) {
                if (ref.resource != resource_id) continue;
                if (static_cast<float>(time_trial_slot->position.x) != ref.x ||
                    static_cast<float>(time_trial_slot->position.y) != ref.y ||
                    static_cast<float>(time_trial_slot->position.z) != 0.0F ||
                    static_cast<float>(time_trial_slot->yaw) != ref.yaw) {
                    return fail("Time Trial slot disagreed with the original seed capture");
                }
                if (ref.has_view_shift &&
                    (course_camera_offsets[0] != ref.shift_x ||
                     course_camera_offsets[1] != ref.shift_y)) {
                    return fail("course camera offsets disagreed with the original view shift");
                }
                ++original_seed_references_checked;
            }
            for (const auto& model : model_views) {
                const auto state =
                    mcr::simulation::make_original_race_start_state(
                        *course, model,
                        mcr::simulation::OriginalRaceMode::time_trial);
                if (!state || !std::isfinite(state->pos_x) ||
                    !std::isfinite(state->pos_y) ||
                    !std::isfinite(state->pos_z) ||
                    state->yaw != static_cast<double>(time_trial_slot->yaw) ||
                    state->pos_z != static_cast<double>(time_trial_slot->position.z) ||
                    state->ground_z != state->pos_z ||
                    state->contact_state !=
                        mcr::simulation::GroundContactState::on_ground) {
                    return fail("a Time Trial course/model start was invalid");
                }
                const auto expected =
                    mcr::simulation::make_original_vehicle_start_state(
                        *time_trial_slot, model);
                if (state->pos_x != expected.pos_x ||
                    state->pos_y != expected.pos_y ||
                    state->pos_z != expected.pos_z ||
                    state->yaw != expected.yaw) {
                    return fail("Time Trial changed the common course-slot/model transform");
                }
                const auto reset_state =
                    mcr::simulation::make_original_race_start_state(
                        *course, model,
                        mcr::simulation::OriginalRaceMode::time_trial);
                if (!reset_state || reset_state->pos_x != state->pos_x ||
                    reset_state->pos_y != state->pos_y ||
                    reset_state->pos_z != state->pos_z ||
                    reset_state->yaw != state->yaw ||
                    reset_state->ground_z != state->ground_z ||
                    reset_state->contact_state != state->contact_state) {
                    return fail("Time Trial reset did not reproduce the selected start");
                }
                {
                    // Driving check: full throttle, no steering. The car must
                    // travel along its own heading (not sideways/backwards) on
                    // every course, i.e. world velocity follows (cos yaw, sin yaw).
                    const auto model_index = static_cast<std::size_t>(
                        &model - model_views.data()) /
                        mcr::formats::asphalt_duell_vehicle_variant_count;
                    const auto params =
                        mcr::simulation::OriginalVehicleParameters::from_model_index(
                            model_index);
                    const auto world =
                        mcr::simulation::CourseCollisionWorld::from_course_payload(*course);
                    auto driven = *state;
                    for (int tick = 0; tick < 90; ++tick) {
                        mcr::simulation::step_original_vehicle(
                            driven, {0.0F, 1.0F, 0U}, params, world, nullptr, nullptr, true);
                    }
                    if (model_index == 2U &&
                        (&model - model_views.data()) %
                                static_cast<std::ptrdiff_t>(
                                    mcr::formats::asphalt_duell_vehicle_variant_count) == 0) {
                        auto cfg = mcr::simulation::make_time_trial_config(
                            *course,
                            mcr::simulation::original_model_start_half_extent(model),
                            3, params.max_health);
                        mcr::simulation::TimeTrialSession session(cfg);
                        auto car = *state;
                        car.max_health = car.current_health = params.max_health;
                        int cross_tick = -1;
                        for (int tick = 0; tick < 700; ++tick) {
                            (void)session.begin_tick();
                            const bool run = session.pre_step(car);
                            if (run) {
                                mcr::simulation::step_original_vehicle(
                                    car, {0.0F, 1.0F, 0U}, params, world, nullptr, nullptr, true);
                            } else { ++car.tick; }
                            session.post_step(car);
                            if (cross_tick < 0 && session.driver().start_line_flag) cross_tick = tick;
                        }
                        // Full throttle from the Time Trial slot crosses the start
                        // line during the 360 pre-green ticks on every course, which
                        // destroys the car once (FUN_00420fb0 / FUN_0040ef00) and
                        // respawns it on the gantry after green.
                        if (cross_tick < 1 || cross_tick > 300 ||
                            session.driver().destroyed_count != 1 ||
                            !car.car_active || session.countdown_stage() < 3) {
                            std::cerr << "time trial false-start probe: course="
                                      << course->header_words[0]
                                      << " cross_tick=" << cross_tick
                                      << " destroyed=" << session.driver().destroyed_count
                                      << " alive=" << car.car_active << '\n';
                            return fail("Time Trial false-start session did not behave as recovered");
                        }
                        // Original capture (isolated Wine, course 0, model row 2):
                        // crossed_start=1 and health 80-1,000,000 at sim tick 35.
                        if (time_trial_false_starts == 0U && cross_tick != 35) {
                            return fail("native false-start tick disagrees with the original capture (35)");
                        }
                        if (time_trial_false_starts == 0U) {
                            // Original capture false_start_long (course 0, model row 2):
                            // throttle for ticks 0..119 then released. Observed: false
                            // start at tick 35 (health -999920), stage 3 at 359, respawn
                            // visible at tick 478 on the gantry at (-0.021477,-2.39995)
                            // with yaw pi/2 and z = 0.2 after the lift.
                            mcr::simulation::TimeTrialSession s2(cfg);
                            auto c2 = *state;
                            c2.max_health = c2.current_health = params.max_health;
                            int hp_tick = -1, green_tick = -1, respawn_tick = -1;
                            double rx = 0.0, ry = 0.0, ryaw = 0.0, rz = 0.0;
                            for (int tick = 0; tick < 720; ++tick) {
                                (void)s2.begin_tick();
                                const bool was_dead = !c2.car_active;
                                const bool run = s2.pre_step(c2);
                                if (was_dead && c2.car_active && respawn_tick < 0) {
                                    respawn_tick = tick;
                                    rx = c2.pos_x; ry = c2.pos_y; ryaw = c2.yaw; rz = c2.pos_z;
                                }
                                if (run) {
                                    mcr::simulation::step_original_vehicle(
                                        c2, {0.0F, tick < 120 ? 1.0F : 0.0F, 0U}, params,
                                        world, nullptr, nullptr, true);
                                } else { ++c2.tick; }
                                s2.post_step(c2);
                                if (hp_tick < 0 && c2.current_health == -999920) hp_tick = tick;
                                if (green_tick < 0 && s2.countdown_stage() == 3) green_tick = tick;
                            }
                            if (hp_tick != 35 || green_tick != 359 || respawn_tick != 478 ||
                                std::abs(rx - (-0.021477)) > 1e-5 ||
                                std::abs(ry - (-2.39995)) > 1e-5 ||
                                std::abs(ryaw - 1.5707963) > 1e-5 ||
                                std::abs(rz - 0.2) > 1e-6) {
                                std::cerr << "false_start_long mismatch: hp=" << hp_tick
                                          << " green=" << green_tick << " respawn=" << respawn_tick
                                          << " pos=" << rx << ',' << ry << " yaw=" << ryaw
                                          << " z=" << rz << '\n';
                                return fail("Time Trial respawn disagrees with the original capture");
                            }
                        }
                        ++time_trial_false_starts;
                    }
                    const double dx = driven.pos_x - state->pos_x;
                    const double dy = driven.pos_y - state->pos_y;
                    const double dist = std::hypot(dx, dy);
                    const double along = dx * std::cos(state->yaw) + dy * std::sin(state->yaw);
                    if (!std::isfinite(dist) || dist < 0.05 ||
                        along < 0.95 * dist) {
                        return fail("throttle did not move the car along its start heading");
                    }
                    ++driving_checks;
                }
                const auto camera_center =
                    mcr::simulation::original_model_start_camera_center(model);
                const auto camera_anchor =
                    mcr::render::original_race_camera_anchor(
                        {state->pos_x, state->pos_y, state->pos_z},
                        {state->forward_x, state->forward_y, state->forward_z},
                        camera_center);
                if (!camera_anchor ||
                    !mcr::render::project_original_race_camera_anchor(
                        *camera_anchor, original_camera_matrix,
                        course_camera_offsets, 640, 460)) {
                    return fail("a Time Trial course/model start did not produce a bounded camera origin");
                }
                const auto surface = road_face_match(
                    collision_world, state->pos_x, state->pos_y, state->pos_z);
                if (!surface) {
                    return fail("a Time Trial corrected start did not lie on road-profile geometry");
                }
                const double tolerance =
                    8.0 * static_cast<double>(
                              std::numeric_limits<float>::epsilon()) *
                    surface->float32_scale;
                if (surface->absolute_z_error > tolerance) {
                    return fail("a Time Trial corrected start height disagreed with its road face");
                }
                maximum_start_surface_z_error = std::max(
                    maximum_start_surface_z_error,
                    surface->absolute_z_error);
                ++time_trial_start_states;
                ++time_trial_camera_origins;
                ++time_trial_reset_states;
            }
        }

        if (resource_id >= 41U && resource_id <= 51U) {
            // Diagnostic driving probe only. Slot 0 for the first Fun player
            // is inferred from initialization, not confirmed at runtime.
            const auto slot = course->start_slot(0U);
            if (!slot || !std::isfinite(slot->position.x) ||
                !std::isfinite(slot->position.y) ||
                !std::isfinite(slot->position.z) || !std::isfinite(slot->yaw)) {
                return fail("candidate sandbox slot 0 is missing or non-finite");
            }
            const auto& model = model_views[
                2U * mcr::formats::asphalt_duell_vehicle_variant_count + 8U];
            const auto world =
                mcr::simulation::CourseCollisionWorld::from_course_payload(*course);
            auto state = mcr::simulation::make_original_vehicle_start_state(*slot, model);
            const auto initial = state;
            const auto params =
                mcr::simulation::OriginalVehicleParameters::from_model_index(2U);
            state.max_health = state.current_health = params.max_health;
            for (int tick = 0; tick < 120; ++tick) {
                if (!mcr::simulation::step_original_vehicle(
                        state, {0.0F, 1.0F, 0U}, params, world, nullptr, nullptr, true)) {
                    return fail("candidate sandbox simulation rejected a step");
                }
            }
            const auto distance = std::hypot(state.pos_x - initial.pos_x,
                                             state.pos_y - initial.pos_y);
            if (!std::isfinite(distance) || !std::isfinite(state.pos_z) ||
                distance < 0.01) {
                std::cerr << "sandbox resource=" << resource_id
                          << " distance=" << distance << '\n';
                return fail("candidate sandbox vehicle did not move with finite pose");
            }
        }

        std::size_t resource_rows{};
        std::size_t resource_patterns{};
        for (std::size_t row_index = 0;
             row_index < mcr::formats::asphalt_duell_course_tile_map_row_count;
             ++row_index) {
            const auto row = course->tile_map_row(row_index);
            if (!row || !row->has_cells()) continue;
            ++resource_rows;
            for (std::size_t cell_index = 0; cell_index < row->cell_count;
                 ++cell_index) {
                const auto column = static_cast<std::int32_t>(
                    static_cast<std::int64_t>(row->minimum_column) + cell_index);
                if (course->tile_pattern(row_index, column)) ++resource_patterns;
            }
        }
        if (resource_rows == 0U || resource_patterns == 0U) {
            return fail("a candidate did not contain visible course tile entries");
        }
        populated_rows += resource_rows;
        mapped_cells += course->tile_map_cell_count;
        pattern_references += resource_patterns;

        if (resource_id == 0U && runtime_capture_directory) {
            const auto& capture_dir = *runtime_capture_directory;
            if (!matches_capture(
                    *course, 120U, 321,
                    capture_dir / "mcr07-first-clipped-tile-pattern.bin") ||
                !matches_capture(
                    *course, 121U, 322,
                    capture_dir / "mcr07-first-tile-pattern.bin")) {
                return fail("course 0 map cells did not match the captured runtime tile patterns");
            }
        }

        const auto prepared = mcr::render::prepare_track_world_mesh(*course);
        const auto* mesh = std::get_if<mcr::render::TrackWorldMesh>(&prepared);
        if (mesh == nullptr || mesh->terrain_triangle_count == 0U ||
            mesh->triangle_vertices.empty()) {
            return fail("a candidate could not prepare its diagnostic geometry");
        }
    }

    constexpr std::size_t expected_static_start_states =
        35U * mcr::formats::asphalt_duell_course_start_slot_count *
        model_variant_count;
    constexpr std::size_t expected_time_trial_start_states =
        35U * model_variant_count;
    if (static_start_states != expected_static_start_states) {
        return fail("the A-G course/model start-state matrix was incomplete");
    }
    if (road_surface_start_slots != 35U *
                                       mcr::formats::asphalt_duell_course_start_slot_count ||
        road_surface_model_starts != expected_static_start_states) {
        return fail("the A-G road-surface start matrix was incomplete");
    }
    if (static_camera_origins != expected_static_start_states) {
        return fail("the A-G course/slot/model camera-origin matrix was incomplete");
    }
    if (time_trial_start_states != expected_time_trial_start_states ||
        time_trial_camera_origins != expected_time_trial_start_states ||
        time_trial_reset_states != expected_time_trial_start_states) {
        return fail("the A-G Time Trial selection/reset/camera matrix was incomplete");
    }

    if (driving_checks != 35U * model_variant_count) {
        return fail("not every course/model drive heading check ran");
    }
    if (original_seed_references_checked != 3U) {
        return fail("not every original seed capture reference was checked");
    }
    std::cout << "TOTAL pass=" << candidate_ids.size()
              << " expected=51 legacy_candidate_table_entries=50 extra_resource=51 excluded_resource=40"
              << " tile_map_rows=" << populated_rows
              << " tile_map_cells=" << mapped_cells
              << " nonnull_tile_patterns=" << pattern_references
              << " finite_start_slots=280/280"
              << " road_face_start_slots=" << road_surface_start_slots
              << "/280"
              << " road_face_model_starts=" << road_surface_model_starts
              << "/" << expected_static_start_states
              << " max_start_surface_z_error="
              << maximum_start_surface_z_error
              << " static_course_model_start_states=" << static_start_states
              << "/" << expected_static_start_states
              << " static_camera_origins=" << static_camera_origins
              << "/" << expected_static_start_states
              << " time_trial_slot=1"
              << " time_trial_course_model_start_states="
              << time_trial_start_states << "/"
              << expected_time_trial_start_states
              << " time_trial_camera_origins=" << time_trial_camera_origins
              << "/" << expected_time_trial_start_states
              << " time_trial_reset_states=" << time_trial_reset_states
              << " time_trial_false_starts=" << time_trial_false_starts
              << "/35" << '\n';
    if (runtime_capture_directory) {
        std::cout << "PASS: course 0 map cells (120,321) and (121,322) matched"
                     " captured 1,024-byte runtime patterns\n";
    }
    return 0;
}
