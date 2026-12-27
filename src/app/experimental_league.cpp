#include "mcr/app/experimental_league.hpp"

#include "mcr/app/asset_package.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/platform/files.hpp"

#include "nlohmann/json.hpp"

#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>

namespace mcr::app {
namespace {

using Json = nlohmann::ordered_json;
constexpr std::uint64_t text_limit = 4U << 20U;

bool plain(std::string_view text, std::size_t limit) {
    return !text.empty() && text.size() <= limit &&
           std::ranges::all_of(text, [](char c) { return c >= ' ' && c <= '~'; });
}

std::string line(const Json &value, std::size_t limit) {
    auto text = value.get<std::string>();
    if (!plain(text, limit)) throw std::runtime_error("league.json has an unusable text");
    return text;
}

// Names of files inside the package, never paths.
std::filesystem::path file(const std::filesystem::path &package, const std::string &id,
                           const char *extension) {
    auto path = package / (id + extension);
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error))
        throw std::runtime_error(id + extension + " is missing");
    return path;
}

ExperimentalLeague read(const std::filesystem::path &package, const Json &json) {
    ExperimentalLeague league;
    league.name = line(json.at("name"), 24);
    std::set<std::string> ids;
    for (const auto &series : json.at("series")) {
        const auto &tracks = series.at("tracks");
        if (tracks.empty()) throw std::runtime_error("league.json has a series without tracks");
        league.series.push_back({line(series.at("name"), 24), league.tracks.size(), tracks.size()});
        for (const auto &entry : tracks) {
            ExperimentalTrack track;
            track.id = line(entry.at("id"), 32);
            if (!std::ranges::all_of(track.id,
                                     [](char c) {
                                         return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                                                c == '-';
                                     }) ||
                !ids.insert(track.id).second)
                throw std::runtime_error("league.json has an unusable track id");
            track.name = line(entry.at("name"), 24);
            track.note = line(entry.at("note"), 48);
            for (const auto &text : entry.at("about")) track.about.push_back(line(text, 64));
            track.laps = entry.at("laps").get<std::size_t>();
            if (track.laps < 1 || track.laps > 20)
                throw std::runtime_error("league.json has an unusable number of laps");
            for (const auto &seam : entry.value("seams", Json::array())) {
                const auto n = seam.get<std::array<float, 8>>();
                track.seams.push_back({n[0], n[1], n[2], n[3], n[4], {n[5], n[6], n[7]}});
            }
            for (const auto &point : entry.at("route"))
                track.route.emplace_back(point.at(0).get<float>(), point.at(1).get<float>());
            track.course = file(package, track.id, ".course");
            track.picture = file(package, track.id, ".rgb565");
            league.tracks.push_back(std::move(track));
        }
    }
    if (league.tracks.empty() || league.tracks.size() > experimental_track_limit)
        throw std::runtime_error("league.json has the wrong number of tracks");
    if (experimental_blocks(league).empty())
        throw std::runtime_error("league.json has more series than the list can show");
    return league;
}

constexpr int records_schema = 1;

} // namespace

ExperimentalLeague read_experimental_league(const std::filesystem::path &package) {
    const auto text = platform::read_text(package / "league.json", text_limit);
    if (!text) throw std::runtime_error("league.json is missing");
    try {
        return read(package, Json::parse(*text));
    } catch (const Json::exception &error) {
        throw std::runtime_error(std::string("league.json: ") + error.what());
    }
}

void add_experimental_art(ExperimentalLeague &league, const std::filesystem::path &package) {
    for (auto &track : league.tracks) {
        auto path = package / (track.id + ".art");
        std::error_code error;
        if (std::filesystem::is_regular_file(path, error)) track.art = std::move(path);
    }
}

