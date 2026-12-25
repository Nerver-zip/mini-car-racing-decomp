// Drives the World Tour without a window, to measure its balance: the real
// courses, cars and computer drivers, with a computer driver at the player's
// wheel too. It needs the owner's own game files and is not part of the tests.
//
//   drivers                        how good each of the 64 drivers is
//   matrix [difficulty driver]     places by the money in both sides' cars
//   combat [difficulty]            what the opponents shoot, beside the Championship
//   campaign [players worlds]      whole campaigns, race by race, or their start
//
// analysis/evidence/MCRE-05-WORLD-TOUR-BALANCE.md has the results.
#include "mcr/app/fun_loadout.hpp"
#include "mcr/app/world_tour/campaign.hpp"
#include "mcr/app/world_tour/opponents.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/opponent_course_navigation.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <variant>

namespace {
using namespace mcr;
using namespace mcr::app;
using namespace mcr::app::world_tour;
using simulation::CpuDifficulty;

struct Course {
    std::vector<std::byte> bytes;
    formats::AsphaltDuellCoursePayloadView payload;
    std::unique_ptr<simulation::CourseCollisionWorld> world;
    simulation::OpponentCourseNavigation navigation;
};
struct Mesh {
    std::vector<std::byte> bytes;
    formats::AsphaltDuellMeshPayloadView payload;
};

class Files {
  public:
    explicit Files(const std::string &path) : file_(path, std::ios::binary) {
        std::array<std::byte, formats::datfile_index_size> head{};
        file_.read(reinterpret_cast<char *>(head.data()), head.size());
        const auto parsed =
            formats::parse_datfile_index(head, std::filesystem::file_size(path));
        index_ = std::get<formats::DatfileIndex>(parsed);
        for (std::size_t i = 0; i < 40; ++i) {
            auto &course = courses[i];
            course.bytes = read(i);
            const auto decoded = formats::decode_asphalt_duell_course_payload(course.bytes);
            course.payload = std::get<formats::AsphaltDuellCoursePayloadView>(decoded);
            course.world = std::make_unique<simulation::CourseCollisionWorld>(
                simulation::CourseCollisionWorld::from_course_payload(course.payload));
            course.navigation =
                simulation::build_opponent_course_navigation(course.payload, *course.world);
        }
        for (std::size_t i = 0; i < 8; ++i) {
            meshes[i].bytes =
                read(formats::asphalt_duell_vehicle_model_resource_id(i, 0).value());
            meshes[i].payload = std::get<formats::AsphaltDuellMeshPayloadView>(
                formats::decode_asphalt_duell_mesh_payload(meshes[i].bytes));
        }
    }
    std::array<Course, 40> courses;
    std::array<Mesh, 8> meshes;

