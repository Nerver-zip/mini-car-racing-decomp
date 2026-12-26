// Fingerprints of the game's physics on the original courses: random drives with
// every car, one hash over the state after every tick. Two builds with the same
// output drive the original courses alike, bit for bit.
//   mcr_physics_digest DATFILE [SECONDS]

#include "mcr/app/course_viewer_navigation.hpp"
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <stdexcept>
#include <variant>
#include <vector>

namespace {
namespace sim = mcr::simulation;
namespace formats = mcr::formats;

std::vector<std::byte> resource(const std::filesystem::path &path, std::size_t id) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("cannot open " + path.string());
    const auto size = static_cast<std::uint64_t>(file.tellg());
    std::array<std::byte, formats::datfile_index_size> header{};
    file.seekg(0);
    file.read(reinterpret_cast<char *>(header.data()), header.size());
    const auto parsed = formats::parse_datfile_index(header, size);
    const auto *index = std::get_if<formats::DatfileIndex>(&parsed);
    const auto extent = index ? index->entry(id) : std::nullopt;
    if (!extent) throw std::runtime_error("no such resource in " + path.string());
    std::vector<std::byte> bytes(extent->length);
    file.seekg(static_cast<std::streamoff>(extent->offset));
    if (!file.read(reinterpret_cast<char *>(bytes.data()),
                   static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("short read");
    return bytes;
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        std::fputs("usage: mcr_physics_digest DATFILE [SECONDS]\n", stderr);
        return 2;
    }
    const int ticks = 120 * (argc > 2 ? std::atoi(argv[2]) : 90);
    unsigned long total = 0, crashes = 0;
    for (std::size_t id = 0; id < 400; ++id) {
        if (!mcr::app::is_confirmed_liga_course_resource(id)) continue;
        const auto course = resource(argv[1], id);
        const auto decoded = formats::decode_asphalt_duell_course_payload(course);
        const auto *view = std::get_if<formats::AsphaltDuellCoursePayloadView>(&decoded);
        if (!view) {
            std::printf("%zu unreadable\n", id);
            continue;
        }
        const auto world = sim::CourseCollisionWorld::from_course_payload(*view);
        for (int model = 0; model < 8; ++model) {
            const auto mesh_bytes =
                resource(argv[1], *formats::asphalt_duell_vehicle_model_resource_id(
                                      static_cast<std::size_t>(model), 0));
            const auto mesh = formats::decode_asphalt_duell_mesh_payload(mesh_bytes);
            const auto &body = std::get<formats::AsphaltDuellMeshPayloadView>(mesh);
            auto car = sim::OriginalVehicleParameters::from_model_index(
                static_cast<std::size_t>(model), 2, 2, 0, view->course_theme());
            (void)sim::apply_original_model_collision_ellipse(car, body);
            car.model_contact_anchors = sim::original_model_contact_anchors(body);
            auto state = sim::make_original_vehicle_start_state(
                *view->start_slot(
                    *sim::original_player_start_slot(sim::OriginalRaceMode::time_trial)),
                body);
            state.max_health = state.current_health = car.max_health;
            sim::TimeTrialSession session(sim::make_time_trial_config(
                *view, sim::original_model_start_half_extent(body), 2, car.max_health));
            std::mt19937 dice(static_cast<unsigned>(id * 8 + static_cast<std::size_t>(model)));
            std::uint64_t hash = 1469598103934665603ULL;
            const auto add = [&](double v) {
                std::uint64_t b;
                std::memcpy(&b, &v, 8);
                hash = (hash ^ b) * 1099511628211ULL;
            };
            sim::OriginalVehicleInput held;
            for (int tick = 0; tick < ticks; ++tick) {
                if (tick % 24 == 0)
                    held.steering = static_cast<float>(dice() % 3) - 1.F,
                    held.throttle = dice() % 7 ? 1.F : -1.F;
                auto input = held;
                if (session.begin_tick()) input = {};
                const bool driving = session.pre_step(state, input, false, &world);
                if (!sim::step_time_trial_vehicle(driving, state, input, car, world, nullptr,
                                                  nullptr)) {
                    add(-1);
                    break;
                }
                session.post_step(state);
                for (const double v :
                     {static_cast<double>(state.pos_x), static_cast<double>(state.pos_y),
                      static_cast<double>(state.pos_z), static_cast<double>(state.yaw),
                      static_cast<double>(state.vel_x), static_cast<double>(state.vel_y),
                      static_cast<double>(state.current_health),
                      static_cast<double>(state.current_layer),
                      static_cast<double>(state.car_active),
                      static_cast<double>(state.airborne_flag),
                      static_cast<double>(session.driver().destroyed_count),
                      static_cast<double>(session.driver().total_ticks)})
                    add(v);
                ++total;
            }
            crashes += static_cast<unsigned long>(session.driver().destroyed_count);
            std::printf("%zu %d %016lx\n", id, model, static_cast<unsigned long>(hash));
        }
    }
    std::printf("%lu ticks, %lu crashes\n", total, crashes);
    // The bits that the original leaves clear are free for new surfaces.
    unsigned used = 0, courses = 0, faces = 0;
    for (std::size_t id = 0; id < formats::datfile_entry_count; ++id) {
        const auto bytes = resource(argv[1], id);
        const auto decoded = formats::decode_asphalt_duell_course_payload(bytes);
        const auto *view = std::get_if<formats::AsphaltDuellCoursePayloadView>(&decoded);
        if (!view) continue;
        ++courses;
        for (std::size_t i = 0; const auto face = view->decoded_face(i); ++i)
            used |= face->flags, ++faces;
    }
    std::printf("%u courses with %u faces use the flags %#x\n", courses, faces, used);
}