std::shared_ptr<const ExperimentalLeague>
find_experimental_league(const std::filesystem::path &assets, std::string &problem) {
    problem.clear();
    for (const auto &package :
         find_asset_packages(assets, *parse_asset_need(experimental_league_assets))) {
        try {
            auto league = read_experimental_league(package.directory);
            if (const auto large = find_asset_packages(
                    assets, *parse_asset_need(experimental_league_hd_assets));
                !large.empty())
                add_experimental_art(league, large.front().directory);
            return std::make_shared<const ExperimentalLeague>(std::move(league));
        } catch (const std::exception &error) {
            if (problem.empty()) problem = package.version + ": " + error.what();
        }
    }
    return nullptr;
}

std::vector<std::uint16_t> read_experimental_picture(const std::filesystem::path &file) {
    constexpr std::size_t pixels =
        std::size_t{experimental_picture_width} * experimental_picture_height;
    const auto bytes = platform::read_file(file, 2 * pixels);
    if (!bytes || bytes->size() != 2 * pixels) return {};
    std::vector<std::uint16_t> picture(pixels);
    for (std::size_t i = 0; i < pixels; ++i)
        picture[i] =
            static_cast<std::uint16_t>(std::to_integer<unsigned>((*bytes)[2 * i]) |
                                       std::to_integer<unsigned>((*bytes)[2 * i + 1]) << 8U);
    return picture;
}

std::filesystem::path experimental_records_file(const std::filesystem::path &profile) {
    auto path = profile;
    return path.replace_filename("ExperimentalLeague.json");
}

bool ExperimentalRecords::load(const ExperimentalLeague &league,
                               std::vector<ExperimentalRecord> &records) {
    records.assign(league.tracks.size(), {});
    others_.clear();
    std::error_code error;
    const auto text = platform::read_text(file_, text_limit);
    if (!text) return usable_ = !std::filesystem::exists(file_, error);
    try {
        const auto json = Json::parse(*text);
        if (json.at("schema") != records_schema) return usable_ = false;
        for (const auto &[id, entry] : json.at("records").items()) {
            ExperimentalRecord record;
            const auto ticks = entry.at("ticks").get<std::int64_t>();
            if (ticks <= 0 || ticks > std::numeric_limits<std::int32_t>::max())
                throw std::runtime_error("impossible time");
            record.ticks = static_cast<std::int32_t>(ticks);
            // One byte a letter, as the profile has them; JSON wants UTF-8.
            for (const auto &letter : entry.at("driver"))
                record.driver.push_back(static_cast<char>(letter.get<std::uint8_t>()));
            const auto track =
                std::ranges::find(league.tracks, id, [](const auto &t) { return t.id; });
            if (track == league.tracks.end())
                others_.emplace_back(id, std::move(record));
            else
                records[static_cast<std::size_t>(track - league.tracks.begin())] =
                    std::move(record);
        }
    } catch (const std::exception &) {
        records.assign(league.tracks.size(), {});
        others_.clear();
        return usable_ = false;
    }
    written_ = *text;
    return usable_ = true;
}

void ExperimentalRecords::save(const ExperimentalLeague &league,
                               const std::vector<ExperimentalRecord> &records) {
    if (!usable_) return;
    auto entries = Json::object();
    const auto put = [&](const std::string &id, const ExperimentalRecord &record) {
        if (record.ticks <= 0) return;
        auto driver = Json::array();
        for (const char letter : record.driver) driver.push_back(static_cast<std::uint8_t>(letter));
        entries[id] = {{"ticks", record.ticks}, {"driver", std::move(driver)}};
    };
    for (std::size_t i = 0; i < std::min(records.size(), league.tracks.size()); ++i)
        put(league.tracks[i].id, records[i]);
    for (const auto &[id, record] : others_) put(id, record);
    if (entries.empty() && written_.empty()) return;
    const auto text =
        Json{{"schema", records_schema}, {"records", std::move(entries)}}.dump(1) + "\n";
    if (text == written_) return;
    platform::write_durable(file_, text);
    written_ = text;
}

} // namespace mcr::app
