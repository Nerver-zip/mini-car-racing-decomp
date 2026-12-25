#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// The World Tour as data: its leagues, their worlds, and for each world the
// race, the opponents, what has to be done and what it pays. The rules in
// campaign.hpp know none of them by name, so a new league is a new entry here.
namespace mcr::app::world_tour {

// What completes a world.
struct Objective {
    enum class Kind : std::uint8_t {
        finish, // drive every lap, in any place
        place,  // finish in one of the first `places`
    };
    Kind kind{Kind::finish};
    std::uint8_t places{};
    bool operator==(const Objective &) const = default;
};

// Seven computer drivers. The original's own rules choose each one's car and
// spend the budget on it, so the same numbers always give the same opponents,
// whatever the player drives.
struct Opponents {
    std::uint8_t first_driver{}; // the first of seven in the original's list of 64
    std::int32_t budget{};       // for a car and its equipment, on average
    std::uint8_t spread{};       // percent more for the first driver, less for the last
    std::uint32_t seed{};
    bool operator==(const Opponents &) const = default;
};

struct Rewards {
    std::int32_t first_completion{};  // once, on top of what the race earned
    std::uint8_t replay_percent{25};  // of what the race earned, every time after
    std::int32_t replay_bonus{};      // on top of that, so that every replay pays something
    bool operator==(const Rewards &) const = default;
};

// A place on a picture of the asset package, in 640x480 pixels.
struct MapPoint {
    float x{}, y{};
};

struct World {
    // Written into saves. Never change it or give it to another world.
    std::string id;
    std::string name;
    std::uint8_t course{}; // 0..34 are the original's Leagues A to G, then five on the Moon
    std::uint8_t laps{4};
    // Raise it when the same course and laps are no longer the same race, for
    // example with other opponents. Records of the race before stay apart.
    std::uint8_t revision{1};
    Opponents opponents;
    Objective objective;
    Rewards rewards;
    // Its sign on the picture of the league. The asset package has five for
    // each of its leagues; anything beyond them needs a place here.
    std::optional<MapPoint> sign;

    // Two races with the same configuration can be compared.
    [[nodiscard]] std::string configuration() const;
};

struct League {
    std::string id; // written into saves, like that of a world
    std::string name;
    std::string label; // the short text on its sign
    std::int32_t completion_reward{};
    std::uint8_t picture{};        // the landscape in the asset package, 0 to 7
    std::optional<MapPoint> sign;  // on the Earth, when the package has none for it
    std::vector<World> worlds;     // in the order in which they open
};

struct Content {
    std::int32_t starting_money{};
    std::vector<League> leagues; // in the order in which they open
};

// A world by its place in a Content. Only for the running game: a save uses
// the id.
struct WorldRef {
    std::uint8_t league{};
    std::uint8_t world{};
    bool operator==(const WorldRef &) const = default;
};

// More would not fit into the menus.
inline constexpr std::size_t league_limit = 16;
inline constexpr std::size_t world_limit = 12;

// The campaign that the game ships.
[[nodiscard]] const Content &content();

// Everything that is wrong with a definition, in words. Empty for a good one.
[[nodiscard]] std::vector<std::string> problems(const Content &content);

[[nodiscard]] std::size_t world_count(const Content &content) noexcept;
[[nodiscard]] const World *find(const Content &content, WorldRef ref) noexcept;

// "Finish in the top 3"
[[nodiscard]] std::string objective_text(const Objective &objective);
// The same in a word, for the sign of a world: "Top 3".
[[nodiscard]] std::string objective_label(const Objective &objective);

} // namespace mcr::app::world_tour
