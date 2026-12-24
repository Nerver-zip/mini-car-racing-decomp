#include "mcr/launcher/trust.hpp"

#include "json.hpp"

#include "mcr/core/semver.hpp"
#include "mcr/core/sha256.hpp"

extern "C" {
#include "monocypher-ed25519.h"
}

#include <algorithm>
#include <cstdio>
#include <set>

namespace mcr::launcher {
namespace {

[[noreturn]] void refuse(const std::string &detail) {
    throw LauncherError(LauncherError::Kind::untrusted,
                        "The update information could not be verified, so nothing was changed.",
                        detail);
}

std::span<const std::byte> bytes_of(std::string_view text) {
    return std::as_bytes(std::span(text.data(), text.size()));
}

constexpr std::string_view base64_digits =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string to_base64(std::span<const std::uint8_t> data) {
    std::string out;
    for (std::size_t i = 0; i < data.size(); i += 3) {
        const auto n = std::min<std::size_t>(3, data.size() - i);
        std::uint32_t word = std::uint32_t{data[i]} << 16U;
        if (n > 1)
            word |= std::uint32_t{data[i + 1]} << 8U;
        if (n > 2)
            word |= data[i + 2];
        for (std::size_t k = 0; k < 4; ++k)
            out += k <= n ? base64_digits[(word >> (18U - 6U * k)) & 63U] : '=';
    }
    return out;
}

// Strict: one encoding per value, so nothing can be hidden in a variant.
std::vector<std::uint8_t> from_base64(std::string_view text) {
    if (text.size() % 4 != 0)
        throw std::runtime_error("invalid base64 length");
    std::vector<std::uint8_t> out;
    out.reserve(text.size() / 4 * 3);
    for (std::size_t i = 0; i < text.size(); i += 4) {
        std::uint32_t word = 0;
        std::size_t padding = 0;
        for (std::size_t k = 0; k < 4; ++k) {
            const char c = text[i + k];
            const auto digit = base64_digits.find(c);
            if (c == '=' && i + 4 == text.size() && k >= 2) {
                ++padding;
                word <<= 6U;
            } else if (digit == std::string_view::npos || padding) {
                throw std::runtime_error("invalid base64");
            } else {
                word = word << 6U | static_cast<std::uint32_t>(digit);
            }
        }
        for (std::size_t k = 0; k + padding < 3; ++k)
            out.push_back(static_cast<std::uint8_t>(word >> (16U - 8U * k)));
    }
    if (to_base64(out) != text)
        throw std::runtime_error("non-canonical base64");
    return out;
}

std::string as_hex(const PublicKey &key) { return to_hex(std::as_bytes(std::span(key))); }

PublicKey key_from_hex(std::string_view text) {
    PublicKey key{};
    if (text.size() != 64)
        throw std::runtime_error("invalid key");
    for (std::size_t i = 0; i < key.size(); ++i) {
        unsigned value = 0;
        for (const char c : text.substr(i * 2, 2)) {
            const auto digit = std::string_view("0123456789abcdef").find(c);
            if (digit == std::string_view::npos)
                throw std::runtime_error("invalid key");
            value = value << 4U | static_cast<unsigned>(digit);
        }
        key[i] = static_cast<std::uint8_t>(value);
    }
    return key;
}

// DSSE pre-authentication encoding: the type cannot be swapped, and a
// signature over one kind of document never verifies as another.
std::string signed_bytes(const Envelope &envelope) {
    return "DSSEv1 " + std::to_string(envelope.type.size()) + ' ' + envelope.type + ' ' +
           std::to_string(envelope.payload.size()) + ' ' + envelope.payload;
}

template <typename F> auto document(const char *what, F parse) {
    try {
        return parse();
    } catch (const LauncherError &) {
        throw;
    } catch (const std::exception &error) {
        refuse(std::string(what) + ": " + error.what());
    }
}

Seconds time_field(const Json &json, const char *key) {
    const auto time = parse_time(field<std::string>(json, key));
    if (!time)
        throw std::runtime_error(std::string("field \"") + key + "\" is not a time");
    return *time;
}

} // namespace

std::optional<Seconds> parse_time(std::string_view text) {
    if (text.size() != 20 || text[4] != '-' || text[7] != '-' || text[10] != 'T' ||
        text[13] != ':' || text[16] != ':' || text[19] != 'Z')
        return std::nullopt;
    const auto number = [&](std::size_t at, std::size_t count) {
        int value = 0;
        for (const char c : text.substr(at, count)) {
            if (c < '0' || c > '9')
                return -1;
            value = value * 10 + (c - '0');
        }
        return value;
    };
    const int year = number(0, 4), month = number(5, 2), day = number(8, 2);
    const int hour = number(11, 2), minute = number(14, 2), second = number(17, 2);
    if (year < 0 || month < 0 || day < 0 || hour < 0 || hour > 23 || minute < 0 || minute > 59 ||
        second < 0 || second > 59)
        return std::nullopt;
    const std::chrono::year_month_day date{std::chrono::year(year),
                                           std::chrono::month(static_cast<unsigned>(month)),
                                           std::chrono::day(static_cast<unsigned>(day))};
    if (!date.ok())
        return std::nullopt;
    return Seconds(std::chrono::sys_days(date)) + std::chrono::hours(hour) +
           std::chrono::minutes(minute) + std::chrono::seconds(second);
}

std::string format_time(Seconds time) {
    const auto day = std::chrono::floor<std::chrono::days>(time);
    const std::chrono::year_month_day date(day);
    const std::chrono::hh_mm_ss clock(time - day);
    char text[48];
    std::snprintf(text, sizeof text, "%04d-%02u-%02uT%02d:%02d:%02dZ",
                  static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
                  static_cast<unsigned>(date.day()), static_cast<int>(clock.hours().count()),
                  static_cast<int>(clock.minutes().count()),
                  static_cast<int>(clock.seconds().count()));
    return text;
}

PublicKey public_key(const PrivateKey &key) {
    auto seed = key; // the library wipes its argument
    std::array<std::uint8_t, 64> secret;
    PublicKey result;
    crypto_ed25519_key_pair(secret.data(), result.data(), seed.data());
    crypto_wipe(secret.data(), secret.size());
    return result;
}

std::string key_id(const PublicKey &key) {
    return sha256_hex(std::as_bytes(std::span(key))).substr(0, 16);
}

Envelope parse_envelope(std::string_view text) {
    return document("envelope", [&] {
        const auto json = parse_json(text);
        Envelope result;
        result.type = field<std::string>(json, "type");
        const auto payload = from_base64(field<std::string>(json, "payload"));
        result.payload.assign(payload.begin(), payload.end());
        const auto signatures = field<Json>(json, "signatures");
        if (!signatures.is_array() || signatures.size() > 16)
            throw std::runtime_error("invalid signature list");
        for (const auto &entry : signatures)
            result.signatures.push_back(
                {field<std::string>(entry, "key"), from_base64(field<std::string>(entry, "sig"))});
        return result;
    });
}

std::string format_envelope(const Envelope &envelope) {
    Json signatures = Json::array();
    for (const auto &signature : envelope.signatures)
        signatures.push_back({{"key", signature.key}, {"sig", to_base64(signature.value)}});
    const std::span payload(reinterpret_cast<const std::uint8_t *>(envelope.payload.data()),
                            envelope.payload.size());
    return Json{{"type", envelope.type},
                {"payload", to_base64(payload)},
                {"signatures", std::move(signatures)}}
               .dump(1) +
           '\n';
}

void sign(Envelope &envelope, const PrivateKey &key) {
    auto seed = key;
    std::array<std::uint8_t, 64> secret;
    PublicKey published;
    crypto_ed25519_key_pair(secret.data(), published.data(), seed.data());
    const auto message = signed_bytes(envelope);
    std::vector<std::uint8_t> value(64);
    crypto_ed25519_sign(value.data(), secret.data(),
                        reinterpret_cast<const std::uint8_t *>(message.data()), message.size());
    crypto_wipe(secret.data(), secret.size());
    const auto id = key_id(published);
    std::erase_if(envelope.signatures, [&](const auto &existing) { return existing.key == id; });
    envelope.signatures.push_back({id, std::move(value)});
}

Root parse_root(std::string_view payload) {
    return document("root", [&] {
        const auto json = parse_json(payload);
        Root root;
        root.version = field<std::uint32_t>(json, "version");
        const auto purpose = field<std::string>(json, "purpose");
        if (root.version == 0 || (purpose != "production" && purpose != "fixture"))
            throw std::runtime_error("invalid version or purpose");
        root.fixture = purpose == "fixture";
        root.expires = time_field(json, "expires");
        for (const auto &text : field<Json>(json, "keys")) {
            const auto key = key_from_hex(text.get<std::string>());
            root.keys.emplace(key_id(key), key);
        }
        const auto role = [&](const char *key) {
            const auto entry = field<Json>(field<Json>(json, "roles"), key);
            Root::Role result;
            result.threshold = field<std::uint32_t>(entry, "threshold");
            for (const auto &id : field<Json>(entry, "keys")) {
                const auto value = id.get<std::string>();
                if (!root.keys.contains(value) ||
                    std::ranges::find(result.keys, value) != result.keys.end())
                    throw std::runtime_error("role names an unknown or repeated key");
                result.keys.push_back(value);
            }
            if (result.threshold == 0 || result.threshold > result.keys.size())
                throw std::runtime_error("impossible signature threshold");
            return result;
        };
        root.root = role("root");
        root.feed = role("feed");
        return root;
    });
}

std::string format_root(const Root &root) {
    Json keys = Json::array();
    for (const auto &[id, key] : root.keys)
        keys.push_back(as_hex(key));
    const auto role = [](const Root::Role &value) {
        return Json{{"keys", value.keys}, {"threshold", value.threshold}};
    };
    return Json{{"version", root.version},
                {"purpose", root.fixture ? "fixture" : "production"},
                {"expires", format_time(root.expires)},
                {"keys", std::move(keys)},
                {"roles", {{"root", role(root.root)}, {"feed", role(root.feed)}}}}
        .dump(1);
}

bool verify(const Envelope &envelope, const Root &root, const Root::Role &role) {
    const auto message = signed_bytes(envelope);
    std::set<std::string> valid;
    for (const auto &signature : envelope.signatures) {
        const auto key = root.keys.find(signature.key);
        if (key == root.keys.end() ||
            std::ranges::find(role.keys, signature.key) == role.keys.end())
            continue;
        if (signature.value.size() == 64 &&
            crypto_ed25519_check(signature.value.data(), key->second.data(),
                                 reinterpret_cast<const std::uint8_t *>(message.data()),
                                 message.size()) == 0)
            valid.insert(signature.key);
    }
    return valid.size() >= role.threshold;
}

Root load_root(const Envelope &envelope, bool allow_fixture) {
    if (envelope.type != "root")
        refuse("not a root document");
    auto root = parse_root(envelope.payload);
    if (root.fixture && !allow_fixture)
        refuse("fixture keys in a production launcher");
    if (!verify(envelope, root, root.root))
        refuse("the root is not signed by its own keys");
    return root;
}

Root next_root(const Root &current, const Envelope &envelope) {
    if (envelope.type != "root")
        refuse("not a root document");
    auto root = parse_root(envelope.payload);
    if (root.version != current.version + 1)
        refuse("the root version does not follow");
    if (root.fixture != current.fixture)
        refuse("the root changed its purpose");
    if (!verify(envelope, current, current.root))
        refuse("the new root is not signed by the old");
    if (!verify(envelope, root, root.root))
        refuse("the new root is not signed by its own keys");
    return root;
}

std::string_view name(Channel channel) noexcept {
    return channel == Channel::stable ? "stable" : "experimental";
}

std::optional<Channel> parse_channel(std::string_view text) noexcept {
    if (text == "stable")
        return Channel::stable;
    if (text == "experimental")
        return Channel::experimental;
    return std::nullopt;
}

bool valid_notes_url(std::string_view url) {
    constexpr std::string_view scheme = "https://";
    if (url.empty())
        return true;
    if (url.size() > 2048 || !url.starts_with(scheme) || url.size() == scheme.size() ||
        url[scheme.size()] == '/')
        return false;
    for (const char c : url) {
        const auto byte = static_cast<unsigned char>(c);
        // Printable ASCII without spaces, quotes or angle brackets: the
        // address reaches a shell-free URL opener, but stays unambiguous.
        if (byte <= 0x20 || byte >= 0x7f || c == '"' || c == '<' || c == '>' || c == '\\')
            return false;
    }
    return true;
}

namespace {

Release parse_release(const Json &entry, bool assets) {
    Release release;
    const auto kind = field<std::string>(entry, "component");
    const auto component = parse_component(kind);
    const auto first = parse_channel(field<std::string>(entry, "channel"));
    if (!first || (assets ? kind != name(Component::assets) : !component))
        throw std::runtime_error("unknown component or channel");
    release.channel = *first;
    release.version = field<std::string>(entry, "version");
    release.url = field<std::string>(entry, "url");
    release.size = field<std::uint64_t>(entry, "size");
    release.sha256 = field<std::string>(entry, "sha256");
    release.installed_size = field<std::uint64_t>(entry, "installed_size");
    release.date = field<std::string>(entry, "date");
    release.notes = field_or<std::string>(entry, "notes", "");
    release.notes_url = field_or<std::string>(entry, "notes_url", "");
    release.revoked = field_or<std::string>(entry, "revoked", "");
    if (assets) {
        release.component = Component::assets;
        release.asset = asset_field(entry);
        release.title = field<std::string>(entry, "title");
        release.target = "any";
        release.min_launcher = "0.0.0";
    } else {
        release.component = *component;
        release.target = field<std::string>(entry, "target");
        release.min_launcher = field<std::string>(entry, "min_launcher");
        release.profile_schema =
            static_cast<int>(field_or<std::uint32_t>(entry, "profile_schema", 1));
        release.lan_rules = field_or<std::uint32_t>(entry, "lan_rules", 0);
        release.lan_protocol = field_or<std::uint32_t>(entry, "lan_protocol", 0);
        release.features = feature_keys(entry);
    }
    if (!valid_notes_url(release.notes_url))
        throw std::runtime_error("invalid release notes address for " + release.version);
    if (!SemVer::parse(release.version) || !SemVer::parse(release.min_launcher) ||
        release.sha256.size() != 64 || release.size == 0 || release.size > max_package_size ||
        release.notes.size() > 20000 || release.title.size() > 100)
        throw std::runtime_error("invalid release " + release.version);
    return release;
}

} // namespace

Feed parse_feed(std::string_view payload) {
    return document("feed", [&] {
        const auto json = parse_json(payload);
        Feed feed;
        const auto channel = parse_channel(field<std::string>(json, "channel"));
        if (field<std::uint32_t>(json, "format") != 1 || !channel)
            throw std::runtime_error("unsupported format or channel");
        feed.channel = *channel;
        feed.version = field<std::uint64_t>(json, "version");
        feed.generated = time_field(json, "generated");
        feed.expires = time_field(json, "expires");
        const auto read = [&](const char *key, bool assets, std::vector<Release> &into) {
            const auto entries = field<Json>(json, key);
            if (!entries.is_array() || entries.size() > 1000)
                throw std::runtime_error("invalid release list");
            std::set<std::string> seen;
            for (const auto &entry : entries) {
                auto release = parse_release(entry, assets);
                if (feed.channel == Channel::stable && release.channel != Channel::stable)
                    throw std::runtime_error("invalid release " + release.version);
                // A version names one artifact for ever.
                if (!seen.insert(std::string(name(release.component)) + ' ' + release.asset.name +
                                 ' ' + release.version + ' ' + release.target)
                         .second)
                    throw std::runtime_error("release listed twice: " + release.version);
                into.push_back(std::move(release));
            }
        };
        read("releases", false, feed.releases);
        if (json.contains("assets"))
            read("assets", true, feed.assets);
        return feed;
    });
}

namespace {

Json release_json(const Release &release) {
    Json entry{{"component", name(release.component)},
               {"version", release.version},
               {"channel", name(release.channel)},
               {"url", release.url},
               {"size", release.size},
               {"sha256", release.sha256},
               {"installed_size", release.installed_size},
               {"date", release.date},
               {"notes", release.notes}};
    if (!release.notes_url.empty())
        entry["notes_url"] = release.notes_url;
    if (!release.revoked.empty())
        entry["revoked"] = release.revoked;
    if (release.component == Component::assets) {
        entry["name"] = release.asset.name;
        entry["layout"] = release.asset.layout;
        entry["title"] = release.title;
        return entry;
    }
    entry["target"] = release.target;
    entry["min_launcher"] = release.min_launcher;
    if (release.component == Component::game) {
        entry["profile_schema"] = release.profile_schema;
        entry["lan_rules"] = release.lan_rules;
        entry["lan_protocol"] = release.lan_protocol;
        if (!release.features.empty())
            entry["features"] = release.features;
    }
    return entry;
}

} // namespace

std::string format_feed(const Feed &feed) {
    Json releases = Json::array(), assets = Json::array();
    for (const auto &release : feed.releases)
        releases.push_back(release_json(release));
    for (const auto &release : feed.assets)
        assets.push_back(release_json(release));
    Json json{{"format", 1},
              {"channel", name(feed.channel)},
              {"version", feed.version},
              {"generated", format_time(feed.generated)},
              {"expires", format_time(feed.expires)},
              {"releases", std::move(releases)}};
    if (!assets.empty())
        json["assets"] = std::move(assets);
    return json.dump(1);
}

FeedCheck check_feed(const Envelope &envelope, const Root &root, Channel channel,
                     const FeedMark &seen, Seconds now) {
    if (envelope.type != "feed")
        refuse("not a feed document");
    if (!verify(envelope, root, root.feed))
        refuse("the feed is not signed by a trusted key");
    FeedCheck result;
    result.feed = parse_feed(envelope.payload);
    result.mark = {result.feed.version, sha256_hex(bytes_of(envelope.payload))};
    if (result.feed.channel != channel)
        refuse("the feed belongs to another channel");
    if (result.feed.version < seen.version)
        refuse("the feed is older than one already accepted");
    if (result.feed.version == seen.version && !seen.sha256.empty() &&
        seen.sha256 != result.mark.sha256)
        refuse("two different feeds carry the same version");
    result.expired = now >= result.feed.expires || now >= root.expires;
    return result;
}

} // namespace mcr::launcher
