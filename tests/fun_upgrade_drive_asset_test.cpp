// MCR-13 engine-level driving regression on the canonical course (world 41), model 4 (Van).
//
// Observed reference: mcr13-nitro-m4-e3-a (round 19, fun_upgrade_runtime.py --model 4 --motor 3,
// throttle 500..900). The Nitro press in that run did not register (no fun_extra.bin, and
// observed_special reports nothing bought), so the recorded motion is a plain engine-level-3
// drive. The native replay of that drive with the Nitro bit removed is exact over 900 ticks
// (fun_drive_compare, levels 3,0,0, no extra; worst error 1e-6 in vx, 0 elsewhere).
// With FUN_EXTRA_DIK=0x39 in the shim config the press registers: mcr13-v5-nitro-m4-e3-b and
// mcr13-v5-jump-m3-e3-b consume the charge at tick 504, and the boosted runs are pinned below.
//
// Observed Original rows (telemetry, float32 precision, speed = planar |v|):
//   * tick 0: pose x 5.482646471256892, y -2.4862428307533264, yaw 1.570796327 (exact bits pinned below);
//   * tick 550: speed 1.727496, y -2.127229, x 5.482646;
//   * tick 600: speed 2.599411, y -1.181101, x 5.482646;
//   * health 100 until tick 636, 92 from 636, 90 from 681 (cause not identified in this run).
// The test runs CombatScenario with the same grid pose, engine level 3 and throttle span, and
// checks those rows. It is native-only evidence against the recorded rows; the Original is not run.
// The canonical DAT (argv[1]) is required; the test exits with status 77 when it is absent.

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/combat_scenario.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <variant>
#include <vector>

using namespace mcr::simulation;

