// Charges and texts observed in analysis/evidence/FRONTEND-GARAGE-ROUTES.md.
#include "mcr/app/frontend_garage.hpp"

#include <array>
#include <iostream>
#include <string>

namespace {

int g_failures = 0;

#define CHECK(condition)                                                      \
    do {                                                                       \
        if (!(condition)) {                                                    \
            std::cerr << __FILE__ << ':' << __LINE__                           \
                      << " CHECK failed: " #condition << '\n';                 \
            ++g_failures;                                                      \
        }                                                                      \
    } while (false)

using namespace mcr::app;
using C = GarageCategory;
using S = GarageSlot;

[[nodiscard]] std::string text(const GarageOutcome& outcome) {
    return outcome.line ? garage_line_text(*outcome.line) : "<unchanged>";
}

[[nodiscard]] VehicleLoadout car(std::uint8_t model) {
    VehicleLoadout loadout;
    loadout.model = model;
    return loadout;
}

// Hover texts of analysis/evidence/FRONTEND-POSTRACE.md.
void test_hover_slot_lines() {
    auto loadout = car(3);  // Pickup: three front mounts.
    const auto line = [&](S slot, bool sell) {
        return garage_line_text(garage_hover_slot(loadout, slot, sell));
    };
    CHECK(line(S::motor, false) == "Upgrade engine! (5000 Credits)");
    CHECK(line(S::motor, true).empty());
    CHECK(line(S::front1, false).empty());
    loadout.front[0] = {0U, 1U};  // Laser.
    loadout.special = {0U, 1U};   // Ram-Booster.
    loadout.motor = garage_maximum_level;
    const auto before = loadout.motor;
    CHECK(line(S::front1, false) == "Upgrading for 750 Credits!");
    CHECK(line(S::front1, true) == "You'll get 375 Credits, if you sell it!");
    CHECK(line(S::motor, false) == "No more upgrades available!");
    CHECK(line(S::motor, true) == "You'll get 4500 Credits, if you sell it!");
    CHECK(line(S::special, false) == "No upgrades possible!");
    CHECK(line(S::special, true) == "You'll get 1650 Credits, if you sell it!");
    CHECK(line(S::extra, false).empty());
    CHECK(loadout.motor == before && loadout.front[0].level == 1U);
}

// RVA 0x4f300: every Jumpjet level costs 1000.
void test_jumpjet_levels() {
    auto loadout = car(1);
    std::int32_t credits = 2500;
    static_cast<void>(garage_buy_item(loadout, credits, C::special, 2U));
    const auto raised = garage_upgrade_slot(loadout, credits, S::extra);
    CHECK(raised.changed && credits == 500 && loadout.extra.level == 2U);
    CHECK(text(raised) == "Upgrading for 1000 Credits!");
    CHECK(garage_upgrade_slot(loadout, credits, S::extra).not_enough_money);
    // Observed: the cell purchase that reaches level five already says so.
    credits = 3000;
    GarageOutcome bought;
    for (int level = 3; level <= 5; ++level)
        bought = garage_buy_item(loadout, credits, C::special, 2U);
    CHECK(bought.changed && credits == 0 && loadout.extra.level == 5U);
    CHECK(text(bought) == "No more upgrades available!");
}

void test_slots_per_model() {
    constexpr std::array<int, 8U> front{1, 1, 2, 3, 3, 2, 2, 2};
    for (std::size_t model = 0U; model < front.size(); ++model) {
        int count = 0;
        for (const auto slot : {S::front1, S::front2, S::front3})
            count += garage_has_slot(model, slot) ? 1 : 0;
        CHECK(count == front[model]);
        CHECK(garage_has_slot(model, S::back));
        CHECK(garage_has_slot(model, S::extra));
        CHECK(garage_has_slot(model, S::special) == (model != 0U));
    }
}

void test_part_ladders() {
    struct Part {
        S slot;
        std::array<int, 5U> prices;
        const char* offer;
    };
    const std::array<Part, 3U> parts{{
        {S::motor, {5000, 6000, 7000, 8000, 9000}, "Upgrade engine! ("},
        {S::armor, {2000, 2500, 3000, 3500, 4000},
         "Additional armor for the defensive driver! ("},
        {S::tires, {2500, 3000, 3500, 4000, 4500}, "Upgrade tires! ("}}};
    for (std::uint8_t model = 0U; model < 8U; ++model) {
        for (const auto& part : parts) {
            auto loadout = car(model);
            int credits = 100000;
            for (std::size_t level = 0U; level < 5U; ++level) {
                const int before = credits;
                const auto outcome =
                    garage_upgrade_slot(loadout, credits, part.slot);
                CHECK(before - credits == part.prices[level]);
                CHECK(text(outcome) ==
                      (level == 4U
                           ? std::string("No more upgrades available!")
                           : part.offer + std::to_string(part.prices[level + 1U]) +
                                 " Credits)"));
            }
            const int before = credits;
            CHECK(!garage_upgrade_slot(loadout, credits, part.slot).changed);
            CHECK(credits == before);
            // Selling removes one level for half its price.
            const auto sold = garage_sell_slot(loadout, credits, part.slot);
            CHECK(credits - before == part.prices[4U] / 2);
            CHECK(text(sold) == "You'll get " +
                                    std::to_string(part.prices[3U] / 2) +
                                    " Credits, if you sell it!");
        }
    }
}

void test_items_install_upgrade_and_limits() {
    auto van = car(4U);
    int credits = 135000;
    auto outcome = garage_buy_item(van, credits, C::weapons, 0U);
    CHECK(credits == 134250);
    CHECK(text(outcome) ==
          "Laser, cheap weapon with big hit zone! (750 Credits)");
    // The installed Laser is raised rather than mounted twice.
    outcome = garage_buy_item(van, credits, C::weapons, 0U);
    CHECK(credits == 133500);
    CHECK(garage_slot_level(van, S::front1) == 2U);
    (void)garage_buy_item(van, credits, C::weapons, 1U);
    (void)garage_buy_item(van, credits, C::weapons, 2U);
    CHECK(credits == 131300);
    // No free front slot: text only, even without money.
    int poor = 0;
    outcome = garage_buy_item(van, poor, C::weapons, 3U);
    CHECK(!outcome.changed && !outcome.not_enough_money);
    CHECK(text(outcome) ==
          "Plasma, medium damage, bounces from the boundary! (1100 Credits)");
    CHECK(text(garage_buy_item(van, credits, C::weapons, 4U)) ==
          "Not available for this car!");
    CHECK(garage_item_available(4U, C::weapons, 5U));
    CHECK(text(garage_buy_item(van, credits, C::defense, 5U)).empty());

    // Slot upgrades: "Upgrading for N Credits!" up to five levels.
    for (int level = 2; level <= 5; ++level) {
        const int before = credits;
        outcome = garage_upgrade_slot(van, credits, S::front2);
        CHECK(before - credits == 1200);
        CHECK(text(outcome) == (level == 5
                                    ? "No more upgrades available!"
                                    : "Upgrading for 1200 Credits!"));
    }
    CHECK(text(garage_upgrade_slot(van, credits, S::front3)) ==
          "Upgrading for 1000 Credits!");

    (void)garage_buy_item(van, credits, C::defense, 0U);
    for (int level = 2; level <= 5; ++level) {
        const int before = credits;
        (void)garage_upgrade_slot(van, credits, S::back);
        CHECK(before - credits == 1500);
    }

    int before = credits;
    outcome = garage_buy_item(van, credits, C::special, 0U);
    CHECK(before - credits == 3300);
    CHECK(text(outcome) ==
          "Ram-Booster,  more collision damage for your opponents! "
          "(3300 Credits)");
    // Active armor shares the filled special slot.
    before = credits;
    CHECK(!garage_buy_item(van, credits, C::special, 1U).changed);
    CHECK(credits == before);
    // A Buy-mode click on the filled special slot only writes the line.
    outcome = garage_upgrade_slot(van, credits, S::special);
    CHECK(!outcome.changed);
    CHECK(!outcome.not_enough_money);
    CHECK(text(outcome) == "No upgrades possible!");
    CHECK(credits == before);
    // Nitro goes to the extra slot; the line names the next price.
    outcome = garage_buy_item(van, credits, C::special, 3U);
    CHECK(before - credits == 2000);
    CHECK(text(outcome) ==
          "Nitro, gives you some extra acceleration! (2500 Credits)");
    constexpr std::array<int, 4U> nitro{2500, 3000, 3500, 4000};
    for (const int price : nitro) {
        before = credits;
        (void)garage_upgrade_slot(van, credits, S::extra);
        CHECK(before - credits == price);
    }
    // A full Nitro cell reads as maximum (RVA 0x4a580); nothing is charged.
    before = credits;
    outcome = garage_buy_item(van, credits, C::special, 3U);
    CHECK(!outcome.changed && credits == before);
    CHECK(text(outcome) == "No more upgrades available!");
}

// Every level of a weapon or mine costs its first price (RVA 0x4f080 and
// 0x4f1b0), and a full cell keeps its description.
void test_flat_ladders() {
    constexpr std::array<int, 9U> weapons{750,  1200, 1000, 1100, 1200,
                                          3000, 3500, 4000, 3500};
    constexpr std::array<int, 5U> mines{1500, 1200, 1200, 2500, 3500};
    const auto check = [](C category, std::size_t cell, int price) {
        for (std::uint8_t model = 0U; model < 8U; ++model) {
            if (!mcr::app::garage_item_available(model, category, cell))
                continue;
            auto loadout = car(model);
            int credits = 100000;
            for (int level = 1; level <= 5; ++level) {
                (void)garage_buy_item(loadout, credits, category, cell);
                CHECK(credits == 100000 - level * price);
            }
            const auto full =
                garage_buy_item(loadout, credits, category, cell);
            CHECK(!full.changed && credits == 100000 - 5 * price);
            CHECK(text(full).find("(" + std::to_string(price) + " Credits)") !=
                  std::string::npos);
        }
    };
    for (std::size_t cell = 0U; cell < weapons.size(); ++cell)
        check(C::weapons, cell, weapons[cell]);
    for (std::size_t cell = 0U; cell < mines.size(); ++cell)
        check(C::defense, cell, mines[cell]);
}

void test_sales() {
    auto van = car(4U);
    int credits = 100000;
    for (const std::size_t cell : {1U, 2U})
        (void)garage_buy_item(van, credits, C::weapons, cell);
    (void)garage_buy_item(van, credits, C::defense, 0U);
    (void)garage_buy_item(van, credits, C::special, 0U);
    (void)garage_buy_item(van, credits, C::special, 3U);
    struct Sale {
        S slot;
        int refund;
    };
    for (const auto sale : {Sale{S::front1, 600}, Sale{S::front2, 500},
                            Sale{S::back, 750}, Sale{S::special, 1650},
                            Sale{S::extra, 1000}}) {
        const int before = credits;
        const auto outcome = garage_sell_slot(van, credits, sale.slot);
        CHECK(credits - before == sale.refund);
        CHECK(garage_slot_level(van, sale.slot) == 0U);
        CHECK(text(outcome).empty());
    }
    for (const auto slot : {S::front1, S::motor, S::tires}) {
        const int before = credits;
        const auto outcome = garage_sell_slot(van, credits, slot);
        CHECK(!outcome.changed && !outcome.line && credits == before);
    }
}

void test_swaps() {
    auto van = car(4U);
    int credits = 100000;
    for (const std::size_t cell : {0U, 1U, 2U})
        (void)garage_buy_item(van, credits, C::weapons, cell);
    CHECK(text(garage_swap_front(van, 0U)) == "Swap weapons!");
    CHECK(van.front[0U].cell == 1U && van.front[1U].cell == 0U);
    (void)garage_swap_front(van, 1U);
    CHECK(van.front[1U].cell == 2U && van.front[2U].cell == 0U);
    // Two-slot cars exchange the same first pair (RVA 0x48e8c).
    auto streetcruiser = car(2U);
    (void)garage_buy_item(streetcruiser, credits, C::weapons, 1U);
    (void)garage_buy_item(streetcruiser, credits, C::weapons, 2U);
    CHECK(garage_swap_front(streetcruiser, 0U).changed);
    CHECK(streetcruiser.front[0U].cell == 2U &&
          streetcruiser.front[1U].cell == 1U);
    CHECK(!garage_swap_front(streetcruiser, 1U).changed);
    auto micro = car(0U);
    CHECK(!garage_swap_front(micro, 0U).changed);
    CHECK(!garage_upgrade_slot(micro, credits, S::front2).changed);
}

void test_not_enough_money() {
    auto micro = car(0U);
    int credits = 200;
    for (const auto slot : {S::motor, S::armor, S::tires}) {
        const auto outcome = garage_upgrade_slot(micro, credits, slot);
        CHECK(outcome.not_enough_money && !outcome.changed);
    }
    const auto outcome = garage_buy_item(micro, credits, C::weapons, 0U);
    CHECK(outcome.not_enough_money);
    CHECK(text(outcome) ==
          "Laser, cheap weapon with big hit zone! (750 Credits)");
    CHECK(credits == 200);
}

void test_trade_in_value() {
    // RVA 0x2460; the values are also captured "Old car" rows.
    CHECK(garage_trade_in_value(car(0U)) == 7350);
    auto small = car(1U);
    int credits = 100000;
    (void)garage_buy_item(small, credits, C::weapons, 0U);
    CHECK(garage_trade_in_value(small) == 7875);
    auto stallion = car(7U);
    stallion.motor = stallion.armor = stallion.tires = 0U;
    (void)garage_upgrade_slot(stallion, credits, S::motor);
    (void)garage_upgrade_slot(stallion, credits, S::armor);
    (void)garage_upgrade_slot(stallion, credits, S::tires);
    (void)garage_buy_item(stallion, credits, C::weapons, 4U);
    (void)garage_buy_item(stallion, credits, C::weapons, 8U);
    CHECK(garage_money_spent(stallion) == 5000 + 2000 + 2500 + 1200 + 3500);
    CHECK(garage_trade_in_value(stallion) == 55100);
}

void test_item_animation() {
    using mcr::app::garage_animated_control;
    CHECK(garage_animated_control(81, 106) == std::size_t{0});
    CHECK(garage_animated_control(22, 378) ==
          mcr::app::garage_first_list_control);
    CHECK(!garage_animated_control(571, 440));  // Ok draws no bank
    mcr::app::GarageAnimation animation;
    // On entry Ok holds the focus: time passes, nothing moves.
    CHECK(!animation.advance(std::nullopt, 100U));
    CHECK(animation.advance(std::size_t{12}, 103U));
    CHECK(animation.frames[12] == 3U);
    CHECK(!animation.advance(std::size_t{12}, 103U));  // same tick
    // Another control takes the focus; the first keeps its frame.
    CHECK(animation.advance(std::size_t{13}, 108U));
    CHECK(animation.frames[12] == 3U && animation.frames[13] == 5U);
    CHECK(animation.advance(std::size_t{1}, 110U));
    CHECK(animation.advance(std::size_t{2}, 111U));
    CHECK(animation.advance(std::size_t{0}, 115U));
    animation.swap_front(1U);
    CHECK(animation.frames[0] == 4U && animation.frames[1] == 0U &&
          animation.frames[2] == 0U);
}

void test_parse_garage_frames() {
    using mcr::app::parse_garage_frames;
    const auto frames = parse_garage_frames("0:4,6:31,20:7,21:9");
    CHECK(frames[0] == 4U && frames[6] == 31U && frames[20] == 7U &&
          frames[1] == 0U);
    CHECK(parse_garage_frames("") == mcr::app::GarageFrames{});
    const auto partial = parse_garage_frames("2:3,bad,4:5");
    CHECK(partial[2] == 3U && partial[4] == 0U);
}

}  // namespace

int main() {
    test_parse_garage_frames();
    test_item_animation();
    test_hover_slot_lines();
    test_slots_per_model();
    test_jumpjet_levels();
    test_part_ladders();
    test_items_install_upgrade_and_limits();
    test_sales();
    test_swaps();
    test_not_enough_money();
    test_flat_ladders();
    test_trade_in_value();
    return g_failures == 0 ? 0 : 1;
}
