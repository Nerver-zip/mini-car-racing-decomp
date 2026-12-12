// Deterministic multi-participant combat scenarios through the production
// projectile, damage, attribution, lifecycle and physics code.
//
// Fixtures (course, placements, scripts, loadouts) live in this file. The
// runner in mcr/simulation/combat_scenario.hpp is exercised as shipped; no
// fixture path awards damage, kills or respawns directly.

#include "mcr/simulation/combat_scenario.hpp"

#include "combat_test_model.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace mcr::simulation;

namespace {

// Flat, faced ground (two CW triangles), same convention as the physics tests.
CourseCollisionWorld ground_course(float half_extent) {
    std::vector<mcr::formats::AsphaltDuellCoursePoint> verts{
        {-half_extent, -half_extent, 0.0F},
        {half_extent, -half_extent, 0.0F},
        {half_extent, half_extent, 0.0F},
        {-half_extent, half_extent, 0.0F},
    };
    CourseTriangleFace tri0{};
    tri0.vertices = {0, 3, 2};
    tri0.neighbors = {0, 0, 1};
    tri0.face_id = 0;
    CourseTriangleFace tri1{};
    tri1.vertices = {0, 2, 1};
    tri1.neighbors = {0, 0, 0};
    tri1.face_id = 1;
    return CourseCollisionWorld::from_triangles(std::move(verts), {tri0, tri1}, half_extent);
}

constexpr std::size_t kModel = 2U;  // default cruiser parameters
constexpr float kMuzzleHalfExtent = 0.09F;  // captured QA fixture value

// Fixture vehicle: production defaults with a fixture pose on the ground.
CombatParticipantSpec car(std::uint8_t id, double x, double y, double yaw, std::int32_t health) {
    std::array<std::byte, 64U> encoded{};
    const auto model = combat_test::make_combat_test_model(encoded);
    auto spec = production_participant(id, kModel, model);
    spec.initial.pos_x = x;
    spec.initial.pos_y = y;
    spec.initial.pos_z = 0.0;
    spec.initial.yaw = yaw;
    spec.initial.forward_x = std::cos(yaw);
    spec.initial.forward_y = std::sin(yaw);
    spec.initial.face_id = 0;
    spec.initial.current_health = health;
    spec.muzzle_half_extent = kMuzzleHalfExtent;
    return spec;
}

// Script helpers: a script is one entry per tick.
std::vector<CombatScriptInput> script(std::size_t ticks) {
    return std::vector<CombatScriptInput>(ticks);
}
void fire(std::vector<CombatScriptInput>& s, std::size_t begin, std::size_t end, std::size_t slot = 0) {
    for (std::size_t t = begin; t < end && t < s.size(); ++t) s[t].fire_held[slot] = true;
}
void drive(std::vector<CombatScriptInput>& s, std::size_t begin, std::size_t end, float throttle) {
    for (std::size_t t = begin; t < end && t < s.size(); ++t) s[t].vehicle.throttle = throttle;
}

FunRefillSlot slot(std::uint32_t rounds) { return {1U, 1U, rounds}; }

std::size_t count_hits(const CombatScenario& sc, std::uint8_t attacker, std::uint8_t victim,
                       std::int32_t weapon) {
    std::size_t n = 0;
    for (const auto& h : sc.hits_dealt(attacker))
        if (h.victim == victim && h.weapon_id == weapon) ++n;
    return n;
}

std::size_t fire_events(const CombatScenario& sc, std::uint8_t participant, std::uint8_t slot_bit) {
    std::size_t n = 0;
    for (const auto& record : sc.telemetry())
        for (const auto& s : record.shooters)
            if (s.participant == participant && (s.fired_mask & slot_bit) != 0U) ++n;
    return n;
}

std::string telemetry_text(const CombatScenario& sc) {
    std::ostringstream out;
    sc.write_telemetry_jsonl(out);
    return out.str();
}

// Original P0 trajectory (tick, x, y, planar vx, planar vy) of the captured mcr13-mine-m4-rear-b
// run (MCR-13-PAIR-REPLAY-STEERING.md): model 4 with no upgrades, left steering latched on the
// 6-tick polls from tick 504 (driver steer byte -100, held), throttle from 504. Observed values;
// the test needs no game asset.
struct OriginalSteerRow {
    std::uint64_t tick;
    double x;
    double y;
    double vx;
    double vy;
};
constexpr std::array<OriginalSteerRow, 42> kOriginalSteerTrace{{
    {504, 4.852646054972987, -1.1997916666748996, -6.002997528797134e-06, 0.024999999279280403},
    {505, 4.852646091017461, -1.1993824800735804, -4.402205390028141e-05, 0.049102373496670744},
    {506, 4.852645841017759, -1.1987729527431046, -0.0001367267470928388, 0.073143160901508},
    {507, 4.85264484810002, -1.197963593855857, -0.0003063563576384083, 0.09712266306598542},
    {508, 4.852642469904375, -1.1969549111790456, -0.0005746461542635077, 0.1210409063769418},
    {509, 4.852637882787565, -1.1957474132951436, -0.0009628323823486452, 0.14489761441311366},
    {510, 4.852630085986048, -1.194341612056468, -0.0014916560137922669, 0.16869218226703847},
    {511, 4.85261790574866, -1.1927380252574538, -0.0021813650639802727, 0.19242365277785614},
    {512, 4.8525999994516305, -1.190937179508459, -0.00305171567767899, 0.2160906946454388},
    {513, 4.852574859706061, -1.1889396132952008, -0.004121972059637545, 0.2396915824002638},
    {514, 4.852540818466288, -1.1867458802081463, -0.005410905059677362, 0.2632241782118174},
    {515, 4.852496051151373, -1.1843565523263218, -0.006936789679397292, 0.2866859155170285},
    {516, 4.852438580786858, -1.1817722237402037, -0.00871740116776271, 0.3100737844644032},
    {517, 4.8523662821826825, -1.1789935141982917, -0.010770010709086753, 0.33338431914111627},
    {518, 4.852276886142835, -1.176021072862469, -0.013111379066339376, 0.3566135866177749},
    {519, 4.852167983732838, -1.1728555821566502, -0.015757750196818757, 0.3797571777545963},
    {520, 4.852037030598784, -1.1694977616939883, -0.01872484358608031, 0.40281019979540783},
    {521, 4.85188135134954, -1.1659483722675905, -0.022027845511643735, 0.42576727074912757},
    {522, 4.851698144013224, -1.162208219889622, -0.025681399820566247, 0.44862251553364635},
    {523, 4.8514844845707605, -1.1582781598639817, -0.02969959806960951, 0.4713695638810556},
    {524, 4.851237331570695, -1.1541591008777887, -0.034095968856501895, 0.49400155001261586},
    {525, 4.850953530832672, -1.1498520090967848, -0.03888346656806015, 0.5165111140728212},
    {526, 4.85062982024685, -1.1453579122497053, -0.044074460221364985, 0.5388904052671938},
    {527, 4.850262834662615, -1.1406779036876507, -0.04968072116821324, 0.5611310867834038},
    {528, 4.849849110880383, -1.1358131464032708, -0.055713410694721986, 0.583224342426659},
    {529, 4.849385092749257, -1.1307648769951677, -0.062183068109704205, 0.6051608848930821},
    {530, 4.848867136362478, -1.1255344095640167, -0.0690995985502478, 0.6269309657207808},
    {531, 4.8482915153473645, -1.1201231395269735, -0.07647225922477231, 0.6485243870633579},
    {532, 4.847654426284365, -1.114532547333009, -0.08430964921426932, 0.6699305147095979},
    {533, 4.846951994193482, -1.1087642020717916, -0.09261969562047223, 0.6911382931033592},
    {534, 4.846180278143836, -1.1028197649570295, -0.10140964182988539, 0.7121362617328979},
    {535, 4.845335276966823, -1.0967009926726263, -0.1106860377460778, 0.7329125727810594},
    {536, 4.844412935035787, -1.0904097405737025, -0.12045472728081089, 0.7534550106574737},
    {537, 4.843409148159314, -1.083947965723845, -0.1307208387193435, 0.7737510126230315},
    {538, 4.8423197695496984, -1.0773177297612109, -0.14148877480673575, 0.7937876908840311},
    {539, 4.841140615877895, -1.07052120157992, -0.15276220472350968, 0.8135518557613026},
    {540, 4.839867473387102, -1.0635606598196488, -0.16454405524130394, 0.8330300403412109},
    {541, 4.838496104086548, -1.0564384951487233, -0.17683650454070637, 0.8522085259409805},
    {542, 4.837022251987866, -1.0491572123365234, -0.18964097522893006, 0.8710733689599741},
    {543, 4.835441649403753, -1.0417194321014425, -0.20295812962120036, 0.8896104284785148},
    {544, 4.833750023287934, -1.034127892728309, -0.21678786694566873, 0.907805394529682},
    {545, 4.831943101591537, -1.0263854514514934, -0.2311293204799133, 0.9256438174046075},
}};

// Original P0 of mcr13-mine-buy-b (MCR-13-PAIR-REPLAY-STEERING.md, right-steer window): model 0
// (Micro) with no upgrades, the grid pose at tick 0, left steer (-1) on polls 504..534, no steer
// key on poll 540, right steer (+1, the D/RIGHT key) from poll 546, throttle held from 500.
// Ticks 504..623 are the observed planar positions and velocities. The run touches a course
// barrier at tick 624 (health 60 to 52, velocity jump), which this flat-ground fixture does not
// model, so the trace stops before it. The test needs no game asset.
constexpr std::array<OriginalSteerRow, 120> kOriginalRightSteerTrace{{
    {504, 5.482646608456854, -2.4388663144947555, -3.342138662358917e-05, 0.041666653262795506},
    {505, 5.48264659423362, -2.438182482873832, -0.0001940500366209853, 0.0820595734383396},
    {506, 5.482645358337816, -2.437162905161399, -0.0005713571868880128, 0.12234810837535859},
    {507, 5.482641084890326, -2.435808462718152, -0.0012514086390382378, 0.1625291467437579},
    {508, 5.48263123893959, -2.434120077281663, -0.0023168547664195777, 0.20259656810212195},
    {509, 5.482612595095955, -2.4320987353560684, -0.0038468888423229966, 0.24254104096614784},
    {510, 5.482581266571089, -2.429745514323215, -0.005917176581853537, 0.2823498568764504},
    {511, 5.4825327348549004, -2.4270616099612887, -0.008599759155092541, 0.32200680146621136},
    {512, 5.48246188025011, -2.424048365049118, -0.011962933548291728, 0.3614920635867671},
    {513, 5.48236301344294, -2.4207072987262723, -0.01607111263376923, 0.40078218357540374},
    {514, 5.482229908277031, -2.417040136270674, -0.020984669223757704, 0.43985004163290325},
    {515, 5.482055835859613, -2.4130488389481597, -0.02675976849034351, 0.4786648870802866},
    {516, 5.481833600084203, -2.408735633583294, -0.03344819158926924, 0.5171924090900595},
    {517, 5.481555574644465, -2.4041030414964553, -0.04109715668292841, 0.5553948490125614},
    {518, 5.4812137415507465, -2.3991539064527734, -0.049749141587685855, 0.5932311540630101},
    {519, 5.48079973112155, -2.3938914212723565, -0.05944171138013135, 0.6306571717743547},
    {520, 5.480304863409443, -2.388319152757043, -0.07020735778461042, 0.6676258838454787},
    {521, 5.479720190947158, -2.3824410646030874, -0.08207335361852945, 0.7040876776795297},
    {522, 5.479036542683936, -2.376261537984699, -0.09506162797476593, 0.7399906531081625},
    {523, 5.478244568935145, -2.3697853895158927, -0.10918866789606833, 0.7752809610466641},
    {524, 5.477334787084637, -2.3630178863316367, -0.12446544357379567, 0.8099031713656458},
    {525, 5.476297627882001, -2.355964758045845, -0.1408973712606503, 0.8438006644779998},
    {526, 5.475123481972479, -2.348632205400899, -0.15848430839275177, 0.8769160429819948},
    {527, 5.4738027464067365, -2.341026905449142, -0.17722058853760156, 0.9091915574737149},
    {528, 5.472325870765321, -2.3331560131646465, -0.19709509187803906, 0.9405695420582422},
    {529, 5.470683402635047, -2.32502715941241, -0.21809136109759633, 0.9709928521780259},
    {530, 5.4688660320093785, -2.316648445278825, -0.24018775259884598, 1.0004053007717018},
    {531, 5.46686463435131, -2.3080284327882596, -0.26335763032150017, 1.0287520853541217},
    {532, 5.46467031195915, -2.299176132098558, -0.2875696001070933, 1.0559802000653464},
    {533, 5.462274433251501, -2.2901009853297403, -0.31278777134561087, 1.0820388300412085},
    {534, 5.459668669836333, -2.280812847170338, -0.33897206338744024, 1.1068797176761265},
    {535, 5.456845030900131, -2.271321962535027, -0.36607853125675005, 1.1304575017565934},
    {536, 5.453795894834483, -2.2616389414984024, -0.3940597225558258, 1.1527300210822728},
    {537, 5.450514037813811, -2.2517747318235175, -0.4228650530796349, 1.173658581234506},
    {538, 5.446992659186353, -2.2417405894028506, -0.4524411978552399, 1.1932081813956879},
    {539, 5.443225403562034, -2.231548046954408, -0.48273249256795836, 1.211347699289252},
    {540, 5.439110916746801, -2.2212261754166067, -0.49373841782808353, 1.2386245845361292},
    {541, 5.434906071788156, -2.210683343676948, -0.5045813950373675, 1.2651398087590096},
    {542, 5.430612248856381, -2.199926012780014, -0.5152587518130107, 1.2908797076320881},
    {543, 5.426230875334367, -2.1889607264474513, -0.5257648226416227, 1.3158343599074998},
    {544, 5.421764218675508, -2.1777937599972765, -0.5359987990630626, 1.3400359740209493},
    {545, 5.417214816509666, -2.1664313324003865, -0.545928259901168, 1.3634913116268075},
    {546, 5.41235825658352, -2.1549949100744965, -0.5460268012586297, 1.387427609917379},
    {547, 5.407637857982331, -2.143307796359766, -0.528704113314877, 1.4171351682750495},
    {548, 5.403064311356044, -2.131376625503248, -0.5101294103203475, 1.4460018609156742},
    {549, 5.398647946055505, -2.119208360347503, -0.4903472362169532, 1.4739900227479414},
    {550, 5.3943987165394365, -2.1068102657371552, -0.4694036349144968, 1.501065235036585},
    {551, 5.390326190881959, -2.0941898818969924, -0.4473458601358273, 1.5271963286629073},
    {552, 5.386439541682968, -2.0813549978712045, -0.4242220973731202, 1.552355358253392},
    {553, 5.382747539250806, -2.0683136252617906, -0.40008119603510794, 1.5765175512510932},
    {554, 5.379258546981545, -2.0550739724567264, -0.37497241837563, 1.599661233385653},
    {555, 5.3759805187972285, -2.041644419531192, -0.3489452094542582, 1.6217677332077451},
    {556, 5.37292099841319, -2.0280334939978255, -0.3220489779196917, 1.6428212715228248},
    {557, 5.370087120387728, -2.014249847506027, -0.2943329000347848, 1.6628088356918518},
    {558, 5.367485612728044, -2.0003022336132394, -0.2658457406389438, 1.681720043352302},
    {559, 5.365122800929121, -1.9861994867010966, -0.23663569601597248, 1.699546997327432},
    {560, 5.363004613212469, -1.9719505021090054, -0.20675024665396965, 1.7162841360614494},
    {561, 5.361136586972955, -1.9575642174963872, -0.17623604112909247, 1.7319280785318782},
    {562, 5.359523876105921, -1.9430495954864364, -0.1451387939927707, 1.7464774687882418},
    {563, 5.358171259069536, -1.9284156075881234, -0.11350318943319901, 1.759932821979672},
    {564, 5.357083147738925, -1.9136712193639882, -0.08137281409123955, 1.7722963709484663},
    {565, 5.356263596741824, -1.8988253768452357, -0.048790101196040596, 1.7835719169806186},
    {566, 5.355716313175163, -1.8838869941537346, -0.01579628238345331, 1.7937646854551406},
    {567, 5.355444666714811, -1.8688649422820416, 0.017568636777449752, 1.8028811867416814},
    {568, 5.35545169981258, -1.853768038991696, 0.05126590566551572, 1.810929083797617},
    {569, 5.355740138155694, -1.8386050397659315, 0.08525803118310596, 1.8179170664884186},
    {570, 5.356312401071132, -1.8233846297651537, 0.11950877969351721, 1.8238547335305193},
    {571, 5.357170611905174, -1.8081154167185178, 0.15398317212340137, 1.828752481838012},
    {572, 5.358316608335998, -1.7928059246904315, 0.18864747084668163, 1.8326214035067379},
    {573, 5.359751952575537, -1.7774645886617815, 0.22346915448104088, 1.8354731912139934},
    {574, 5.36147794129183, -1.7620997498525508, 0.25841689876209134, 1.8373200503431908},
    {575, 5.3634956153887385, -1.7467196517358807, 0.2934605447897141, 1.838174619333343},
    {576, 5.365805769489637, -1.7313324366740297, 0.3285710677566496, 1.8380498969465895},
    {577, 5.368408961163036, -1.7159461431236585, 0.36372053962239387, 1.8369591770990488},
    {578, 5.371305519791541, -1.700568703342123, 0.3988820985877378, 1.8349159887399555},
    {579, 5.374495555245233, -1.6852079415709107, 0.43402990177476236, 1.831934044959231},
    {580, 5.377978966079222, -1.6698715725984932, 0.4691390955800159, 1.8280271943365778},
    {581, 5.38175544755706, -1.6545672007128318, 0.5041857679984988, 1.8232093815896377},
    {582, 5.3858244992295665, -1.6393023189464049, 0.5391469123155465, 1.8174946109610484},
    {583, 5.390185432216413, -1.6240843086011445, 0.5740003904371414, 1.8108969141866373},
    {584, 5.39483737622802, -1.6089204390296121, 0.6087248868452366, 1.8034303258749411},
    {585, 5.399779286141216, -1.5938178675832892, 0.6432998794436908, 1.7951088580289842},
    {586, 5.405009948409315, -1.5787836397754447, 0.6777055945602051, 1.7859464835069387},
    {587, 5.4105279870464065, -1.563824689549158, 0.7119229768389987, 1.7759571182874685},
    {588, 5.416331869418673, -1.5489478396957213, 0.7459336485543574, 1.7651546109869272},
    {589, 5.4224199116571725, -1.5341598023321885, 0.7797198816243373, 1.7535527307998733},
    {590, 5.428790283876228, -1.5194671794792232, 0.8132645639557246, 1.7411651604481695},
    {591, 5.435441015129907, -1.5048764636942709, 0.8465511650137993, 1.7280054925860449},
    {592, 5.442369998043812, -1.490394038707411, 0.8795637140035081, 1.7140872229339952},
    {593, 5.449574993340478, -1.476026180137354, 0.9122867639295412, 1.6994237524607216},
    {594, 5.457053633999669, -1.461779056150465, 0.944705374831824, 1.6840283822951447},
    {595, 5.464803429353459, -1.447658728188696, 0.9768050830946655, 1.6679143175861355},
    {596, 5.472821768906056, -1.433671151650174, 1.008571878935546, 1.6510946692348811},
    {597, 5.481105925974672, -1.4198221765531986, 1.0399921853577971, 1.6335824564512433},
    {598, 5.48965306115464, -1.4061175481720856, 1.071052840588853, 1.6153906086116823},
    {599, 5.498460225664109, -1.3925629076668848, 1.1017410777011007, 1.596531970204491},
    {600, 5.507524364534587, -1.3791637926783005, 1.1320445037209894, 1.577019307826727},
    {601, 5.5168423195998475, -1.365925637842821, 1.1619510882454391, 1.5568653119946045},
    {602, 5.526410832423293, -1.3528537753095615, 1.1914491471384832, 1.5360826031846566},
    {603, 5.53622654709558, -1.3399534352085851, 1.2205273275622284, 1.5146837381483877},
    {604, 5.546286012905197, -1.327229746062332, 1.2491745961779124, 1.492681214823293},
    {605, 5.556585686932791, -1.3146877351704718, 1.2773802246787065, 1.4700874803542716},
    {606, 5.567121936490176, -1.3023323288980535, 1.3051337858032463, 1.446914931095507},
    {607, 5.577891041595568, -1.2901683530169406, 1.3324251353421859, 1.4231759252055993},
    {608, 5.588889197239805, -1.2782005328930284, 1.3592444100354217, 1.3988827822289218},
    {609, 5.600112515687066, -1.2664334937186115, 1.385582015291019, 1.37404779220939},
    {610, 5.611557028661082, -1.254871760658824, 1.4114286175906363, 1.3486832214426312},
    {611, 5.623218689457463, -1.2435197589382099, 1.4367751410816803, 1.322801314363185},
    {612, 5.635093375053907, -1.232381813935068, 1.46161275965911, 1.296414300307786},
    {613, 5.647176888150037, -1.2214621512153476, 1.485932891571561, 1.2695343982979332},
    {614, 5.659464959158652, -1.2107648965216251, 1.5097271962628191, 1.2421738195986494},
    {615, 5.671953248194294, -1.2002940757661151, 1.532987567034486, 1.2143447755467949},
    {616, 5.684637346975821, -1.190053614930625, 1.5557061306627322, 1.1860594775400102},
    {617, 5.697512780749096, -1.1800473399918259, 1.5778752427315839, 1.1573301422664732},
    {618, 5.710575010166188, -1.1702789767978596, 1.5994874850599803, 1.128168994713952},
    {619, 5.723819433151455, -1.1607521509304628, 1.620535662161637, 1.098588272828782},
    {620, 5.737241386727674, -1.151470387514315, 1.6410128009834697, 1.0686002278153526},
    {621, 5.750836148854391, -1.1424371110423845, 1.660912148134226, 1.0382171280602677},
    {622, 5.764598940238666, -1.1336556451626243, 1.6802271688891266, 1.0074512607038386},
    {623, 5.778524926144771, -1.1251292124622276, 1.6989515452123891, 0.9763149349514453},
}};

// P0 of mcr13-mine-buy-b: model 0 with no upgrades. The ellipse and anchors are the values
// the production routines return for model 0 (probe of the pinned DAT): wheelbase 0.136427507.
CombatParticipantSpec micro_right_steer_capture_car() {
    CombatParticipantSpec spec;
    spec.id = 0U;
    spec.model_index = 0U;
    spec.engine_upgrade_level = 0;
    spec.tire_upgrade_level = 0;
    spec.armor_upgrade_level = 0;
    spec.initial.max_health = 60;
    spec.initial.current_health = 60;
    spec.initial.fun_self_index = 0;
    CombatCollisionEllipse ellipse{0.0452568382F, 0.50728476F, 0.0166375022F, {}};
    OriginalVehicleContactAnchors anchors{};
    anchors.wheelbase = 0.136427507F;
    anchors.center_offset = 0.0464384779F;
    anchors.local_points[0] = {0.0671313703F, 0.0451386757F, 0.0F};
    anchors.local_points[1] = {0.0671313703F, -0.0453750044F, 0.0F};
    anchors.local_points[2] = {-0.0692961365F, -0.0453750044F, 0.0F};
    anchors.local_points[3] = {-0.0692961365F, 0.0451386757F, 0.0F};
    ellipse.contact_anchors = anchors;
    spec.collision_ellipse = ellipse;
    spec.initial.pos_x = 5.482646469201176;
    spec.initial.pos_y = -2.4392135366797447;
    spec.initial.pos_z = 0.0;
    spec.initial.ground_z = 0.0;
    spec.initial.yaw = std::atan2(1.0, -2.0510342851735343e-10);
    spec.initial.forward_x = -2.0510342851735343e-10;
    spec.initial.forward_y = 1.0;
    spec.initial.car_active = true;
    return spec;
}

// Reverse from rest, P0 of mcr13-rev-both-a (MCR-13-PAIR-REPLAY-STEERING.md, reverse and brake):
// the same model 0 start (micro_right_steer_capture_car), down (-1 throttle) on polls 500..579,
// no steer key. Original planar positions and velocities, full DAT replay. The fixture is flat;
// it reproduces the full-course replay within 1e-6, which implies no barrier contact in this window
// (inferred from the agreement, not from a barrier probe).
constexpr std::array<OriginalSteerRow, 5> kOriginalReverseTrace{{
    {520, 5.4826454737637418, -2.4908215189414529, -3.5817437977482836e-06, -0.68356340617171241},
    {540, 5.48264491107195, -2.6680958519253544, -3.132113684673008e-06, -1.3721065203464242},
    {580, 5.4826441193751467, -3.2483476837304779, -1.6609626360332495e-06, -1.9348996654494746},
    {600, 5.4826438859253095, -3.5262727540375098, -1.2249248705842381e-06, -1.4582890177400227},
    {640, 5.4826435470188137, -3.9297453573183887, -8.7085948745351954e-07, -1.0367695660734304},
}};

// Brake while moving forward, P0 of mcr13-rev-both-b: up (+1) on polls 500..559, then down (-1)
// on polls 560..619 (half-open spans, one key per tick). Same fixture and barrier note as above.
constexpr std::array<OriginalSteerRow, 5> kOriginalBrakeTrace{{
    {520, 5.482646526236258, -2.3876064810585476, 3.5817437977482836e-06, 0.68356340617171241},
    {540, 5.4826470889280499, -2.2103321480746461, 3.132113684673008e-06, 1.3721065203464242},
    {580, 5.4826478950595741, -1.7173971183512451, 1.9130055275255585e-06, 0.85855541192391072},
    {600, 5.4826481987950944, -1.6515725737530282, 1.6540155761219418e-06, -0.014898732375565063},
    {620, 5.4826484359671568, -1.7244551463102125, 1.3650532638701492e-06, -0.81228350993017751},
}};

// Purchased engine and tire levels from rest (MCR-13 round 19). Motor 3 with tire 4: the run
// was requested as tire 5, but the tick-504 snapshot carries the tire-4 acceleration (+0x868 414a69e4).
// Ticks 504..620 are full throttle only (key 0x01); the motor-5 run is trimmed before the barrier
// contact at tick 616 (mcr13-t-m0-m5-straight, key 0x01 from 500).
constexpr std::array<OriginalSteerRow, 30> kOriginalEngine3Tire4Trace{{
    {504, 5.4826464692010619, -2.4386574211159395, -1.3687345054601915e-11, 0.066733867656648432},
    {508, 5.4826464691994845, -2.4309707711825363, -6.7450215983124229e-11, 0.32885952453699419},
    {512, 5.482646469196121, -2.4145725417713599, -1.2089558045067584e-10, 0.58943715043967237},
    {516, 5.4826464691909944, -2.3895805778120889, -1.7332096840455728e-10, 0.84504179017121051},
    {520, 5.4826464691841599, -2.3562641163852143, -2.236713688898762e-10, 1.0905296440276313},
    {524, 5.4826464691757142, -2.3150862263134382, -2.7069686576026279e-10, 1.3198066347162967},
    {528, 5.4826464691657932, -2.2667123444665735, -3.1318739155389521e-10, 1.5269729707487405},
    {532, 5.4826464691545675, -2.2119779851931316, -3.5022336819434137e-10, 1.7075451674602768},
    {536, 5.4826464691422299, -2.1518220376165798, -3.8135332457048864e-10, 1.8593220373116426},
    {540, 5.4826464691289774, -2.0872045291086567, -4.0663619485841197e-10, 1.9825909191177025},
    {544, 5.4826464691149948, -2.0190313811249956, -4.2655183223670162e-10, 2.0796913797109515},
    {548, 5.4826464691004464, -1.9481020377993352, -4.4183869601314847e-10, 2.1542238430976051},
    {552, 5.4826464690854708, -1.875084541719666, -4.5332870439496339e-10, 2.2102444004567561},
    {556, 5.4826464690701764, -1.8005135471579115, -4.6182388292728665e-10, 2.251663398636031},
    {560, 5.4826464690546493, -1.7248029291610563, -4.6802644339239192e-10, 2.28190453360848},
    {564, 5.4826464690389516, -1.6482651008079405, -4.725128154362053e-10, 2.3037782393590098},
    {568, 5.4826464690231305, -1.5711315173433129, -4.7573553911204078e-10, 2.3194909151496192},
    {572, 5.4826464690072232, -1.4935713215385595, -4.7803895461922646e-10, 2.3307214222349306},
    {576, 5.482646468991252, -1.4157068970332922, -4.7967935884636272e-10, 2.3387193588808195},
    {580, 5.4826464689752363, -1.3376261635385913, -4.8084456833705445e-10, 2.3444004413430419},
    {584, 5.4826464689591896, -1.259391959448366, -4.8167070937034299e-10, 2.3484283653970688},
    {588, 5.4826464689431207, -1.181049033241899, -4.8225567896972084e-10, 2.3512804366842563},
    {592, 5.4826464689270358, -1.1026291686085092, -4.8266949483737937e-10, 2.3532980327364035},
    {596, 5.4826464689109411, -1.0241548991547467, -4.829620406234622e-10, 2.3547243657245818},
    {600, 5.4826464688948384, -0.9456421796556701, -4.8316875816888646e-10, 2.3557322354950609},
    {604, 5.4826464688787295, -0.86710229636620462, -4.8331477977641293e-10, 2.3564441768242825},
    {608, 5.4826464688626171, -0.78854322786660558, -4.8341790272984132e-10, 2.3569469619516394},
    {612, 5.482646468846502, -0.70997061184557064, -4.8349071788895893e-10, 2.3573019787333869},
    {616, 5.4826464688303842, -0.63138843061315009, -4.8354212670254317e-10, 2.3575526269744036},
    {620, 5.4826464688142655, -0.55279949651770577, -4.8357841925978718e-10, 2.3577295745637552},
}};
constexpr std::array<OriginalSteerRow, 28> kOriginalEngine5Tire0Trace{{
    {504, 5.4826464692010193, -2.4384522701402975, -1.8736605270735313e-11, 0.09135198473364399},
    {508, 5.4826464691988548, -2.4278962797629555, -9.2649836488423818e-11, 0.45172251462673563},
    {512, 5.4826464691942398, -2.4053950812493765, -1.6574194080899447e-10, 0.80808956733247084},
    {516, 5.4826464691872365, -2.3712507542981722, -2.3623332916776176e-10, 1.1517765981555717},
    {520, 5.4826464691779835, -2.3261348720068384, -3.0161712325824327e-10, 1.4705610990443481},
    {524, 5.4826464691667045, -2.2711432452447582, -3.5931964321978534e-10, 1.751894865030907},
    {528, 5.482646469153698, -2.2077255882631381, -4.0749294625784196e-10, 1.9867680867331989},
    {532, 5.4826464691392962, -2.1375081811997556, -4.4554248079885441e-10, 2.1722819750970555},
    {536, 5.4826464691238268, -2.0620834374642607, -4.7412494031134974e-10, 2.3116382975101493},
    {540, 5.4826464691075749, -1.9828467891229398, -4.9471729295488772e-10, 2.4120381435409808},
    {544, 5.4826464690907724, -1.9009186344155224, -5.0907928267149493e-10, 2.4820613012250177},
    {548, 5.4826464690735888, -1.8171410305865625, -5.188594336533611e-10, 2.5297452968196525},
    {552, 5.4826464690561494, -1.7321172061915444, -5.2540788906497619e-10, 2.5616728733548295},
    {556, 5.4826464690385412, -1.6462649850611284, -5.297419164270577e-10, 2.5828038090657106},
    {560, 5.4826464690208212, -1.5598671717805501, -5.3258801910525992e-10, 2.5966802356997065},
    {564, 5.4826464690030274, -1.4731122370904084, -5.3444734379703817e-10, 2.6057455385335935},
    {568, 5.4826464689851857, -1.3861244979325356, -5.3565787549649307e-10, 2.6116475934539114},
    {572, 5.4826464689673129, -1.2989854012263593, -5.3644424442888788e-10, 2.6154816050941809},
    {576, 5.4826464689494196, -1.2117480714178166, -5.3695433102043559e-10, 2.6179685776193837},
    {580, 5.482646468931514, -1.1244470594588798, -5.3728489099013157e-10, 2.6195802521393339},
    {584, 5.4826464689135994, -1.0371047943769676, -5.3749897773147057e-10, 2.6206240510796373},
    {588, 5.4826464688956804, -0.9497358184314898, -5.3763757552408858e-10, 2.6212997969392746},
    {592, 5.482646468877757, -0.86234955291401894, -5.3772727931831781e-10, 2.6217371557629545},
    {596, 5.4826464688598309, -0.7749520983451067, -5.3778532805455427e-10, 2.6220201775371685},
    {600, 5.4826464688419039, -0.68754740365569633, -5.3782288824371116e-10, 2.6222033055786085},
    {604, 5.4826464688239769, -0.60013802448241005, -5.3784718970479708e-10, 2.622321789512601},
    {608, 5.4826464688060499, -0.51272561453173582, -5.3786291205039553e-10, 2.622398445206326},
    {612, 5.4826464687881193, -0.42531124379136231, -5.3787308365733875e-10, 2.6224480377802619},
}};

// P0 of the capture: model 4 with no upgrades. The ellipse and contact anchors are the
// values the production routines return for that model (apply_original_model_collision_ellipse,
// original_model_contact_anchors): wheelbase 0.19541502, which the original's yaw update implies.
CombatParticipantSpec steer_capture_car() {
    CombatParticipantSpec spec;
    spec.id = 0U;
    spec.model_index = 4U;
    spec.engine_upgrade_level = 0;
    spec.tire_upgrade_level = 0;
    spec.armor_upgrade_level = 0;
    spec.initial.max_health = 100;
    spec.initial.current_health = 100;
    spec.initial.fun_self_index = 0;
    CombatCollisionEllipse ellipse{0.057073243F, 0.418907195F, 0.0211750008F, {}};
    OriginalVehicleContactAnchors anchors{};
    anchors.wheelbase = 0.19541502F;
    anchors.center_offset = 0.0608544946F;
    anchors.local_points[0] = {0.101739272F, 0.0564824231F, 0.0F};
    anchors.local_points[1] = {0.101739272F, -0.0576640628F, 0.0F};
    anchors.local_points[2] = {-0.0936757475F, -0.0576640628F, 0.0F};
    anchors.local_points[3] = {-0.0936757475F, 0.0564824231F, 0.0F};
    ellipse.contact_anchors = anchors;
    spec.collision_ellipse = ellipse;
    spec.initial.pos_x = 4.852646;
    spec.initial.pos_y = -1.2;
    spec.initial.pos_z = 0.0;
    spec.initial.ground_z = 0.0;
    spec.initial.yaw = 1.570796;
    spec.initial.forward_x = 0.0;
    spec.initial.forward_y = 1.0;
    spec.initial.car_active = true;
    return spec;
}

} // namespace

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) {
            std::cerr << "FAILED: " << label << "\n";
            ++failures;
        }
    };
    const auto course = ground_course(40.0F);

    {
        // n3-busy requests at 500..505. A short tap between polls disappears.
        CombatScenarioConfig config;
        auto driver = car(0, 0., 0., 0., 100);
        driver.front_weapon_ids = {5, -1, -1};
        driver.equipment.front[0] = slot(1U);
        driver.script = script(13U);
        for (auto& frame : driver.script) frame.raw_front_input = true;
        fire(driver.script, 1, 2, 1);
        fire(driver.script, 2, 8);
        driver.script[6].extra_held = true;  // Empty extra slot still samples Space.
        config.participants.push_back(driver);
        CombatScenario sc(course, config);
        for (unsigned tick = 0; tick <= 12; ++tick) {
            (void)sc.step();
            check(sc.sampled_buttons(0) == (tick >= 6 && tick < 12 ? 9U : 0U),
                  "poll all bound actions before testing slot availability");
            check(sc.equipment(0).front[0].remaining == (tick < 6 ? 1U : 0U),
                  "the first sampled front edge consumes exactly one round");
        }
    }
    {
        CombatScenarioConfig config;
        for (std::uint8_t i = 0; i < 8; ++i) {
            auto driver = car(i, 0., double(i) - 3.5, 0., 100);
            driver.front_weapon_ids = {5, -1, -1};
            driver.equipment.front[0] = slot(1U);
            driver.script = script(2U);
            fire(driver.script, 0, 1);
            config.participants.push_back(driver);
        }
        CombatScenario sc(course, config);
        sc.record_projectile_motion(true);
        const auto& record = sc.step();
        check(record.participants.size() == 8 && sc.global_shots().size() == 48,
              "all eight drivers contribute to a single active pool");
        const auto calls = sc.projectile_motion();
        bool ordered = calls.size() == 48;
        for (std::size_t i = 0; i < calls.size(); ++i)
            ordered &= calls[i].shot.owner == i / 6 && calls[i].shot.weapon_id == 5;
        check(ordered, "first motion phase traverses all eight groups in slot order");
        for (std::uint8_t i = 0; i < 8; ++i)
            check(sc.shots(i).size() == 6 && sc.equipment(i).front[0].remaining == 0,
                  "each owner has one independently consumed round");
    }
    {
        // Same-tick protected projectile and mine: FUN_004201b0 calls the
        // projectile manager before the object pass. First find the impact
        // tick with the same stationary target and scripted missile.
        auto shooter = car(0, 0.0, 0.0, 0.0, 100);
        shooter.front_weapon_ids = {3, -1, -1};
        shooter.equipment.front[0] = slot(1U);
        shooter.script = script(300U);
        fire(shooter.script, 0U, 1U);
        auto victim = car(1, 2.0, 0.0, 0.0, 100);
        victim.equipment.special_remaining = 1U;
        CombatScenarioConfig baseline_config;
        baseline_config.participants = {shooter, victim};
        CombatScenario baseline(course, baseline_config);
        baseline.run_until([](const CombatScenario& s) { return !s.hits_received(1U).empty(); }, 300U);
        check(!baseline.hits_received(1U).empty(), "mixed impact fixture reaches the protected target");
        if (!baseline.hits_received(1U).empty()) {
            const auto impact_tick = baseline.hits_received(1U).front().tick;
            auto parked_victim = victim;
            parked_victim.initial.pos_y = 5.0;
            auto miner = car(2, 2.0, 0.0, 0.0, 100);
            miner.rear_weapon_id = 0;
            miner.equipment.rear_remaining = 1U;
            miner.script = script(300U);
            miner.script[0].rear_held = true;
            CombatScenarioConfig config;
            config.participants = {shooter, parked_victim, miner};
            CombatScenario mixed(course, config);
            mixed.step();
            mixed.probe_set_car_position(2U, 8.0, 5.0, 0.0);
            while (mixed.tick() < impact_tick) mixed.step();
            mixed.probe_set_car_position(1U, 2.0, 0.0, 0.0);
            mixed.step();
            check(mixed.hits_received(1U).size() == 1U && mixed.hits_received(1U)[0].blocked &&
                      mixed.car(1U).current_health == 70 &&
                      mixed.equipment(1U).special_remaining == 0U && mixed.all_rear_objects().empty(),
                  "same-tick projectile consumes protection before the mine deals 30 damage");
        }
    }

    {
        // Shooter + stationary target: standard machinegun (ID 0, held fire, 6 damage,
        // 24-tick cadence). Target sits 2.0 m ahead and is never scripted.
        auto shooter = car(0, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {0, -1, -1};
        shooter.equipment.front[0] = slot(20U);
        shooter.script = script(240U);
        fire(shooter.script, 0U, 240U);
        auto target = car(1, 2.0, 0.0, 0.0, 80);
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, target};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 300U);

        const auto& received = sc.hits_received(1U);
        check(received.size() >= 2U, "stationary target: machinegun hits the target");
        bool damage_steps = true;
        for (std::size_t i = 0; i < received.size(); ++i) {
            damage_steps = damage_steps && !received[i].blocked && received[i].weapon_id == 0 &&
                           received[i].attacker == 0U &&
                           received[i].victim_health_after == 80 - 6 * static_cast<int>(i + 1U);
        }
        check(damage_steps, "stationary target: each unblocked MG hit removes exactly 6 health");
        check(std::abs(sc.car(1U).pos_x - 2.0) < 1e-9 && std::abs(sc.car(1U).pos_y) < 1e-9,
              "stationary target: unscripted target stays in place");
        check(sc.attribution().source(1U) == std::optional<std::size_t>{0U},
              "stationary target: damage source is recorded as the shooter");
        check(sc.equipment(0U).front[0].remaining == 20U - fire_events(sc, 0U, 1U),
              "stationary target: shooter ammunition decreases once per trigger fire");
    }
    {
        // Shooter + moving target: the target drives forward at full throttle
        // away from the shooter; the shooter keeps firing along the lane.
        auto shooter = car(0, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {0, -1, -1};
        shooter.equipment.front[0] = slot(20U);
        shooter.script = script(240U);
        fire(shooter.script, 0U, 240U);
        auto target = car(1, 2.0, 0.0, 0.0, 80);
        target.script = script(240U);
        drive(target.script, 0U, 240U, 1.0F);
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, target};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 240U);

        const auto& received = sc.hits_received(1U);
        check(received.size() >= 2U, "moving target: machinegun hits the moving target");
        bool advancing = true;
        for (std::size_t i = 1; i < received.size(); ++i)
            advancing = advancing && received[i].victim_position[0] > received[i - 1].victim_position[0];
        check(advancing, "moving target: hit positions advance with the target's trajectory");
        check(sc.car(1U).pos_x > 2.5, "moving target: target physics moved it forward");
    }
    {
        // Shooter + two aligned targets with the Disruptor (ID 8). Shots persist
        // through vehicle hits, so one projectile can hit both targets in order.
        auto shooter = car(0, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {8, -1, -1};
        shooter.equipment.front[0] = slot(3U);
        shooter.script = script(120U);
        fire(shooter.script, 0U, 1U);
        fire(shooter.script, 40U, 41U);
        fire(shooter.script, 80U, 81U);
        auto near = car(1, 2.0, 0.0, 0.0, 80);
        auto far = car(2, 3.5, 0.0, 0.0, 80);
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, near, far};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 120U);

        check(count_hits(sc, 0U, 1U, 8) >= 1U && count_hits(sc, 0U, 2U, 8) >= 1U,
              "aligned targets: Disruptor hits both targets");
        bool persisted = false;
        for (const auto& record : sc.telemetry())
            for (const auto& p : record.projectiles)
                if (p.weapon_id == 8 && (p.hit_mask & 0x06U) == 0x06U) persisted = true;
        check(persisted, "aligned targets: one Disruptor projectile carries both target hit bits");
        bool no_vehicle_hit_expiry = true;
        for (const auto& record : sc.telemetry())
            for (const auto& s : record.shooters)
                no_vehicle_hit_expiry = no_vehicle_hit_expiry && s.expired_vehicle_hit == 0U;
        check(no_vehicle_hit_expiry, "aligned targets: Disruptor vehicle hits never expire the shot");
        check(sc.car(1U).current_health == 80 - 20 * static_cast<int>(count_hits(sc, 0U, 1U, 8)) &&
              sc.car(2U).current_health == 80 - 20 * static_cast<int>(count_hits(sc, 0U, 2U, 8)),
              "aligned targets: each unblocked Disruptor hit removes 20 health");
    }
    {
        // Protected target: one protection charge absorbs the first Missile (40).
        auto shooter = car(0, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {3, -1, -1};
        shooter.equipment.front[0] = slot(2U);
        shooter.script = script(120U);
        fire(shooter.script, 0U, 1U);
        fire(shooter.script, 60U, 61U);
        auto target = car(1, 3.0, 0.0, 0.0, 80);
        target.equipment.special_remaining = 1U;
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, target};
        CombatScenario sc(course, cfg);
        // The first missile lands at tick 78 and the second at tick 138.
        sc.run_until({}, 200U);

        const auto& received = sc.hits_received(1U);
        check(received.size() == 2U, "protected target: two missiles reach the target");
        check(received.size() == 2U && received[0].blocked && received[0].victim_protection_after == 0U &&
              received[0].victim_health_after == 80,
              "protected target: first missile is blocked, consumes protection, keeps health");
        check(received.size() == 2U && !received[1].blocked && received[1].victim_health_after == 40,
              "protected target: second missile applies its 40 damage");
    }
    {
        // Damaged target kill and respawn: 30 health, one missile (40) destroys it.
        auto shooter = car(0, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {3, -1, -1};
        shooter.equipment.front[0] = slot(1U);
        shooter.script = script(1U);
        fire(shooter.script, 0U, 1U);
        auto target = car(1, 3.0, 0.0, 0.0, 30);
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, target};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 200U);

        std::uint64_t destroyed_tick = 0;
        std::uint64_t respawn_tick = 0;
        bool destroyed_credited = false;
        std::optional<std::uint8_t> destroyed_source;
        bool seen_destroyed = false;
        for (const auto& record : sc.telemetry())
            for (const auto& e : record.events) {
                if (e.kind == CombatEventKind::destroyed && e.participant == 1U && !seen_destroyed) {
                    seen_destroyed = true;
                    destroyed_tick = record.tick;
                    destroyed_credited = e.credited;
                    destroyed_source = e.source;
                }
                if (e.kind == CombatEventKind::respawned && e.participant == 1U && respawn_tick == 0U)
                    respawn_tick = record.tick;
            }
        check(seen_destroyed && destroyed_credited && destroyed_source == std::optional<std::uint8_t>{0U},
              "kill: destruction is attributed to the shooter and credited");
        check(sc.session().combat_result(0U, 1U) == 1 && sc.session().score(0U) == 1,
              "kill: session records one elimination for the shooter");
        check(respawn_tick == destroyed_tick + 120U,
              "respawn: participant re-enters 120 updates after destruction");
        check(!sc.low_health_latched(1U), "respawn clears the cosmetic low-health latch");
        check(sc.car(1U).car_active && sc.car(1U).current_health == sc.car(1U).max_health,
              "respawn: participant is active at full health");
        check(!sc.attribution().source(1U).has_value() && sc.car(1U).fun_last_damage_source == -1,
              "respawn clears both the coordinator credit and the vehicle cause");
        check(sc.car(1U).fun_recent_damage_ticks == 40 - (199 - static_cast<int>(destroyed_tick)) &&
                  fun_barrier_damage_source(sc.car(1U)) == 1,
              "the recent-hit clock advances exactly once per update across respawn");
        check(!sc.hits_received(1U).empty() && sc.hits_received(1U)[0].crossed_death_threshold,
              "kill: lethal hit is flagged as crossing the death threshold");
    }
    {
        // Control: the same kill with respawns disabled stays destroyed.
        auto shooter = car(0, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {3, -1, -1};
        shooter.equipment.front[0] = slot(1U);
        shooter.script = script(1U);
        fire(shooter.script, 0U, 1U);
        auto target = car(1, 3.0, 0.0, 0.0, 30);
        target.respawns = false;
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, target};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 200U);
        check(!sc.car(1U).car_active && sc.session().combat_result(0U, 1U) == 1,
              "respawn disabled: destroyed participant stays inactive");
        check(sc.car(1U).fun_recent_damage_ticks < 0 && sc.car(1U).fun_last_damage_source == 0 &&
                  fun_barrier_damage_source(sc.car(1U)) == 1,
              "disabling respawn still ages a parked victim's damage clock");
    }
    {
        // Two shooters crossing: A drives +x from x=-4 and B drives +y from y=-4,
        // both firing forward with the machinegun. The lanes cross near the
        // origin. The offsets (A at y=+0.16, B at x=+0.16) were chosen by sweeping
        // lateral offsets (-0.20..+0.20 m, 0.01 m steps) against the model ellipse
        // from combat_collision_ellipse(): hits in both directions for 0.13..0.20 m
        // on both lanes. The earlier band (about +/-0.05 m, offsets 0.10) belonged to
        // the fallback circle, which is wider laterally (0.135 * 1.3 against
        // radius * 1.3 for the model).
        auto a = car(0, -4.0, 0.16, 0.0, 80);
        a.front_weapon_ids = {0, -1, -1};
        a.equipment.front[0] = slot(40U);
        a.script = script(300U);
        drive(a.script, 0U, 300U, 1.0F);
        fire(a.script, 0U, 300U);
        auto b = car(1, 0.16, -4.0, std::acos(-1.0) * 0.5, 80);
        b.front_weapon_ids = {0, -1, -1};
        b.equipment.front[0] = slot(40U);
        b.script = script(300U);
        drive(b.script, 0U, 300U, 1.0F);
        fire(b.script, 0U, 300U);
        CombatScenarioConfig cfg;
        cfg.participants = {a, b};
        CombatScenario first(course, cfg);
        first.run_until({}, 300U);
        CombatScenario second(course, cfg);
        second.run_until({}, 300U);

        check(count_hits(first, 0U, 1U, 0) >= 1U,
              "crossing: shooter A's shots strike crossing vehicle B");
        check(count_hits(first, 1U, 0U, 0) >= 1U,
              "crossing: shooter B's shots strike crossing vehicle A");
        check(telemetry_text(first) == telemetry_text(second),
              "crossing: identical scenarios produce byte-identical telemetry");
        bool owner_zero = false, owner_one = false;
        for (const auto& record : first.telemetry())
            for (const auto& p : record.projectiles) {
                owner_zero = owner_zero || p.owner == 0U;
                owner_one = owner_one || p.owner == 1U;
            }
        check(owner_zero && owner_one, "crossing: projectiles keep their own shooter as owner");
    }
    {
        // Rear equipment: a pressed rear use (sampled on the six-tick grid) consumes one
        // charge, places one object, and is reported as a rear_charge event.
        auto mine_layer = car(0, 0.0, 0.0, 0.0, 80);
        mine_layer.rear_weapon_id = 0;
        mine_layer.equipment.rear_remaining = 2U;
        mine_layer.script = script(30U);
        mine_layer.script[12].rear_held = true;
        CombatScenarioConfig cfg;
        cfg.participants = {mine_layer};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 30U);
        std::size_t charges = 0;
        for (const auto& record : sc.telemetry())
            for (const auto& e : record.events)
                if (e.kind == CombatEventKind::rear_charge && e.count == 1U) ++charges;
        check(charges == 1U && sc.equipment(0U).rear_remaining == 1U && sc.rear_objects(0U).size() == 1U,
              "rear: one pressed use consumes one charge and places one object");
    }
    {
        // Telemetry shape: one line per tick, schema tag, structurally complete.
        auto shooter = car(0, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {0, -1, -1};
        shooter.equipment.front[0] = slot(5U);
        shooter.script = script(60U);
        fire(shooter.script, 0U, 60U);
        auto target = car(1, 2.0, 0.0, 0.0, 80);
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, target};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 60U);
        std::istringstream lines(telemetry_text(sc));
        std::string line;
        std::size_t count = 0;
        bool schema_ok = true;
        while (std::getline(lines, line)) {
            schema_ok = schema_ok && line.rfind("{\"schema\":\"mcr.combat_scenario.v1\"", 0U) == 0U;
            ++count;
        }
        check(count == 60U && schema_ok, "telemetry: one schema-tagged JSON line per tick");
    }
    {
        // Validation: ids must be 0..n-1, weapon IDs must be known, and shooters need a muzzle extent.
        auto a = car(0, 0.0, 0.0, 0.0, 80);
        auto b = car(2, 1.0, 0.0, 0.0, 80);
        CombatScenarioConfig gap;
        gap.participants = {a, b};
        bool threw = false;
        try { CombatScenario bad(course, gap); } catch (const std::invalid_argument&) { threw = true; }
        check(threw, "validation: non-contiguous participant ids are rejected");

        auto weapon = car(0, 0.0, 0.0, 0.0, 80);
        weapon.front_weapon_ids = {9, -1, -1};
        CombatScenarioConfig unknown;
        unknown.participants = {weapon};
        threw = false;
        try { CombatScenario bad(course, unknown); } catch (const std::invalid_argument&) { threw = true; }
        check(threw, "validation: front weapon IDs outside the supported table are rejected");

        auto no_muzzle = car(0, 0.0, 0.0, 0.0, 80);
        no_muzzle.front_weapon_ids = {0, -1, -1};
        no_muzzle.muzzle_half_extent = 0.0F;
        CombatScenarioConfig muzzle;
        muzzle.participants = {no_muzzle};
        threw = false;
        try { CombatScenario bad(course, muzzle); } catch (const std::invalid_argument&) { threw = true; }
        check(threw, "validation: shooters must set a muzzle half extent");
    }

    {
        // Standard mine against a moving non-owner. The owner stays on the mine (it
        // is never hit by its own object without separation); the victim drives over it.
        auto owner = car(0, 0.0, 0.0, 0.0, 80);
        owner.rear_weapon_id = 0;
        owner.equipment.rear_remaining = 1U;
        owner.script = script(600U);
        owner.script[12].rear_held = true;
        auto victim = car(1, -2.0, 0.0, 0.0, 80);
        victim.script = script(600U);
        drive(victim.script, 0U, 600U, 1.0F);
        CombatScenarioConfig cfg;
        cfg.participants = {owner, victim};
        CombatScenario sc(course, cfg);
        sc.run_until([](const CombatScenario& s) { return s.car(1U).current_health < 80; }, 600U);

        const CombatTickRecord* hit_record = nullptr;
        for (const auto& record : sc.telemetry()) {
            for (const auto& e : record.events) {
                if (e.kind == CombatEventKind::rear_contact_other && !hit_record) hit_record = &record;
            }
        }
        bool other_event = false;
        bool self_event = false;
        if (hit_record) {
            for (const auto& e : hit_record->events) {
                other_event = other_event || (e.kind == CombatEventKind::rear_contact_other &&
                                              e.participant == 1U && e.source && *e.source == 0U &&
                                              e.count == 1U && e.blocked == 0U);
            }
        }
        for (const auto& record : sc.telemetry())
            for (const auto& e : record.events) self_event = self_event || e.kind == CombatEventKind::rear_contact;
        const bool moving = hit_record && std::hypot(hit_record->participants[1].velocity[0],
                                                     hit_record->participants[1].velocity[1]) > 0.05;
        check(sc.car(1U).current_health == 50, "rear vs moving non-owner: standard mine deals 30 to the victim");
        check(moving, "rear vs moving non-owner: the victim is moving at the contact tick");
        check(other_event, "rear vs moving non-owner: rear_contact_other names victim 1 and deployer 0");
        check(!self_event && sc.car(0U).current_health == 80,
              "rear vs moving non-owner: the deployer is neither hit nor credited for its own object");
        check(sc.all_rear_objects().empty(), "rear vs moving non-owner: the mine is consumed by the hit");
        check(sc.attribution().source(1U) == std::optional<std::size_t>{0U},
              "rear vs moving non-owner: damage source is the deployer");
    }
    {
        // Oil and glue on another car: the deployer drives off (separation), the victim
        // drives through the object from the side.
        for (const std::int32_t rear : {1, 2}) {
            auto owner = car(0, 0.0, 0.0, 3.14159265358979, 80);
            owner.rear_weapon_id = rear;
            owner.equipment.rear_remaining = 1U;
            owner.script = script(400U);
            owner.script[12].rear_held = true;
            drive(owner.script, 13U, 400U, 1.0F);
            auto victim = car(1, 0.0, 3.0, -1.5707963267948966, 80);
            victim.script = script(400U);
            drive(victim.script, 0U, 400U, 1.0F);
            CombatScenarioConfig cfg;
            cfg.participants = {owner, victim};
            CombatScenario sc(course, cfg);
            const bool oil = rear == 1;
            sc.run_until([oil](const CombatScenario& s) {
                return oil ? s.car(1U).recovery_timer > 0 : s.car(1U).glue_active;
            }, 400U);
            const bool effect = oil ? sc.car(1U).recovery_timer == 180 : sc.car(1U).glue_active;
            check(effect, oil ? "oil on another car: victim recovery timer is 180"
                              : "glue on another car: victim glue flag is set");
            check(sc.car(1U).current_health == 80 && sc.all_rear_objects().size() == 1U,
                  oil ? "oil on another car: no damage and the oil persists"
                      : "glue on another car: no damage and the glue persists");
            check(sc.car(0U).recovery_timer == 0 && !sc.car(0U).glue_active,
                  oil ? "oil on another car: the deployer, once separated, is not in contact"
                      : "glue on another car: the deployer, once separated, is not in contact");
        }
    }
    {
        // EMP mine against a moving non-owner: 10 damage, then the EMP effect (if the
        // victim's heading selects one) on the victim only.
        auto owner = car(0, 0.0, 0.0, 0.0, 80);
        owner.rear_weapon_id = 3;
        owner.equipment.rear_remaining = 1U;
        owner.script = script(600U);
        owner.script[12].rear_held = true;
        auto victim = car(1, -2.0, 0.0, 0.0, 80);
        victim.script = script(600U);
        drive(victim.script, 0U, 600U, 1.0F);
        CombatScenarioConfig cfg;
        cfg.participants = {owner, victim};
        CombatScenario sc(course, cfg);
        sc.run_until([](const CombatScenario& s) { return s.car(1U).current_health < 80; }, 600U);
        const auto expected_emp = fun_emp_effect_index(sc.car(1U).forward_x, sc.car(1U).vel_y).has_value();
        check(sc.car(1U).current_health == 70, "EMP mine vs moving non-owner: 10 damage to the victim");
        check((sc.car(1U).emp.mask != 0U) == expected_emp && sc.car(0U).emp.mask == 0U,
              "EMP mine vs moving non-owner: EMP state lands on the victim only");
        check(sc.all_rear_objects().empty(), "EMP mine vs moving non-owner: the object is consumed");
    }
    {
        // A protected non-owner standing on a mine: the first 30-damage request is
        // blocked, the charge is consumed, and the object is still consumed.
        auto owner = car(0, 0.0, 0.0, 3.14159265358979, 80);
        owner.rear_weapon_id = 0;
        owner.equipment.rear_remaining = 1U;
        owner.script = script(200U);
        owner.script[12].rear_held = true;
        drive(owner.script, 13U, 200U, 1.0F);
        auto victim = car(1, 0.0, 0.0, 0.0, 80);
        victim.equipment.special_remaining = 1U;
        victim.script = script(200U);
        CombatScenarioConfig cfg;
        cfg.participants = {owner, victim};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 200U);
        std::uint32_t blocked_events = 0U;
        for (const auto& record : sc.telemetry())
            for (const auto& e : record.events)
                if (e.kind == CombatEventKind::rear_contact_other && e.blocked == 1U) ++blocked_events;
        check(sc.car(1U).current_health == 80 && sc.equipment(1U).special_remaining == 0U,
              "protected non-owner: the mine is blocked, health is kept, the charge is spent");
        check(blocked_events == 1U && sc.all_rear_objects().empty(),
              "protected non-owner: one blocked rear_contact_other, then the object is gone");
    }
    {
        // Cluster fragments against a protected non-owner. The deployer drives away;
        // the cluster expires naturally (eight fragments credited to the deployer).
        auto owner = car(0, 0.0, 0.0, 3.14159265358979, 80);
        owner.rear_weapon_id = 4;
        owner.equipment.rear_remaining = 1U;
        owner.script = script(400U);
        owner.script[12].rear_held = true;
        drive(owner.script, 13U, 400U, 1.0F);
        // Fragments travel about 0.0015 units per tick over their 360-tick lifetime, so
        // the victim sits 0.35 units out on the +x fragment axis.
        auto victim = car(1, 0.35, 0.0, 0.0, 80);
        victim.equipment.special_remaining = 1U;
        victim.script = script(400U);
        CombatScenarioConfig cfg;
        cfg.participants = {owner, victim};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 400U);
        std::size_t expired = 0U;
        for (const auto& record : sc.telemetry())
            for (const auto& e : record.events)
                if (e.kind == CombatEventKind::cluster_expired && e.participant == 0U) expired += e.count;
        std::size_t fragment_hits = 0U;
        std::size_t blocked_fragment_hits = 0U;
        for (const auto& h : sc.hits_received(1U)) {
            if (h.weapon_id != 9 || h.attacker != 0U) continue;
            ++fragment_hits;
            if (h.blocked) ++blocked_fragment_hits;
        }
        check(expired == 1U, "cluster vs protected non-owner: natural expiry credits the deployer");
        check(fragment_hits == 1U && blocked_fragment_hits == 1U && sc.car(1U).current_health == 80 &&
                  sc.equipment(1U).special_remaining == 0U,
              "cluster vs protected non-owner: the first fragment is blocked and spends the protection");
    }

    {
        // Ellipse versus circle. The model ellipse is narrower than the fallback
        // circle (lateral half width radius * 1.3 against 0.135 * 1.3). A target
        // offset between the two is missed with the model ellipse and hit with the
        // fallback circle. The on-axis control target is hit by both.
        std::array<std::byte, 64U> encoded{};
        const auto model = combat_test::make_combat_test_model(encoded);
        const auto ellipse = combat_collision_ellipse(model);
        check(ellipse.has_value(), "ellipse: the test model yields a collision ellipse");
        if (ellipse) {
            const double ellipse_lateral = 1.3 * static_cast<double>(ellipse->bounding_radius);
            const double circle_lateral = 1.3 * 0.135;
            check(ellipse_lateral < circle_lateral, "ellipse: the test model is narrower than the fallback circle");
            const double between = 0.5 * (ellipse_lateral + circle_lateral);
            const CombatCollisionEllipse circle{0.135F, 1.5F, ellipse->wheel_radius};
            const auto target_hits = [&](double y_offset, const CombatCollisionEllipse& shape) {
                auto shooter = car(0, 0.0, 0.0, 0.0, 80);
                shooter.front_weapon_ids = {0, -1, -1};
                shooter.equipment.front[0] = slot(20U);
                shooter.script = script(240U);
                fire(shooter.script, 0U, 240U);
                shooter.collision_ellipse = shape;
                auto target = car(1, 2.0, y_offset, 0.0, 80);
                target.collision_ellipse = shape;
                CombatScenarioConfig cfg;
                cfg.participants = {shooter, target};
                CombatScenario sc(course, cfg);
                sc.run_until({}, 300U);
                check(sc.params(1U).bounding_radius == shape.bounding_radius &&
                          sc.params(1U).aspect_scale == shape.aspect_scale &&
                          sc.params(1U).wheel_radius == shape.wheel_radius,
                      "ellipse: participant parameters carry the supplied ellipse");
                return sc.hits_received(1U).size();
            };
            check(target_hits(0.0, *ellipse) > 0U, "ellipse: on-axis target is hit with the model ellipse");
            check(target_hits(between, *ellipse) == 0U,
                  "ellipse: offset target is missed by the model ellipse");
            check(target_hits(between, circle) > 0U,
                  "ellipse: the same offset target is hit by the fallback circle");
            // Production defaults: the spec built from the payload carries the same ellipse.
            const auto production = production_participant(0U, kModel, model);
            check(production.collision_ellipse.has_value() &&
                      production.collision_ellipse->bounding_radius == ellipse->bounding_radius,
                  "ellipse: production_participant(model) stores the model ellipse");
            // Without an ellipse the scenario refuses to run (no silent fallback).
            CombatParticipantSpec missing = production;
            missing.collision_ellipse.reset();
            CombatScenarioConfig bad;
            bad.participants = {missing};
            bool rejected = false;
            try {
                CombatScenario sc(course, bad);
            } catch (const std::invalid_argument&) {
                rejected = true;
            }
            check(rejected, "ellipse: a participant without an ellipse is rejected");
        }
    }

    {
        // Non-owner shooter against participant 0 (the role a hosted shooter plays against
        // the local car in the drive loop). One Missile (40 damage) kills a 30-health car
        // and the kill is credited to the shooter, not to the victim.
        auto shooter = car(1, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {3, -1, -1};
        shooter.equipment.front[0] = slot(1U);
        shooter.script = script(1U);
        fire(shooter.script, 0U, 1U);
        auto victim = car(0, 3.0, 0.0, 0.0, 30);
        CombatScenarioConfig cfg;
        cfg.participants = {victim, shooter};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 200U);
        bool destroyed_credited = false;
        std::optional<std::uint8_t> destroyed_source;
        bool seen_destroyed = false;
        for (const auto& record : sc.telemetry())
            for (const auto& e : record.events)
                if (e.kind == CombatEventKind::destroyed && e.participant == 0U && !seen_destroyed) {
                    seen_destroyed = true;
                    destroyed_credited = e.credited;
                    destroyed_source = e.source;
                }
        check(seen_destroyed && destroyed_credited && destroyed_source == std::optional<std::uint8_t>{1U},
              "non-owner kill: destruction of participant 0 is attributed to participant 1 and credited");
        check(sc.session().combat_result(1U, 0U) == 1 && sc.session().score(1U) == 1 &&
                  sc.session().score(0U) == 0,
              "non-owner kill: session credits participant 1 only");
    }
    {
        // The same non-owner Missile against a protected participant 0: the charge absorbs
        // the hit, health is kept, and a blocked hit attributes nothing.
        auto shooter = car(1, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {3, -1, -1};
        shooter.equipment.front[0] = slot(1U);
        shooter.script = script(1U);
        fire(shooter.script, 0U, 1U);
        auto victim = car(0, 3.0, 0.0, 0.0, 80);
        victim.equipment.special_remaining = 1U;
        CombatScenarioConfig cfg;
        cfg.participants = {victim, shooter};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 200U);
        const auto& received = sc.hits_received(0U);
        check(received.size() == 1U && received[0].blocked && received[0].attacker == 1U,
              "protected non-owner shot: one blocked hit from participant 1");
        check(sc.car(0U).current_health == 80 && sc.equipment(0U).special_remaining == 0U,
              "protected non-owner shot: health kept and the charge is spent");
        check(!sc.attribution().source(0U).has_value(),
              "protected non-owner shot: a blocked hit does not attribute participant 0");
    }

    {
        // Original +0xa14 low-health latch, state only: set at the end of a tick when
        // health is below 30; a car at 80 health stays clear. Default config has no
        // effect on the other state.
        auto low = car(0, 0.0, 0.0, 0.0, 20);
        auto healthy = car(1, 10.0, 0.0, 0.0, 80);
        CombatScenarioConfig cfg;
        cfg.participants = {low, healthy};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 2U);
        check(sc.low_health_latched(0U) && !sc.low_health_latched(1U),
              "low-health latch: set below 30 health and clear at 80");
        check(sc.car(0U).current_health == 20 && sc.car(0U).car_active,
              "low-health latch: the latch does not change health or activity");
    }

    {
        // MCR-13 steering: the captured original P0 steers left from tick 504 (latched on
        // the 6-tick poll, full scale). The scenario must bind the model's contact anchors:
        // with the fallback axle span (0.4 m) instead of the model wheelbase (0.195 m) the
        // yaw rate halves and the lateral velocity drifts about 2x from the original.
        auto spec = steer_capture_car();
        spec.script.assign(546U, CombatScriptInput{});
        for (std::size_t t = 500U; t < 506U; ++t) {
            spec.script[t].vehicle.throttle = 1.0F;
            spec.script[t].vehicle.steering = -1.0F;
        }
        for (std::size_t t = 507U; t < 545U; ++t) {
            spec.script[t].vehicle.throttle = 1.0F;
            spec.script[t].vehicle.steering = -1.0F;
        }
        CombatScenarioConfig steer_cfg;
        steer_cfg.participants = {spec};
        const auto steer_course = ground_course(40.0F);
        CombatScenario steer_sc(steer_course, steer_cfg);
        double worst = 0.0;
        std::size_t next = 0U;
        for (std::uint64_t t = 0U; t <= 545U; ++t) {
            steer_sc.step();
            if (next < kOriginalSteerTrace.size() && kOriginalSteerTrace[next].tick == t) {
                const auto& row = kOriginalSteerTrace[next++];
                const auto& car_state = steer_sc.car(0U);
                worst = std::max({worst, std::abs(car_state.pos_x - row.x),
                                  std::abs(car_state.pos_y - row.y),
                                  std::abs(car_state.vel_x - row.vx),
                                  std::abs(car_state.vel_y - row.vy)});
            }
        }
        check(next == kOriginalSteerTrace.size() && worst < 1e-6,
              "steer capture: P0 position and planar velocity match the original, ticks 504..545");

        std::array<std::byte, 64U> encoded{};
        const auto model = combat_test::make_combat_test_model(encoded);
        const auto production = production_participant(0U, kModel, model);
        const auto anchors = original_model_contact_anchors(model);
        check(production.collision_ellipse.has_value() &&
                  production.collision_ellipse->contact_anchors.has_value() && anchors.has_value() &&
                  production.collision_ellipse->contact_anchors->wheelbase == anchors->wheelbase,
              "production ellipse carries the model contact anchors");
        CombatScenarioConfig bound_cfg;
        bound_cfg.participants = {production};
        CombatScenario bound_sc(course, bound_cfg);
        check(bound_sc.params(0U).model_contact_anchors.has_value(),
              "scenario binds the contact anchors into the vehicle parameters");

        // Right steer on the same run (model 0): left on polls 504..534, no steer key on 540,
        // then right from poll 546, throttle held. The scenario latches the input on the 6-tick
        // poll, so per-tick values only matter at the poll ticks.
        auto right_spec = micro_right_steer_capture_car();
        right_spec.script.assign(700U, CombatScriptInput{});
        // Key spans of mcr13-mine-buy-b (manifest p0_keys, half-open): [500,540) left + up,
        // [540,546) rear + up (no steer key), [546,700) right + up. The shim ORs overlapping spans.
        for (std::size_t t = 500U; t < 700U; ++t) {
            if (t < 540U) {
                right_spec.script[t].vehicle.steering = -1.0F;
            } else if (t >= 546U) {
                right_spec.script[t].vehicle.steering = 1.0F;
            }
            right_spec.script[t].vehicle.throttle = 1.0F;
        }
        CombatScenarioConfig right_cfg;
        right_cfg.participants = {right_spec};
        CombatScenario right_sc(steer_course, right_cfg);
        double right_worst = 0.0;
        std::size_t right_next = 0U;
        for (std::uint64_t t = 0U; t <= 623U; ++t) {
            right_sc.step();
            if (right_next < kOriginalRightSteerTrace.size() &&
                kOriginalRightSteerTrace[right_next].tick == t) {
                const auto& row = kOriginalRightSteerTrace[right_next++];
                const auto& car_state = right_sc.car(0U);
                right_worst = std::max({right_worst, std::abs(car_state.pos_x - row.x),
                                        std::abs(car_state.pos_y - row.y),
                                        std::abs(car_state.vel_x - row.vx),
                                        std::abs(car_state.vel_y - row.vy)});
            }
        }
        check(right_next == kOriginalRightSteerTrace.size() && right_worst < 1e-6,
              "right steer capture: P0 (model 0) position and planar velocity match, ticks 504..623");

        // Reverse from rest and brake while moving (MCR-13 reverse and brake capture): the same
        // fixture with the throttle script of each run. Only the throttle sign and magnitude
        // change; steering is neutral. Tolerance 1e-6 on planar position and velocity.
        const auto run_throttle_trace = [&](auto throttle_at,
                                            const std::array<OriginalSteerRow, 5>& trace,
                                            const char* label) {
            auto spec = micro_right_steer_capture_car();
            // The pair replay starts P0 at the micro-unit yaw the shim writes (1570796), not the
            // exact atan2 used by the steer fixture; the 3.3e-7 rad difference moves vx by ~3.6e-6.
            spec.initial.yaw = 1.570796;
            spec.script.assign(700U, CombatScriptInput{});
            for (std::size_t t = 500U; t < 700U; ++t) {
                spec.script[t].vehicle.throttle = throttle_at(t);
            }
            CombatScenarioConfig cfg;
            cfg.participants = {spec};
            CombatScenario sc(steer_course, cfg);
            double worst = 0.0;
            std::size_t next = 0U;
            for (std::uint64_t t = 0U; t <= 640U; ++t) {
                sc.step();
                if (next < trace.size() && trace[next].tick == t) {
                    const auto& row = trace[next++];
                    const auto& car_state = sc.car(0U);
                    worst = std::max({worst, std::abs(car_state.pos_x - row.x),
                                      std::abs(car_state.pos_y - row.y),
                                      std::abs(car_state.vel_x - row.vx),
                                      std::abs(car_state.vel_y - row.vy)});
                }
            }
            check(next == trace.size() && worst < 1e-6, label);
        };
        // Reverse: down on polls 500..579 (throttle -1), nothing else.
        run_throttle_trace(
            [](std::size_t t) { return t < 580U ? -1.0F : 0.0F; }, kOriginalReverseTrace,
            "reverse from rest: P0 (model 0) moves backward, DOWN 500..579, matches ticks 520..640");
        // Brake: up 500..559, then down 560..619 (the down span reverses the forward velocity).
        run_throttle_trace(
            [](std::size_t t) {
                if (t < 560U) return 1.0F;
                if (t < 620U) return -1.0F;
                return 0.0F;
            },
            kOriginalBrakeTrace,
            "brake while moving: P0 (model 0) decelerates on DOWN after UP, matches ticks 520..620");

        // Purchased engine level from rest, full throttle on 500..620 (MCR-13 round 19). Only the
        // engine is pinned: a tire-5 replay of the motor-3 trace also matches, so the straight segment
        // does not depend on tire level. The fixture's default yaw atan2(1, -2e-10) is the Original's tick-0 yaw (1.570796327); the
        // micro-unit override used by the reverse and brake replays would shift vx by ~3.6e-6 here.
        // The generic trace type lets both fixed-size arrays share one replay.
        const auto run_upgrade_trace = [&](int engine, int tire, const auto& trace,
                                           const char* label) {
            auto spec = micro_right_steer_capture_car();
            spec.engine_upgrade_level = engine;
            spec.tire_upgrade_level = tire;
            spec.script.assign(700U, CombatScriptInput{});
            for (std::size_t t = 500U; t <= 620U; ++t) {
                spec.script[t].vehicle.throttle = 1.0F;
            }
            CombatScenarioConfig cfg;
            cfg.participants = {spec};
            CombatScenario sc(steer_course, cfg);
            double worst = 0.0;
            std::size_t next = 0U;
            for (std::uint64_t t = 0U; t <= trace.back().tick; ++t) {
                sc.step();
                if (next < trace.size() && trace[next].tick == t) {
                    const auto& row = trace[next++];
                    const auto& car_state = sc.car(0U);
                    worst = std::max({worst, std::abs(car_state.pos_x - row.x),
                                      std::abs(car_state.pos_y - row.y),
                                      std::abs(car_state.vel_x - row.vx),
                                      std::abs(car_state.vel_y - row.vy)});
                }
            }
            check(next == trace.size() && worst < 1e-6, label);
        };
        run_upgrade_trace(3, 4, kOriginalEngine3Tire4Trace,
                          "motor 3 (snapshot tire 4): P0 accelerates from rest, ticks 504..620");
        run_upgrade_trace(5, 0, kOriginalEngine5Tire0Trace,
                          "motor 5, tire 0: P0 accelerates from rest, ticks 504..612 (before the barrier)");
    }

    {
        // Probe pose (FUN_PAIR_POSE_AT, MCR-13 follower pilots): a parked follower is posed at tick
        // 200 three metres behind a leader that is already driving at full throttle, with the
        // leader's heading and velocity. The pose is applied before the update of its tick.
        constexpr std::uint64_t kPoseTick = 200U;
        constexpr std::uint64_t kLastTick = 260U;
        const auto run = [&](bool pose_follower) {
            auto leader = car(0, 0.0, 0.0, 0.0, 80);
            leader.script = script(kLastTick + 1U);
            drive(leader.script, 0U, kLastTick + 1U, 1.0F);
            auto follower = car(1, -20.0, 0.0, 0.0, 80);
            follower.script = script(kLastTick + 1U);
            CombatScenarioConfig cfg;
            cfg.participants = {leader, follower};
            CombatScenario sc(course, cfg);
            struct Result {
                double lead_x, lead_y, lead_vx, lead_vy, heading;
                double follow_x, follow_y, follow_speed;
                bool always_behind;
                double first_step_progress;
                std::int32_t follower_health;
                bool exact_after_pose;
            };
            Result out{};
            out.always_behind = true;
            for (std::uint64_t t = 0; t <= kLastTick; ++t) {
                if (pose_follower && t == kPoseTick) {
                    const double h = sc.car(0U).yaw;
                    const double px = sc.car(0U).pos_x - 3.0 * std::cos(h);
                    const double py = sc.car(0U).pos_y - 3.0 * std::sin(h);
                    sc.probe_set_car_pose(1U, px, py, 0.0, h, sc.car(0U).vel_x, sc.car(0U).vel_y);
                    const auto& f = sc.car(1U);
                    out.exact_after_pose = f.pos_x == px && f.pos_y == py && f.pos_z == 0.0 &&
                                           f.yaw == h && f.forward_x == std::cos(h) &&
                                           f.forward_y == std::sin(h) && f.vel_x == sc.car(0U).vel_x &&
                                           f.vel_y == sc.car(0U).vel_y &&
                                           f.speed == std::sqrt(f.vel_x * f.vel_x + f.vel_y * f.vel_y);
                    const double from_x = f.pos_x;  // copy: car() returns a live reference
                    const double from_y = f.pos_y;
                    sc.step();  // this update is tick kPoseTick, integrated from the posed state
                    const auto& g = sc.car(1U);
                    out.first_step_progress = (g.pos_x - from_x) * std::cos(h) +
                                              (g.pos_y - from_y) * std::sin(h);
                    continue;
                }
                sc.step();
                if (t >= kPoseTick && pose_follower) {
                    const auto& l = sc.car(0U);
                    const auto& f = sc.car(1U);
                    const double gap = (l.pos_x - f.pos_x) * std::cos(l.yaw) +
                                       (l.pos_y - f.pos_y) * std::sin(l.yaw);
                    out.always_behind = out.always_behind && gap > 0.0;
                }
            }
            out.lead_x = sc.car(0U).pos_x;
            out.lead_y = sc.car(0U).pos_y;
            out.lead_vx = sc.car(0U).vel_x;
            out.lead_vy = sc.car(0U).vel_y;
            out.heading = sc.car(0U).yaw;
            out.follow_x = sc.car(1U).pos_x;
            out.follow_y = sc.car(1U).pos_y;
            out.follow_speed = sc.car(1U).speed;
            out.follower_health = sc.car(1U).current_health;
            return out;
        };
        const auto posed = run(true);
        const auto control = run(false);
        check(posed.exact_after_pose, "pose: posed state is stored exactly (position, heading, forward, velocity, speed)");
        check(posed.lead_x == control.lead_x && posed.lead_y == control.lead_y &&
                  posed.lead_vx == control.lead_vx && posed.lead_vy == control.lead_vy,
              "pose: posing the follower leaves the leader's trajectory unchanged");
        check(control.follow_x == -20.0 && control.follow_y == 0.0 && control.follow_speed == 0.0,
              "pose: an unposed follower stays parked");
        check(posed.first_step_progress > 0.0,
              "pose: the update of the posed tick moves the follower along its heading");
        check(posed.always_behind,
              "pose: the follower stays behind the leader for every tick after the pose");
        check(posed.follow_speed > 0.0 && posed.follower_health == 80,
              "pose: the posed follower keeps its velocity and takes no damage without weapons");

        CombatScenarioConfig cfg;
        cfg.participants = {car(0, 0.0, 0.0, 0.0, 80)};
        CombatScenario single(course, cfg);
        single.probe_set_car_pose(0U, 1.0, 2.0, 3.0, 0.7, 4.0, 5.0);
        const auto before_position = single.car(0U);
        single.probe_set_car_position(0U, 7.0, 8.0, 9.0);
        const auto& after_position = single.car(0U);
        check(after_position.pos_x == 7.0 && after_position.pos_y == 8.0 &&
                  after_position.pos_z == 9.0 && after_position.yaw == before_position.yaw &&
                  after_position.vel_x == before_position.vel_x && after_position.vel_y == before_position.vel_y &&
                  after_position.vel_z == before_position.vel_z &&
                  after_position.ground_z == before_position.ground_z &&
                  after_position.prev_ground_z == before_position.prev_ground_z,
              "position probe: changes only position, preserving motion and ground state");
        bool threw = false;
        try {
            single.probe_set_car_pose(1U, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
        } catch (const std::out_of_range&) {
            threw = true;
        }
        check(threw, "pose: an unknown participant id is rejected");
    }

    if (failures != 0) {
        std::cerr << failures << " combat scenario check(s) failed\n";
        return 1;
    }
    std::cout << "combat scenario tests passed\n";
    return 0;
}