namespace {

constexpr std::uint32_t dat_size = 475009693U;
constexpr std::size_t course_world = 41U;
constexpr std::size_t model_van = 4U;   // Van, engine level 3 in the observed run
constexpr std::size_t model_micro = 0U; // second car, parked far from the track of P0
constexpr std::size_t model_pickup = 3U; // Pickup, engine 3 in the Jumpjets capture
constexpr std::uint64_t end_tick = 900U;
constexpr std::uint64_t throttle_start = 500U;  // manifest key span 500:900 (throttle held on [500, 900))
constexpr int engine_level = 3;
constexpr double tolerance = 2e-5;

// Per-model regression (MCR-13 upgrade drive, models 1 to 7 at engine, tire and armor level 5).
// Each case is one garage-bought run (observed, mcr13-upg-m<model>-555-drive, world 41, P1 absent):
// throttle, steer left and right, brake, then reverse with steer both ways (model_drive_keys).
// The rows are the Original's telemetry at the listed ticks (x, y, planar vx, vy), with the tick-0
// pose and the health at tick 899. fun_drive_compare.py replays every run within 8.0e-7 (model 5,
// vy) over 900 ticks at the default 2e-5 tolerance, with no first mismatch. Model 0 is covered by
// the drive runs listed in MCR-13-UPGRADE-DRIVE-PARITY.md.
struct ModelDriveRow {
    std::uint64_t tick;
    double x;
    double y;
    double vx;
    double vy;
};

struct ModelDriveCase {
    std::size_t model;
    std::array<double, 6> pose;  // pos x, y, z, yaw, forward x, forward y at tick 0
    std::array<ModelDriveRow, 7> rows;
    std::int32_t health_899;
};

// START, END (half-open) and the shim key mask, as in fun_pair_replay.cpp: 0x01 up, 0x02 down,
// 0x04 left, 0x08 right.
struct ModelDriveKeys {
    std::uint64_t start;
    std::uint64_t end;
    std::uint32_t mask;
};

constexpr std::array<ModelDriveKeys, 8> model_drive_keys{{
    {500U, 540U, 0x01U}, {540U, 580U, 0x05U}, {580U, 620U, 0x01U}, {620U, 660U, 0x09U},
    {660U, 700U, 0x02U}, {700U, 760U, 0x02U}, {760U, 800U, 0x06U}, {800U, 840U, 0x0aU},
}};

constexpr std::uint64_t model_drive_end_tick = 899U;

const std::array<ModelDriveCase, 7> model_drive_cases{{
    {1, {5.482646470652574, -2.472417637705803, 0.0, 1.570796327, -2.0510342851735343e-10, 1.0}, {{
        {540, 5.4827364656255595, -2.2680514657163022, -0.021598284231544154, 1.2710600346832046},
        {600, 5.01573560593328, -1.4571801224341339, -1.8009798647429731, 1.533038622478394},
        {660, 4.066413427304154, -0.6212461975444198, -1.2825427882990952, 2.022455532450705},
        {720, 3.6691447966590096, -0.2957435035980318, -0.41837949900501364, -0.5289895972812396},
        {780, 3.4639066393504416, -1.0341048892269522, -0.8889591046280564, -1.9806363237911762},
        {840, 2.9934503944570325, -1.5238674846575366, 0.3296725733989754, 0.4082592857345716},
        {899, 3.146025010669453, -1.3349224256437098, 0.2920168643992051, 0.3616272814353541},
    }}, 150},
    {2, {5.482646471856046, -2.499949872493744, 0.0, 1.570796327, -2.0510342851735343e-10, 1.0}, {{
        {540, 5.482701956807007, -2.3223785461682898, -0.01331623836684606, 1.1129948860172376},
        {600, 5.084134443762816, -1.5155893230713384, -1.6463720131186008, 1.8061424979125862},
        {660, 4.216451127541886, -0.4515092214011296, -1.2142022631165994, 2.455387951214929},
        {720, 3.8215912972578536, 0.15935863352919832, -0.4431726978643834, 0.1638581449146766},
        {780, 3.6628859257769317, -0.2347000683334779, -0.749678282993271, -1.4753974534901366},
        {840, 2.987807597706221, -1.1041058558478676, -1.2035950914133362, -2.203075941218954},
        {899, 2.8099423776851875, -1.52451775631317, 0.0, 0.0},
    }}, 167},
    {3, {5.482646471246562, -2.486006513237953, 0.0, 1.570796327, -2.0510342851735343e-10, 1.0}, {{
        {540, 5.482878088138387, -2.1524046650763715, -0.05558448084971058, 1.9961628292520037},
        {600, 4.788083903457708, -1.2707725459464008, -2.4155931058500855, 0.7260680031591462},
        {660, 3.5126169418954167, -0.973167449226391, -1.8766660007150555, 1.4435808176057652},
        {720, 3.2496482616600266, -1.1280339976231817, 0.36226920672689095, -1.821250287562936},
        {780, 3.4415746230126074, -2.395342087664508, -0.24114788413072005, -2.696577545829319},
        {840, 3.1963313714869814, -3.2613417145278936, -0.5348092511550885, -1.5157328975882176},
        {899, 3.1184931061683923, -3.7633911721538706, -0.01079610532269258, -0.5160203995587582},
    }}, 190},
    {4, {5.482646471256892, -2.4862428307533264, 0.0, 1.570796327, -2.0510342851735343e-10, 1.0}, {{
        {540, 5.482781829981172, -2.1776140358012603, -0.032485299852882975, 1.8783675833414628},
        {600, 4.828045395370485, -1.1026774320210804, -2.1306287073100503, 2.0871876889493537},
        {660, 4.022012495610474, 0.12953339112545473, -0.23517747020689078, 2.9044691303757926},
        {720, 3.9345380771677942, 0.5472153635976719, -0.1570271614639899, -0.8355799802899266},
        {780, 3.827204698480496, -0.48968385224937105, -0.6836263243871012, -2.673296650687503},
        {840, 3.1275138501215705, -1.692318402294183, -0.8260863716761806, -2.7792242964149008},
        {899, 3.3303138675025044, -2.3040937892042113, 0.014240732817957874, -0.7955635475022229},
    }}, 193},
    {5, {5.4826464715564684, -2.493096351623535, 0.0, 1.570796327, -2.0510342851735343e-10, 1.0}, {{
        {540, 5.482457806013351, -2.132231139213077, -0.0226398567425282, 2.1965718610745104},
        {600, 4.848938198835979, -0.9375740077267108, -2.533863395438138, 1.7323308448424988},
        {660, 3.392857849739839, -0.19440613278406288, -2.337104646963906, 2.0530663936828772},
        {720, 2.8740073874494305, -0.16417905864581106, 0.0021761994582633996, -1.6424577502179825},
        {780, 3.079646940106275, -1.5470165959509707, -0.026437818802490305, -3.297563035953047},
        {840, 3.1645414901772453, -2.497162418663038, -0.6967215179852859, -2.372023478197655},
        {899, 3.114774909954573, -3.3739170622261243, 0.10048245812442465, -1.2857980832796754},
    }}, 172},
    {6, {5.48264647139635, -2.4894332736730576, 0.0, 1.570796327, -2.0510342851735343e-10, 1.0}, {{
        {540, 5.482847359650486, -2.1180549246396363, -0.04821137467483994, 2.2617204090730123},
        {600, 4.681465098998606, -0.871058793171909, -2.7870793511089156, 1.9632521254194715},
        {660, 3.2194810908681015, 0.0718877487265204, -2.095199319272268, 2.4513706668097397},
        {720, 2.6644320811327984, 0.16913832468590287, -0.3506308178346985, -1.7228450578861036},
        {780, 2.5919709140216556, -1.287214278554845, -0.6969416533047231, -3.351282688869165},
        {840, 2.2236409842289357, -1.3533146599342705, -0.7498456844846607, 0.6032500642179108},
        {899, 2.1344865731547364, -1.1947446404863957, 0.07964283678896726, 0.18202161496921349},
    }}, 165},
    {7, {5.4826464711949106, -2.4848248660564423, 0.0, 1.570796327, -2.0510342851735343e-10, 1.0}, {{
        {540, 5.482840419751687, -2.0915620419072334, -0.04654621951964025, 2.4038860536043027},
        {600, 4.720971077183453, -0.6641245021053672, -2.7407275036996133, 2.571795411360647},
        {660, 3.290084205103077, 0.6245101350860898, -1.9655055837863622, 3.014955335495586},
        {720, 2.7525002708641866, 0.9044301435816293, -0.38793983996002, -1.5083652832784982},
        {780, 2.675574503527538, -0.5755231379563825, -0.6668943749668568, -3.6384972292198654},
        {840, 1.999465472077523, -1.2339970199951116, -1.4511974980132687, -0.16125589349751254},
        {899, 1.6009517867682095, -1.424513368442853, -0.24301764141255694, -0.5866964860493822},
    }}, 170},
}};

double from_bits(std::uint64_t bits) {
    double value = 0.0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

bool load_bytes(std::ifstream& file, std::size_t offset, std::vector<std::byte>& out) {
    file.clear();
    file.seekg(static_cast<std::streamoff>(offset));
    return static_cast<bool>(file.read(reinterpret_cast<char*>(out.data()),
                                       static_cast<std::streamsize>(out.size())));
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "FAIL: expected canonical DAT path\n";
        return 1;
    }
    const std::filesystem::path path(argv[1]);
    std::error_code error;
    if (!std::filesystem::exists(path, error) && !error) {
        std::cout << "SKIP: canonical DAT is absent\n";
        return 77;
    }
    if (error || std::filesystem::file_size(path, error) != dat_size || error) {
        std::cerr << "FAIL: incorrect DAT size or unreadable path\n";
        return 1;
    }
    int failures = 0;
    const auto check = [&](bool ok, const std::string& label) {
        if (!ok) {
            std::cerr << "FAIL: " << label << "\n";
            ++failures;
        }
    };

    std::ifstream file(path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) {
        std::cerr << "FAIL: DAT index read\n";
        return 1;
    }
    const auto parsed = mcr::formats::parse_datfile_index(raw, dat_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) {
        std::cerr << "FAIL: DAT index parse\n";
        return 1;
    }
    const auto load_course = [&](std::size_t world, std::vector<std::byte>& storage)
        -> std::optional<mcr::formats::AsphaltDuellCoursePayloadView> {
        const auto extent = index->entry(world);
        if (!extent || extent->length > mcr::formats::asphalt_duell_course_max_payload_size)
            return std::nullopt;
        storage.resize(extent->length);
        if (!load_bytes(file, extent->offset, storage)) return std::nullopt;
        const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(storage);
        const auto* view = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
        if (!view || !view->has_face_grid) return std::nullopt;
        return *view;
    };
    std::vector<std::byte> course_bytes;
    const auto course_view = load_course(course_world, course_bytes);
    if (!course_view) {
        std::cerr << "FAIL: world 41 course payload\n";
        return 1;
    }
    const auto course = CourseCollisionWorld::from_course_payload(*course_view);

    const auto load_model = [&](std::size_t model_index, std::vector<std::byte>& storage)
        -> std::optional<mcr::formats::AsphaltDuellMeshPayloadView> {
        const auto resource = mcr::formats::asphalt_duell_vehicle_model_resource_id(model_index, 8);
        if (!resource) return std::nullopt;
        const auto extent = index->entry(*resource);
        if (!extent || extent->length > mcr::formats::asphalt_duell_mesh_max_payload_size)
            return std::nullopt;
        storage.assign(extent->length, std::byte{});
        if (!load_bytes(file, extent->offset, storage)) return std::nullopt;
        const auto decoded = mcr::formats::decode_asphalt_duell_mesh_payload(storage);
        const auto* view = std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(&decoded);
        if (!view) return std::nullopt;
        return *view;
    };
    std::vector<std::byte> storage_van;
    std::vector<std::byte> storage_micro;
    std::vector<std::byte> storage_pickup;
    const auto view_van = load_model(model_van, storage_van);
    const auto view_micro = load_model(model_micro, storage_micro);
    const auto view_pickup = load_model(model_pickup, storage_pickup);
    if (!view_van || !view_micro || !view_pickup) {
        std::cerr << "FAIL: vehicle model payload\n";
        return 1;
    }

    // Grid pose of P0 (exact bit patterns of the observed run's tick-0 telemetry, facing +Y).
    CombatParticipantSpec p0 = production_participant(0, model_van, *view_van);
    p0.engine_upgrade_level = engine_level;
    p0.tire_upgrade_level = 0;
    p0.armor_upgrade_level = 0;
    p0.initial.pos_x = from_bits(0x4015ee3ae0665008ULL);
    p0.initial.pos_y = from_bits(0xc003e3d348000000ULL);
    p0.initial.pos_z = 0.0;
    p0.initial.ground_z = 0.0;
    p0.initial.yaw = from_bits(0x3ff921fb54524550ULL);
    p0.initial.forward_x = from_bits(0xbdec306f72d00000ULL);
    p0.initial.forward_y = from_bits(0x3ff0000000000000ULL);
    p0.initial.car_active = true;
    p0.script.assign(end_tick + 1U, CombatScriptInput{});
    for (std::uint64_t t = throttle_start; t < end_tick; ++t) p0.script[t].vehicle.throttle = 1.0F;

    // P1 is a parked Micro far from the track, so it cannot touch P0 (no car-to-car step).
    CombatParticipantSpec p1 = production_participant(1, model_micro, *view_micro);
    p1.engine_upgrade_level = 0;
    p1.tire_upgrade_level = 0;
    p1.armor_upgrade_level = 0;
    p1.initial.pos_x = -7.0;
    p1.initial.pos_y = 2.4;
    p1.initial.pos_z = 0.5;
    p1.initial.ground_z = 0.5;
    p1.initial.yaw = 1.570796;
    p1.initial.forward_x = 0.0;
    p1.initial.forward_y = 1.0;
    p1.initial.car_active = true;
    p1.script.assign(end_tick + 1U, CombatScriptInput{});

    CombatScenarioConfig config;
    config.participants = {p0, p1};
    CombatScenario scenario(course, config);

    std::optional<double> y_550;
    std::optional<double> speed_550;
    std::optional<double> y_600;
    std::optional<double> speed_600;
    std::optional<double> x_600;
    std::optional<std::int32_t> health_600;
    std::optional<std::int32_t> health_690;
    for (std::uint64_t t = 0; t <= end_tick; ++t) {
        const auto& record = scenario.step();
        const auto& sample = record.participants[0];
        const double speed = std::hypot(sample.velocity[0], sample.velocity[1]);
        if (record.tick == 550U) {
            y_550 = sample.position[1];
            speed_550 = speed;
        }
        if (record.tick == 600U) {
            y_600 = sample.position[1];
            x_600 = sample.position[0];
            speed_600 = speed;
            health_600 = sample.health;
        }
        if (record.tick == 690U) health_690 = sample.health;
    }

    check(y_550 && std::fabs(*y_550 - (-2.127229)) < tolerance,
          "engine 3 drive: P0 y at tick 550 matches the observed row (-2.127229)");
    check(speed_550 && std::fabs(*speed_550 - 1.727496) < tolerance,
          "engine 3 drive: P0 planar speed at tick 550 matches the observed row (1.727496)");
    check(y_600 && std::fabs(*y_600 - (-1.181101)) < tolerance,
          "engine 3 drive: P0 y at tick 600 matches the observed row (-1.181101)");
    check(speed_600 && std::fabs(*speed_600 - 2.599411) < tolerance,
          "engine 3 drive: P0 planar speed at tick 600 matches the observed row (2.599411)");
    check(x_600 && std::fabs(*x_600 - 5.482646) < tolerance,
          "engine 3 drive: P0 holds x 5.482646 along the straight");
    check(health_600 && *health_600 == 100, "engine 3 drive: P0 health is 100 at tick 600");
    check(health_690 && *health_690 == 90, "engine 3 drive: P0 health is 90 at tick 690 (observed 90 from 681)");

    // Nitro boost (MCR-13 scenario 5, capture mcr13-v5-nitro-m4-e3-b): the same drive with the
    // Nitro extra (ID 1, garage charge 1) and its key held over the original poll span 500..505.
    // The Original consumes the charge at tick 504 (fun_extra.bin: live charge 1 -> 0) and its
    // boosted planar speed is 2.785621 at 550 and 3.348056 at 600, against 1.727496 and
    // 2.599411 without the boost. fun_drive_compare replays the same run exactly (worst 1e-6).
    CombatParticipantSpec p0_nitro = p0;
    p0_nitro.extra_id = 1;
    p0_nitro.equipment.extra_remaining = 1U;
    for (std::uint64_t t = 500U; t < 506U; ++t) p0_nitro.script[t].extra_held = true;
    CombatScenarioConfig nitro_config;
    nitro_config.participants = {p0_nitro, p1};
    CombatScenario nitro_scenario(course, nitro_config);
    std::optional<double> nitro_speed_550;
    std::optional<double> nitro_speed_600;
    for (std::uint64_t t = 0; t <= end_tick; ++t) {
        const auto& record = nitro_scenario.step();
        const auto& sample = record.participants[0];
        const double speed = std::hypot(sample.velocity[0], sample.velocity[1]);
        if (record.tick == 550U) nitro_speed_550 = speed;
        if (record.tick == 600U) nitro_speed_600 = speed;
    }
    check(nitro_speed_550 && std::fabs(*nitro_speed_550 - 2.785621) < tolerance,
          "nitro boost: P0 planar speed at tick 550 matches the Original (2.785621)");
    check(nitro_speed_600 && std::fabs(*nitro_speed_600 - 3.348056) < tolerance,
          "nitro boost: P0 planar speed at tick 600 matches the Original (3.348056)");

    // Jumpjets (MCR-13 scenario 5, capture mcr13-v5-jump-m3-e3-b): Pickup (model 3) at engine
    // level 3, Jumpjets ID 0, charge 1, key held over 500..505. The Original consumes the charge at
    // tick 504; its planar speed is 0.087567 at 550 and 0.085875 at 600. fun_drive_compare replays
    // the run exactly (worst 7e-7 in vx).
    CombatParticipantSpec p0_jump = production_participant(0, model_pickup, *view_pickup);
    p0_jump.engine_upgrade_level = engine_level;
    p0_jump.tire_upgrade_level = 0;
    p0_jump.armor_upgrade_level = 0;
    p0_jump.initial = p0.initial;
    p0_jump.script = p0.script;
    p0_jump.extra_id = 0;
    p0_jump.equipment.extra_remaining = 1U;
    for (std::uint64_t t = 500U; t < 506U; ++t) p0_jump.script[t].extra_held = true;
    CombatScenarioConfig jump_config;
    jump_config.participants = {p0_jump, p1};
    CombatScenario jump_scenario(course, jump_config);
    std::optional<double> jump_speed_550;
    std::optional<double> jump_speed_600;
    for (std::uint64_t t = 0; t <= end_tick; ++t) {
        const auto& record = jump_scenario.step();
        const auto& sample = record.participants[0];
        const double speed = std::hypot(sample.velocity[0], sample.velocity[1]);
        if (record.tick == 550U) jump_speed_550 = speed;
        if (record.tick == 600U) jump_speed_600 = speed;
    }
    check(jump_speed_550 && std::fabs(*jump_speed_550 - 0.087567) < tolerance,
          "jumpjets: P0 planar speed at tick 550 matches the Original (0.087567)");
    check(jump_speed_600 && std::fabs(*jump_speed_600 - 0.085875) < tolerance,
          "jumpjets: P0 planar speed at tick 600 matches the Original (0.085875)");

    // Per-model drive regression (see model_drive_cases). P1 is parked as above.
    for (const auto& drive : model_drive_cases) {
        std::vector<std::byte> storage_model;
        const auto view_model = load_model(drive.model, storage_model);
        if (!view_model) {
            std::cerr << "FAIL: model " << drive.model << " payload\n";
            ++failures;
            continue;
        }
        CombatParticipantSpec p = production_participant(0, drive.model, *view_model);
        p.engine_upgrade_level = 5;
        p.tire_upgrade_level = 5;
        p.armor_upgrade_level = 5;
        // production_participant reads the levels before they are set here, so the starting
        // health is recomputed from the purchased armor (the Original starts at max health).
        const auto params = OriginalVehicleParameters::from_model_index(drive.model, 5, 5, 5);
        p.initial.max_health = params.max_health;
        p.initial.current_health = params.max_health;
        p.initial.pos_x = drive.pose[0];
        p.initial.pos_y = drive.pose[1];
        p.initial.pos_z = drive.pose[2];
        p.initial.ground_z = drive.pose[2];
        p.initial.yaw = drive.pose[3];
        p.initial.forward_x = drive.pose[4];
        p.initial.forward_y = drive.pose[5];
        p.initial.car_active = true;
        // Key masks per tick: opposite keys of one axis cancel (throttle = up - down, steer = right - left).
        std::vector<std::uint32_t> masks(model_drive_end_tick + 1U, 0U);
        for (const auto& span : model_drive_keys) {
            for (std::uint64_t t = span.start; t < span.end && t <= model_drive_end_tick; ++t) {
                masks[t] |= span.mask;
            }
        }
        p.script.assign(model_drive_end_tick + 1U, CombatScriptInput{});
        for (std::uint64_t t = 0; t <= model_drive_end_tick; ++t) {
            const std::uint32_t mask = masks[t];
            const bool up = (mask & 0x01U) != 0U;
            const bool down = (mask & 0x02U) != 0U;
            const bool left = (mask & 0x04U) != 0U;
            const bool right = (mask & 0x08U) != 0U;
            if (up || down) p.script[t].vehicle.throttle = (up ? 1.0F : 0.0F) - (down ? 1.0F : 0.0F);
            if (left || right) p.script[t].vehicle.steering = (right ? 1.0F : 0.0F) - (left ? 1.0F : 0.0F);
        }
        CombatScenarioConfig model_config;
        model_config.participants = {p, p1};
        CombatScenario model_scenario(course, model_config);
        double worst = 0.0;
        std::optional<std::int32_t> health_end;
        for (std::uint64_t t = 0; t <= model_drive_end_tick; ++t) {
            const auto& record = model_scenario.step();
            const auto& sample = record.participants[0];
            if (record.tick == model_drive_end_tick) health_end = sample.health;
            for (const auto& row : drive.rows) {
                if (record.tick != row.tick) continue;
                worst = std::max({worst, std::fabs(sample.position[0] - row.x),
                                  std::fabs(sample.position[1] - row.y),
                                  std::fabs(sample.velocity[0] - row.vx),
                                  std::fabs(sample.velocity[1] - row.vy)});
            }
        }
        const std::string label = "model " + std::to_string(drive.model) + " upgrade drive";
        std::cout << label << ": worst error " << worst << " over " << drive.rows.size()
                  << " rows, health at 899 " << (health_end ? *health_end : -1) << "\n";
        check(worst < tolerance, label + ": P0 position and planar velocity match the Original rows");
        check(health_end && *health_end == drive.health_899,
              label + ": P0 health at tick 899 matches the Original");
    }

    // World 46, mcr13-r13-haz46-parked-a. The pose belongs at 499. Parking
    // on the hazard from tick 0 changes the phase of its 24-tick cooldown.
    std::vector<std::byte> hazard_bytes;
    const auto hazard_view = load_course(46U, hazard_bytes);
    if (!hazard_view) {
        std::cerr << "FAIL: world 46 course payload\n";
        return 1;
    }
    const auto hazard_course = CourseCollisionWorld::from_course_payload(*hazard_view);
    auto parked = production_participant(0, model_micro, *view_micro);
    parked.initial.pos_x = -0.27851443737745285;
    parked.initial.pos_y = 7.002097129821777;
    parked.initial.yaw = 1.570796;
    parked.initial.forward_x = 0.0;
    parked.initial.forward_y = 1.0;
    parked.initial.car_active = true;
    // R229 bought armor 5 in a solo session. The second car in this harness
    // stays parked, with collisions disabled. Only the reference P0 is compared.
    struct HazardSample {
        int tick;
        int health;
        int source;
        int clock;
        bool active;
    };
    constexpr std::array<HazardSample, 13> armored_rows{{
        {480, 160, -1, -482, true}, {499, 140, 0, 40, true},
        {523, 120, 0, 40, true},    {547, 100, 0, 40, true},
        {571, 80, 0, 40, true},     {595, 60, 0, 40, true},
        {619, 40, 0, 40, true},     {643, 20, 0, 40, true},
        {667, 0, 0, 40, true},      {691, -20, 0, 40, false},
        {811, 160, -1, -80, true},  {852, 140, 0, 40, true},
        {876, 120, 0, 40, true},
    }};
    for (const int armor : {0, 5}) {
        parked.armor_upgrade_level = armor;
        const auto params = OriginalVehicleParameters::from_model_index(model_micro, 0, 0, armor);
        parked.initial.max_health = parked.initial.current_health = params.max_health;
        parked.initial.fun_recent_damage_ticks = -1;  // inferred from R229 tick 480
        CombatScenarioConfig parked_config;
        parked_config.participants = {parked, p1};
        if (armor == 5) parked_config.session.mode = FunMode::capture_flag;
        CombatScenario stationary(hazard_course, parked_config);
        std::size_t row = 0;
        for (int t = 0; t <= (armor == 5 ? 899 : 560); ++t) {
            if (t == 499)
                stationary.probe_set_car_pose(0, 1.03138, -0.99992, 0, 0, 0, 0);
            (void)stationary.step();
            if (t < 480) continue;
            const auto& car = stationary.car(0);
            if (armor == 0) {
                // R13 has no signed clock samples.
                const int expected = t < 499 ? 60 : t < 523 ? 40 : t < 547 ? 20 : 0;
                check(car.current_health == expected && car.car_active &&
                          car.fun_last_damage_source == (t < 499 ? -1 : 0),
                      "world 46 parked Micro at " + std::to_string(t));
                continue;
            }
            if (row + 1 < armored_rows.size() && t == armored_rows[row + 1].tick) ++row;
            const auto& expected = armored_rows[row];
            check(car.current_health == expected.health && car.car_active == expected.active &&
                      car.fun_last_damage_source == expected.source &&
                      car.fun_recent_damage_ticks == expected.clock - (t - expected.tick),
                  "world 46 armor 5 health, activation, cause and clock at " + std::to_string(t));
        }
    }

    if (failures == 0) std::cout << "PASS: fun upgrade drive (model 4 Nitro boost, model 3 Jumpjets, engine level 3; models 1 to 7 at levels 5/5/5)\n";
    return failures == 0 ? 0 : 1;
}
