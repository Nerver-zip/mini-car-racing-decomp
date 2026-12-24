#include "mcr/app/shortcut_warning.hpp"

#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
#include <exception>
#include <fstream>
#include <iostream>
#include <iterator>
#include <regex>
#include <span>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

// Six Time Trial drives that the original itself recorded: two cuts that it
// refuses, and four odd ways round that it accepts. ROUTE-PROGRESS.md compares
// their progress with the original in every tick.
namespace {
using namespace mcr;
using namespace mcr::simulation;

constexpr int countdown = 360; // the recorded ticks count from green

struct Recording {
    const char *name;
    int event;           // a finish refused or a lap counted, as the original recorded it
    int checkpoint, lap; // after it
    int shown, hidden;   // the message, -1 for never and for to the end
};
constexpr Recording recordings[]{
    // Over to a neighbouring road more than half a lap ahead, on the ground.
    {"c6_checkpoint_skip", 1831, 0, 0, 759, 1524},
    {"c34_checkpoint_skip", 4789, 3, 0, 2827, -1},
    {"c15_jump_over_road", 2909, 0, 1, -1, -1},
    {"c18_neighbour_lines", 3544, 0, 1, -1, -1},
    {"c5_reverse_neighbour", 4498, 5, 0, -1, -1},
    {"c30_wrong_way_recovery", 4384, 4, 0, -1, -1},
};

struct Plan {
    std::size_t course{}, model{};
    std::vector<unsigned> keys; // of each tick, countdown included
};

Plan load(const std::string &path) {
    std::ifstream file(path);
    if (!file) throw std::runtime_error("cannot open " + path);
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    const auto number = [&](const char *name) {
        std::smatch found;
        if (!std::regex_search(text, found, std::regex("\"" + std::string(name) + "\": *(\\d+)")))
            throw std::runtime_error("no " + std::string(name) + " in " + path);
        return std::stoul(found[1]);
    };
    Plan plan{number("course"), number("model"), {}};
    plan.keys.resize(countdown + number("max_sim_ticks"));
    const std::regex span("\"start_tick\": *(\\d+), *\"end_tick\": *(\\d+),[^}]*\"mask_hex\": *\"0x([0-9a-f]+)\"");
    for (std::sregex_iterator i(text.begin(), text.end(), span), end; i != end; ++i) {
        const auto mask = static_cast<unsigned>(std::stoul((*i)[3], nullptr, 16));
        const auto last = std::min<std::size_t>(plan.keys.size(), countdown + std::stoul((*i)[2]));
        for (auto tick = countdown + std::stoul((*i)[1]); tick < last; ++tick) plan.keys[tick] |= mask;
    }
    return plan;
}

void check(const Recording &recording, const Plan &plan, std::span<const std::byte> track,
           std::span<const std::byte> vehicle) {
    const auto decoded_course = formats::decode_asphalt_duell_course_payload(track);
    const auto &course = std::get<formats::AsphaltDuellCoursePayloadView>(decoded_course);
    const auto decoded_mesh = formats::decode_asphalt_duell_mesh_payload(vehicle);
    const auto &mesh = std::get<formats::AsphaltDuellMeshPayloadView>(decoded_mesh);
    const auto world = CourseCollisionWorld::from_course_payload(course);
    // As the state oracle drives them (analysis/qa_harness/state_oracle.cpp).
    auto parameters = OriginalVehicleParameters::from_model_index(plan.model);
    parameters.model_contact_anchors = original_model_contact_anchors(mesh);
    if (!apply_original_model_collision_ellipse(parameters, mesh)) throw std::runtime_error("missing model geometry");
    auto car = make_original_race_start_state(course, mesh, OriginalRaceMode::time_trial).value();
    car.current_health = car.max_health = parameters.max_health;
    TimeTrialSession session(
        make_time_trial_config(course, original_model_start_half_extent(mesh), 1, parameters.max_health));
    SkidMarkPool skids;
    OriginalSmokePool smoke;
    if (!step_original_vehicle(car, {}, parameters, world, &skids, &smoke, true))
        throw std::runtime_error("the first step was rejected");
    car.tick = 0;

    app::ShortcutWarnings warnings;
    int shown = -1, hidden = -1;
    const auto fine = [&](bool ok, const std::string &what) {
        if (!ok) throw std::runtime_error(std::string(recording.name) + ": " + what);
    };
    for (std::size_t i = 0; i < plan.keys.size(); ++i) {
        const auto keys = plan.keys[i];
        const int tick = static_cast<int>(i) - countdown;
        auto input = original_input_from_drive_keys((keys & 4U) != 0U, (keys & 8U) != 0U, (keys & 1U) != 0U,
                                                    (keys & 2U) != 0U);
        const auto line = session.driver().last_segment;
        if (session.begin_tick()) input = {};
        const bool driving = session.pre_step(car, input, false, &world);
        fine(step_time_trial_vehicle(driving, car, input, parameters, world, &skids, &smoke), "step rejected");
        session.post_step(car);
        skids.step_lifetimes();
        (void)skids.take_emitted_segments();
        warnings.step(session, car);

        const auto &driver = session.driver();
        if (tick == recording.event)
            fine(driver.last_segment != line && driver.checkpoint_progress == recording.checkpoint &&
                     driver.laps_started == recording.lap,
                 "the drive left the recorded way");
        if (warnings.visible(0) && shown < 0) shown = tick;
        if (!warnings.visible(0) && shown >= 0 && hidden < 0) hidden = tick;
        fine(!warnings.visible(0) || hidden < 0, "shown again at " + std::to_string(tick));
    }
    fine(shown == recording.shown && hidden == recording.hidden,
         "shown from " + std::to_string(shown) + " to " + std::to_string(hidden));
}

} // namespace

int main(int argc, char **argv) try {
    if (argc != 2) return 2;
    std::ifstream file(argv[1], std::ios::binary | std::ios::ate);
    if (!file) return 77;
    std::vector<std::byte> dat(static_cast<std::size_t>(file.tellg()));
    file.seekg(0);
    file.read(reinterpret_cast<char *>(dat.data()), static_cast<std::streamsize>(dat.size()));
    const auto index = std::get<formats::DatfileIndex>(formats::parse_datfile_index(
        std::span<const std::byte>(dat).first(formats::datfile_index_size), dat.size()));
    const auto resource = [&](std::size_t id) {
        const auto entry = index.entry(id).value();
        return std::span<const std::byte>(dat).subspan(entry.offset, entry.length);
    };
    for (const auto &recording : recordings) {
        const auto plan = load(std::string(MCR_SCENARIOS "/") + recording.name + ".json");
        check(recording, plan, resource(plan.course),
              resource(formats::asphalt_duell_vehicle_model_resource_id(plan.model, 8).value()));
    }
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}