  private:
    std::vector<std::byte> read(std::size_t id) {
        const auto extent = index_.entry(id).value();
        std::vector<std::byte> bytes(extent.length);
        file_.seekg(static_cast<std::streamoff>(extent.offset));
        file_.read(reinterpret_cast<char *>(bytes.data()),
                   static_cast<std::streamsize>(bytes.size()));
        if (!file_) throw std::runtime_error("cannot read resource " + std::to_string(id));
        return bytes;
    }
    std::ifstream file_;
    formats::DatfileIndex index_;
};

struct Race {
    std::size_t course{};
    int laps{4};
    Opponents opponents;
    std::vector<simulation::OriginalVersusCpuParticipant> rivals{}; // instead of those
    CpuDifficulty difficulty{CpuDifficulty::medium};
    std::uint32_t profile{}; // the driver at the player's wheel
    VehicleLoadout car;
    std::uint32_t seed{};
};
struct Finish {
    int place{8};
    std::uint32_t ticks{};
    std::int32_t place_money{}, extra_money{};
    std::uint32_t shots{}; // of all opponents
    int damage{};          // to the player, falls included
    std::array<std::int32_t, 8> earned{};
};

Finish drive(const Files &files, const Race &race) {
    const auto &course = files.courses[race.course];
    const simulation::VersusGridState starts;
    std::vector<simulation::RaceDriverSetup> grid;
    const auto parameters =
        fun_vehicle_parameters(race.car.model, race.car, course.payload.course_theme());
    auto player = simulation::make_race_driver(course.payload, files.meshes[race.car.model].payload,
                                               0, race.car.model, 0, race.laps, parameters, starts);
    player.front_ids = fun_front_weapon_ids(race.car);
    player.inventory = fun_front_refill_state(race.car);
    if (player.inventory.rear_factor) player.rear_id = race.car.back.cell;
    if (player.inventory.extra_capacity) player.extra_id = static_cast<int>(race.car.extra.cell) - 2;
    for (auto &slot : player.inventory.front) slot.remaining = 0;
    player.inventory.special_remaining = 0;
    player.inventory.rear_remaining = player.inventory.extra_remaining = 0;
    fun_apply_ram_booster(player.car, race.car);
    grid.push_back(std::move(player));
    const auto rivals = race.rivals.empty() ? make_opponents(race.opponents, 0) : race.rivals;
    for (const auto &row : rivals)
        grid.push_back(simulation::make_versus_cpu(course.payload,
                                                   files.meshes[row.model_index].payload, row,
                                                   race.difficulty, race.laps, starts));
    simulation::RaceDrivers drivers(*course.world, grid, course.navigation);
    auto rng = race.seed;
    drivers.initialize_objects(rng);
    // Below Hard, a computer driver does not press the pedal down. People do.
    simulation::CpuDriver wheel(
        simulation::original_cpu_parameters(race.profile, CpuDifficulty::hard).value(),
        grid.front().parameters);
    std::array<simulation::RaceRequest, 8> requests{};
    std::array<simulation::CpuVehicle, 8> cars{};
    Finish finish;
    const auto ammunition = [&](std::size_t i) {
        std::uint32_t sum = 0;
        for (const auto &slot : drivers.inventory(i).front) sum += slot.remaining;
        return sum;
    };
    for (int tick = -1; tick < 120 * 60 * 15; ++tick) {
        for (std::size_t i = 0; i < 8; ++i)
            cars[i] = simulation::cpu_vehicle(drivers.car(i), drivers.parameters(i));
        const bool refresh = tick < 0 || tick % 4 == 0;
        requests[0].input =
            wheel.decide(refresh, drivers.observe_cpu(0), cars, 0, course.navigation);
        if (refresh) {
            // What RaceDrivers::step does for a computer driver that is stuck
            // or was hit. It counts this one as a person and does not.
            auto &car = const_cast<simulation::OriginalVehicleState &>(drivers.car(0));
            auto &inventory = const_cast<simulation::FunRefillState &>(drivers.inventory(0));
            if (wheel.state().stuck_damage) {
                (void)simulation::apply_fun_projectile_damage(car, inventory, 1);
                simulation::record_fun_damage_penalty(car, -1, 0);
            }
            if (wheel.state().contact_latch_consumed) car.original_contact_latched = false;
        }
        std::array<std::uint32_t, 8> before{};
        for (std::size_t i = 1; i < 8; ++i) before[i] = ammunition(i);
        const auto health = std::max(drivers.car(0).current_health, 0);
        (void)drivers.step(requests);
        drivers.publish_render_anchors();
        for (std::size_t i = 1; i < 8; ++i)
            finish.shots += before[i] - std::min(before[i], ammunition(i));
        finish.damage += std::max(health - std::max(drivers.car(0).current_health, 0), 0);
        if (!drivers.results().race_finished()) continue;
        simulation::VersusGridState next;
        for (const auto &row : drivers.circuit_results(next)) {
            finish.earned.at(row.standing.participant) = row.award.credits();
            if (row.standing.participant != 0) continue;
            finish.place = static_cast<int>(row.standing.place) + 1;
            finish.ticks = static_cast<std::uint32_t>(drivers.session(0).driver().total_ticks);
            finish.place_money = row.award.rank_credit;
            finish.extra_money = row.award.extras;
        }
        break;
    }
    return finish;
}

// What somebody would do who wants to win: grip and power first, a weapon and
// some armor on the way, and a better car as soon as it does not come bare.
struct Shopper {
    VehicleLoadout car;
    std::int32_t credits{};

