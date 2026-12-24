#pragma once

// Authenticated release metadata, a small subset of The Update Framework.
// formats/LAUNCHER-FEED.md describes the documents and the threat model.

#include "mcr/launcher/package.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::launcher {

using Seconds = std::chrono::sys_seconds;
[[nodiscard]] std::optional<Seconds> parse_time(std::string_view iso8601); // 2027-01-31T00:00:00Z
[[nodiscard]] std::string format_time(Seconds time);

using PublicKey = std::array<std::uint8_t, 32>;
// The private half as a 32-byte seed. Producer and tests only: no player
// program contains or reads one.
using PrivateKey = std::array<std::uint8_t, 32>;
[[nodiscard]] PublicKey public_key(const PrivateKey &key);
[[nodiscard]] std::string key_id(const PublicKey &key); // hash of the key

// One signed document as published.
struct Envelope {
    struct Signature {
        std::string key;
        std::vector<std::uint8_t> value;
    };
    std::string type;    // "root" or "feed"; covered by the signature
    std::string payload; // exact signed bytes, JSON
    std::vector<Signature> signatures;
};
[[nodiscard]] Envelope parse_envelope(std::string_view text);
[[nodiscard]] std::string format_envelope(const Envelope &envelope);
void sign(Envelope &envelope, const PrivateKey &key);

// Which keys may sign what. Every client carries one root; a newer root must
// be signed by the previous root's keys and by its own.
struct Root {
    struct Role {
        std::vector<std::string> keys;
        std::uint32_t threshold{1};
    };
    std::uint32_t version{};
    // Fixture roots are refused unless the launcher was built for tests.
    bool fixture{};
    Seconds expires{};
    std::map<std::string, PublicKey> keys; // by key_id
    Role root, feed;
};
[[nodiscard]] Root parse_root(std::string_view payload);
[[nodiscard]] std::string format_root(const Root &root);

// Distinct valid signatures of the role's keys reach its threshold.
[[nodiscard]] bool verify(const Envelope &envelope, const Root &root, const Root::Role &role);
// The root a client was built with: signed by its own keys.
[[nodiscard]] Root load_root(const Envelope &envelope, bool allow_fixture);
// Accept version N+1 only, signed under both versions.
[[nodiscard]] Root next_root(const Root &current, const Envelope &envelope);

enum class Channel : std::uint8_t { stable, experimental };
[[nodiscard]] std::string_view name(Channel channel) noexcept;
[[nodiscard]] std::optional<Channel> parse_channel(std::string_view text) noexcept;

struct Release {
    Component component{};
    std::string version;
    std::string target;
    Channel channel{}; // where it was released first
    std::string url;   // relative to the feed, or absolute
    std::uint64_t size{};
    std::string sha256;
    std::uint64_t installed_size{};
    std::string min_launcher; // SemVer
    int profile_schema{1};
    std::uint32_t lan_rules{}, lan_protocol{};
    std::string date; // YYYY-MM-DD
    std::string notes;
    // The release page with the full notes: https only, or empty. Signed
    // with the feed; launchers before 0.4.0 ignore it.
    std::string notes_url;
    std::string revoked; // reason, or empty
    std::vector<std::string> features; // of a game: also names the asset packages it reads
    app::AssetNeed asset;              // of an asset package, like its title
    std::string title;
};

struct Feed {
    Channel channel{};
    std::uint64_t version{}; // grows with every publication
    Seconds generated{}, expires{};
    std::vector<Release> releases;
    // Asset packages have a list of their own: launchers up to 0.4.0-beta.3
    // ignore it, but would refuse a feed with an unknown component above.
    std::vector<Release> assets;
};
// Empty, or an https:// address of at most 2048 printable characters with a
// host: the only kind the launcher hands to the system browser.
[[nodiscard]] bool valid_notes_url(std::string_view url);
[[nodiscard]] Feed parse_feed(std::string_view payload);
[[nodiscard]] std::string format_feed(const Feed &feed);

// What this client has already accepted, kept to refuse a replay.
struct FeedMark {
    std::uint64_t version{};
    std::string sha256; // of the payload
};

struct FeedCheck {
    Feed feed;
    FeedMark mark;
    bool expired{}; // authentic but stale: nothing new may be installed
};
// Throws LauncherError{untrusted} for a bad signature, another channel, an
// older version than `seen`, or two different documents with one version.
[[nodiscard]] FeedCheck check_feed(const Envelope &envelope, const Root &root, Channel channel,
                                   const FeedMark &seen, Seconds now);

} // namespace mcr::launcher
