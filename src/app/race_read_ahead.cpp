#include "mcr/app/race_read_ahead.hpp"

#include "mcr/app/frontend_tour.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/app/world_tour/opponents.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/hd/art_file.hpp"
#include "mcr/simulation/championship.hpp"

#include <array>
#include <exception>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <utility>

namespace mcr::app {
namespace {

constexpr std::size_t effects = 357;
// Lap and place, their digits, and the strip with health and equipment.
constexpr std::array<std::size_t, 8> display{198, 199, 218, 219, 227, 228, 229, 230};

void add_car(std::vector<std::size_t> &to, std::size_t model, std::size_t paint) {
    if (const auto id = formats::asphalt_duell_vehicle_model_resource_id(model, paint))
        to.push_back(*id);
}

} // namespace

std::optional<std::vector<std::size_t>> next_race_pictures(const FrontendNavigationState &state,
                                                           const RaceSession &races) {
    std::vector<std::size_t> found;
    if (state.screen == FrontendScreen::tour_map || state.screen == FrontendScreen::tour_league) {
        const auto *campaign = frontend_campaign(state);
        if (!campaign) return std::nullopt;
        // Continue on the map leads to the next world.
        const auto ahead = state.screen == FrontendScreen::tour_map
                               ? next(*state.tour.content, *campaign)
                               : std::nullopt;
        const auto *world = ahead ? find(*state.tour.content, *ahead) : frontend_tour_world(state);
        if (!world) return std::nullopt;
        found = {world->course, effects};
        add_car(found, state.loadout.model, campaign->paint);
        for (const auto &cpu : world_tour::make_opponents(world->opponents, campaign->paint))
            found.push_back(cpu.vehicle_resource_id);
    } else if (state.screen == FrontendScreen::championship_menu && races.championship()) {
        const auto &game = *races.championship();
        found = {game.course(), effects};
        for (std::size_t i = 0; i < game.participants.size(); ++i) {
            const auto &row = game.participants[i];
            add_car(found, i == 0 ? state.loadout.model : row.car.model, row.paint);
        }
    } else {
        return std::nullopt;
    }
    found.insert(found.end(), display.begin(), display.end());
    return found;
}

RaceReadAhead::RaceReadAhead(EnhancedGraphics graphics) : graphics_(std::move(graphics)) {
    if (graphics_.art && !graphics_.cache.empty()) worker_ = std::thread([this] { work(); });
}

RaceReadAhead::~RaceReadAhead() {
    {
        const std::scoped_lock lock(lock_);
        end_ = true;
        ++request_;
    }
    changed_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void RaceReadAhead::want(std::vector<std::size_t> resources) {
    if (!worker_.joinable()) return;
    {
        const std::scoped_lock lock(lock_);
        if (resources == wanted_) return;
        wanted_ = std::move(resources);
        ++request_;
        progress_ = {0, 0, wanted_.empty()};
    }
    changed_.notify_all();
}

RaceReadAhead::Progress RaceReadAhead::progress() const {
    const std::scoped_lock lock(lock_);
    return progress_;
}

bool RaceReadAhead::current(std::uint64_t request) const {
    const std::scoped_lock lock(lock_);
    return request == request_;
}

void RaceReadAhead::work() {
    std::uint64_t done = 0;
    for (;;) {
        std::vector<std::size_t> resources;
        {
            std::unique_lock lock(lock_);
            changed_.wait(lock, [&] { return end_ || request_ != done; });
            if (end_) return;
            done = request_;
            resources = wanted_;
        }
        // Whatever goes wrong here, the race reads the file itself and says so.
        for (const auto resource : resources) try {
                if (!current(done)) break;
                read(resource, done);
            } catch (const std::exception &) {
            }
        const std::scoped_lock lock(lock_);
        if (request_ == done) progress_.idle = true;
    }
}

void RaceReadAhead::read(std::size_t resource, std::uint64_t request) {
    // The race also takes pictures of the other size when there are no others.
    for (const auto scale : {graphics_.scale, 2U, 4U}) {
        const auto path = hd::art_file_path(
            graphics_.cache, {static_cast<std::uint32_t>(resource), scale, {}, graphics_.recipe});
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error)) continue;
        std::ifstream file(path, std::ios::binary);
        std::vector<char> piece(1U << 20U);
        while (file && current(request)) {
            file.read(piece.data(), static_cast<std::streamsize>(piece.size()));
            const std::scoped_lock lock(lock_);
            if (request_ == request) progress_.bytes += static_cast<std::uint64_t>(file.gcount());
        }
        const std::scoped_lock lock(lock_);
        if (request_ == request) ++progress_.files;
        return;
    }
}

} // namespace mcr::app