    [[nodiscard]] std::int32_t worth() const {
        return frontend_vehicle_prices[car.model] + garage_money_spent(car);
    }
    void upgrade() {
        const auto weapon = [&] {
            if (car.front[0].level != 0) return;
            for (std::size_t cell = 0; cell < garage_item_count(GarageCategory::weapons); ++cell)
                if (garage_item_available(car.model, GarageCategory::weapons, cell) &&
                    garage_buy_item(car, credits, GarageCategory::weapons, cell).changed)
                    return;
        };
        // Level by level. What is too expensive today does not keep them
        // from buying something else of the same level.
        for (std::uint8_t level = 1; level <= garage_maximum_level; ++level) {
            weapon();
            for (const auto slot : {GarageSlot::tires, GarageSlot::motor, GarageSlot::armor}) {
                const auto &have = slot == GarageSlot::tires   ? car.tires
                                   : slot == GarageSlot::motor ? car.motor
                                                               : car.armor;
                if (have < level) (void)garage_upgrade_slot(car, credits, slot);
            }
            if (car.tires < level || car.motor < level || car.armor < level) return;
        }
    }
    void shop() {
        // The best car that leaves enough for two levels of tires and motor.
        for (std::size_t model = 8; model-- > static_cast<std::size_t>(car.model) + 1U;) {
            const auto money = credits + garage_trade_in_value(car);
            if (money < frontend_vehicle_prices[model] + 16500) continue;
            credits = money - frontend_vehicle_prices[model];
            car = {};
            car.model = static_cast<std::uint8_t>(model);
            break;
        }
        upgrade();
    }
};

Shopper with_money(std::int32_t money) {
    Shopper player;
    // The same rule, from nothing
    std::size_t best = 1;
    for (std::size_t model = 0; model < 8; ++model)
        if (money >= frontend_vehicle_prices[model] + (model > 1 ? 16500 : 0)) best = model;
    player.car.model = static_cast<std::uint8_t>(best);
    player.credits = money - frontend_vehicle_prices[best];
    player.upgrade();
    return player;
}

template <class Task> void in_parallel(std::size_t count, Task task) {
    std::atomic<std::size_t> next{};
    std::vector<std::jthread> threads;
    const auto workers = std::max(1U, std::getenv("LAB_THREADS")
                                          ? static_cast<unsigned>(std::atoi(std::getenv("LAB_THREADS")))
                                          : std::thread::hardware_concurrency());
    for (unsigned i = 0; i < workers; ++i)
        threads.emplace_back([&] {
            for (std::size_t j; (j = next++) < count;) try {
                    task(j);
                } catch (const std::exception &error) {
                    std::cerr << "race " << j << ": " << error.what() << '\n';
                }
        });
}

// Places by the money in the player's car and in those of the opponents.
void matrix(const Files &files, int argc, char **argv) {
    const auto difficulty = static_cast<CpuDifficulty>(argc > 3 ? std::atoi(argv[3]) : 1);
    const auto profile = static_cast<std::uint32_t>(argc > 4 ? std::atoi(argv[4]) : 37);
    const auto seeds = argc > 5 ? std::atoi(argv[5]) : 2;
    constexpr std::array<std::int32_t, 8> money{11500, 20000, 32000, 48000,
                                                66000, 88000, 115000, 150000};
    struct Cell {
        Race race;
        std::size_t mine{}, theirs{};
        Finish finish;
    };
    std::vector<Cell> cells;
    for (std::size_t course = 0; course < 40; course += argc > 6 ? static_cast<std::size_t>(std::atoi(argv[6])) : 3U)
        for (std::size_t mine = 0; mine < money.size(); ++mine)
            for (std::size_t theirs = 0; theirs < money.size(); ++theirs)
                for (int seed = 0; seed < seeds; ++seed) {
                    Cell cell{{}, mine, theirs, {}};
                    cell.race.course = course;
                    cell.race.opponents = {static_cast<std::uint8_t>((course * 7) % 64),
                                           money[theirs], 0,
                                           static_cast<std::uint32_t>(course * 100 + 7)};
                    cell.race.difficulty = difficulty;
                    cell.race.profile = profile;
                    cell.race.car = with_money(money[mine]).car;
                    cell.race.seed = static_cast<std::uint32_t>(seed + 1);
                    cells.push_back(cell);
                }
    in_parallel(cells.size(), [&](std::size_t i) { cells[i].finish = drive(files, cells[i].race); });
    std::cout << "course,mine,theirs,seed,place,seconds,place_money,extra_money\n";
    for (const auto &cell : cells)
        std::cout << cell.race.course << ',' << money[cell.mine] << ',' << money[cell.theirs] << ','
                  << cell.race.seed << ',' << cell.finish.place << ',' << cell.finish.ticks / 120
                  << ',' << cell.finish.place_money << ',' << cell.finish.extra_money << '\n';
}

// The five courses of League A in both campaigns, with the player's first car
// and a weapon. In the Championship the rivals earn and buy from race to race.
void combat(const Files &files, int argc, char **argv) {
    constexpr std::size_t games = 8, courses = 5;
    const auto difficulty = static_cast<CpuDifficulty>(argc > 3 ? std::atoi(argv[3]) : 1);
    struct Sum {
        int armed{}, shots{}, damage{};
    };
    std::array<std::array<std::array<Sum, courses>, games>, 2> sums{};
    in_parallel(games * (courses + 1U), [&](std::size_t job) {
        const auto game = job % games, part = job / games;
        Race race;
        race.difficulty = difficulty;
        race.profile = 37;
        race.car = with_money(12500).car;
        race.seed = static_cast<std::uint32_t>(1 + game * 50);
        const auto run = [&](std::size_t campaign, std::size_t course) {
            race.course = course;
            auto finish = drive(files, race);
            int armed = 0;
            for (const auto &rival : race.rivals) armed += rival.front_ids[0] >= 0;
            sums[campaign][game][course] = {armed, static_cast<int>(finish.shots), finish.damage};
            return finish;
        };
        if (part < courses) {
            race.rivals = make_opponents(content().leagues[0].worlds.at(part).opponents, 0);
            (void)run(1, part);
            return;
        }
        constexpr std::array<std::uint32_t, 7> slots{1, 2, 3, 4, 5, 6, 7};
        std::array<std::int32_t, 8> paints{0, -1, -1, -1, -1, -1, -1, -1};
        race.rivals = simulation::original_championship_cpu_roster(
                          {simulation::OriginalCpuSetupMode::championship_single_player, slots,
                           paints, static_cast<std::uint32_t>(difficulty), 0,
                           static_cast<std::uint32_t>(content().starting_money),
                           static_cast<std::uint32_t>(77 + game * 1013)})
                          .value()
                          .computers;
        for (auto &rival : race.rivals) simulation::advance_versus_cpu(rival, 0);
        for (std::size_t course = 0; course < courses; ++course) {
            const auto finish = run(0, course);
            for (std::size_t i = 0; i < race.rivals.size(); ++i)
                simulation::advance_versus_cpu(race.rivals[i], finish.earned[i + 1U]);
        }
    });
    std::cout << "campaign,course,armed,shots,damage\n";
    for (std::size_t campaign = 0; campaign < 2; ++campaign)
        for (std::size_t course = 0; course < courses; ++course) {
            Sum all;
            for (const auto &game : sums[campaign]) {
                all.armed += game[course].armed;
                all.shots += game[course].shots;
                all.damage += game[course].damage;
            }
            const auto mean = [](int sum) { return static_cast<double>(sum) / games; };
            std::cout << (campaign ? "World Tour," : "Championship,") << course + 1U << ','
                      << mean(all.armed) << ',' << mean(all.shots) << ',' << mean(all.damage) << '\n';
        }
}

// How well each of the original's 64 drivers does at the player's wheel, with
// the same money as the opponents.
void drivers(const Files &files) {
    std::vector<Race> races;
    for (std::uint32_t profile = 0; profile < 64; ++profile)
        for (std::size_t course = 1; course < 40; course += 5) {
            Race race;
            race.course = course;
            race.opponents = {static_cast<std::uint8_t>(course * 7 % 64), 40000, 20,
                              static_cast<std::uint32_t>(course * 100 + 7)};
            race.profile = profile;
            race.car = with_money(40000).car;
            race.seed = profile + 1;
            races.push_back(race);
        }
    std::vector<Finish> finishes(races.size());
    in_parallel(races.size(), [&](std::size_t i) { finishes[i] = drive(files, races[i]); });
    std::cout << "profile,course,place,ticks\n";
    for (std::size_t i = 0; i < races.size(); ++i)
        std::cout << races[i].profile << ',' << races[i].course << ',' << finishes[i].place << ','
                  << finishes[i].ticks << '\n';
}

// One virtual player drives the whole campaign. After a race that did not
// complete the world, they try again, and earn money in the best open world
// in between when they keep failing.
struct Step {
    std::string world;
    int place{}, attempt{}, replays{};
    std::uint32_t seconds{};
    std::int32_t paid{}, credits{}, worth{};
    std::uint8_t model{};
    bool completed{};
};
template <class Report>
void play(const Files &files, const Content &content, CpuDifficulty difficulty,
          std::uint32_t profile, std::uint32_t player, std::size_t worlds, Report report) {
    auto shopper = with_money(content.starting_money);
    auto campaign = begin(content, difficulty, shopper.car, 0, shopper.credits);
    int attempts = 0;
    std::uint32_t seed = player * 1000U;
    for (int race_number = 0; race_number < 160; ++race_number) {
        const auto target = next(content, campaign);
        if (!target || target->league * 5U + target->world >= worlds) break;
        // Two attempts, then one race for money, and so on.
        auto ref = *target;
        const bool for_money = attempts != 0 && attempts % 3 == 2 && (ref.league || ref.world);
        if (for_money) {
            // The best paid of the last five that they can win: the latest.
            const auto flat = ref.league * 5U + ref.world - 1U;
            const auto back = std::min<std::size_t>(flat, static_cast<std::size_t>(attempts) / 3U);
            ref = {static_cast<std::uint8_t>((flat - back) / 5U),
                   static_cast<std::uint8_t>((flat - back) % 5U)};
        }
        const auto &world = *find(content, ref);
        Race race;
        race.course = world.course;
        race.laps = world.laps;
        race.opponents = world.opponents;
        race.difficulty = difficulty;
        race.profile = profile;
        race.car = campaign.car;
        race.seed = ++seed;
        const auto finish = drive(files, race);
        RaceOutcome outcome;
        outcome.finished = true;
        outcome.place = static_cast<std::uint8_t>(finish.place);
        outcome.race_ticks = finish.ticks;
        outcome.place_money = finish.place_money;
        outcome.extra_money = finish.extra_money;
        const auto result = settle(content, campaign, ref, outcome);
        shopper = {campaign.car, campaign.credits};
        shopper.shop();
        campaign.car = shopper.car;
        campaign.credits = shopper.credits;
        report(Step{world.id, finish.place, attempts, for_money, finish.ticks / 120, result.paid(),
                    campaign.credits, shopper.worth(), campaign.car.model,
                    result.first_completion});
        attempts = result.first_completion ? 0 : attempts + 1;
    }
}

void campaigns(const Files &files, int argc, char **argv) {
    const auto players = argc > 3 ? std::atoi(argv[3]) : 1;
    const auto worlds = argc > 4 ? static_cast<std::size_t>(std::atoi(argv[4])) : std::size_t{40};
    // `drivers` says how good they are: with the same car as their opponents
    // they finish 6th, 5th, 4th and 1st on average.
    constexpr std::array<std::uint32_t, 4> profiles{26, 55, 37, 13};
    struct Run {
        int difficulty{};
        std::size_t skill{};
        int player{};
        int worlds{}, races{}, replays{}; // counted while it goes on
    };
    std::vector<Run> runs;
    for (int difficulty = 0; difficulty < 3; ++difficulty)
        for (std::size_t skill = 0; skill < profiles.size(); ++skill)
            for (int player = 0; player < players; ++player)
                runs.push_back({difficulty, skill, player + 1, 0, 0, 0});
    std::cout << "difficulty,skill,player,world,place,attempt,for_money,seconds,paid,credits,worth,"
                 "model,completed\n";
    std::mutex output;
    in_parallel(runs.size(), [&](std::size_t i) {
        auto &run = runs[i];
        play(files, content(), static_cast<CpuDifficulty>(run.difficulty), profiles[run.skill],
             static_cast<std::uint32_t>(run.player), worlds, [&](const Step &step) {
                 const std::scoped_lock lock(output);
                 run.worlds += step.completed;
                 run.replays += step.replays;
                 ++run.races;
                 std::cout << run.difficulty << ',' << run.skill << ',' << run.player << ','
                           << step.world << ',' << step.place << ',' << step.attempt << ','
                           << step.replays << ',' << step.seconds << ',' << step.paid << ','
                           << step.credits << ',' << step.worth << ',' << +step.model << ','
                           << step.completed << std::endl;
             });
    });
    constexpr std::array difficulties{"Easy", "Medium", "Hard"};
    for (const auto &run : runs)
        std::cerr << difficulties[static_cast<std::size_t>(run.difficulty)] << ", driver "
                  << profiles[run.skill] << ", player " << run.player << ": " << run.worlds
                  << " worlds in " << run.races << " races, " << run.replays << " for money\n";
}

} // namespace

int main(int argc, char **argv) try {
    if (argc < 3)
        throw std::runtime_error("usage: mcr_world_tour_lab DATFILE drivers|matrix|combat|campaign");
    const Files files(argv[1]);
    if (std::string(argv[2]) == "matrix") matrix(files, argc, argv);
    if (std::string(argv[2]) == "drivers") drivers(files);
    if (std::string(argv[2]) == "combat") combat(files, argc, argv);
    if (std::string(argv[2]) == "campaign") campaigns(files, argc, argv);
    return 0;
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}
