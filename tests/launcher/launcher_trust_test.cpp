#include "fixtures.hpp"

#include "mcr/core/semver.hpp"
#include "mcr/launcher/version.hpp"

using namespace fixture;
using mcr::older;
using mcr::SemVer;

int main() {
    using Kind = LauncherError::Kind;
    check(format_time(at("2028-02-29T23:59:58Z")) == "2028-02-29T23:59:58Z", "time round trip");
    for (const char *bad : {"2027-02-29T00:00:00Z", "2027-01-01T24:00:00Z", "2027-01-01 00:00:00Z",
                            "2027-01-01T00:00:00+", ""})
        check(!parse_time(bad), std::string("time ") + bad);
    // RFC 8032 test 1: the seed and public key are fixed by the standard.
    const PrivateKey rfc{0x9d, 0x61, 0xb1, 0x9d, 0xef, 0xfd, 0x5a, 0x60, 0xba, 0x84, 0x4a,
                         0xf4, 0x92, 0xec, 0x2c, 0xc4, 0x44, 0x49, 0xc5, 0x69, 0x7b, 0x32,
                         0x69, 0x19, 0x70, 0x3b, 0xac, 0x03, 0x1c, 0xae, 0x7f, 0x60};
    const auto rfc_public = public_key(rfc);
    check(mcr::to_hex(std::as_bytes(std::span(rfc_public))) ==
              "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a",
          "standard Ed25519 public key");

    Publisher publisher;
    const auto root = load_root(parse_envelope(format_envelope(publisher.sign_root())), true);
    check(root.version == 1 && root.fixture && root.keys.size() == 2, "root round trip");
    refuses(Kind::untrusted, "fixture root in a player build",
            [&] { (void)load_root(publisher.sign_root(), false); });

    Feed feed;
    feed.version = 5;
    feed.generated = at("2026-12-01T00:00:00Z");
    feed.expires = at("2027-03-01T00:00:00Z");
    Release release;
    release.version = "1.2.0";
    release.target = "linux-x86_64";
    release.url = "packages/a.zip";
    release.size = 10;
    release.sha256 = std::string(64, 'a');
    release.min_launcher = "0.1.0";
    release.date = "2026-12-01";
    release.revoked = "Loses saves.";
    release.notes_url = "https://github.com/o/r/releases/tag/v1.2.0";
    feed.releases.push_back(release);
    const auto now = at("2026-12-18T00:00:00Z");
    const auto envelope = publisher.sign_feed(feed);
    const auto accepted =
        check_feed(parse_envelope(format_envelope(envelope)), root, Channel::stable, {}, now);
    check(!accepted.expired && accepted.feed.releases.size() == 1 &&
              accepted.feed.releases[0].revoked == "Loses saves." &&
              accepted.feed.releases[0].notes_url == release.notes_url,
          "valid feed");
    const auto verify_feed = [&](const Envelope &value, const FeedMark &seen = {},
                                 Channel channel = Channel::stable) {
        (void)check_feed(value, root, channel, seen, now);
    };
    (void)check_feed(envelope, root, Channel::stable, accepted.mark, now); // the same one again
    check(check_feed(envelope, root, Channel::stable, {}, feed.expires).expired, "expiry");

    auto changed = envelope;
    changed.payload[changed.payload.find("1.2.0")] = '9';
    refuses(Kind::untrusted, "altered feed", [&] { verify_feed(changed); });
    changed = envelope;
    changed.signatures[0].value[3] ^= 1U;
    refuses(Kind::untrusted, "altered signature", [&] { verify_feed(changed); });
    changed = envelope;
    changed.signatures.clear();
    refuses(Kind::untrusted, "unsigned feed", [&] { verify_feed(changed); });
    changed.signatures.clear();
    sign(changed, make_key(99));
    refuses(Kind::untrusted, "unknown key", [&] { verify_feed(changed); });
    changed.signatures.clear();
    sign(changed, publisher.root_key);
    refuses(Kind::untrusted, "key of another role", [&] { verify_feed(changed); });
    changed = envelope;
    changed.type = "root";
    refuses(Kind::untrusted, "feed passed off as a root", [&] { (void)next_root(root, changed); });
    refuses(Kind::untrusted, "replayed feed",
            [&] { verify_feed(envelope, {6, std::string(64, 'b')}); });
    refuses(Kind::untrusted, "two feeds with one version",
            [&] { verify_feed(envelope, {5, std::string(64, 'b')}); });
    refuses(Kind::untrusted, "stable feed on the experimental channel",
            [&] { verify_feed(envelope, {}, Channel::experimental); });
    auto twice = feed;
    twice.releases.push_back(release);
    refuses(Kind::untrusted, "one version, two artifacts",
            [&] { verify_feed(publisher.sign_feed(twice)); });
    check(valid_notes_url(releases_page), "the built-in page of all releases");
    // The release page address is signed, and only https reaches the browser.
    for (const char *url : {"", "https://github.com/o/r/releases/tag/v1.2.0",
                            "https://example.org/notes?v=1.2.0#fixes"})
        check(valid_notes_url(url), std::string("notes address ") + url);
    for (const std::string &url : std::vector<std::string>{"http://example.org/", "file:///etc/passwd", "javascript:alert(1)", "https://",
          "https:///path", "https://a b", "https://a\"b", "https://e.org/\x7f",
          "HTTPS://e.org/", "https://e.org/\xc3\xa9", "https://e.org/" + std::string(2048, 'a')}) {
        check(!valid_notes_url(url), "notes address refused: " + url);
        auto pointed = feed;
        pointed.releases[0].notes_url = url;
        refuses(Kind::untrusted, "release page " + url,
                [&] { verify_feed(publisher.sign_feed(pointed)); });
    }
    {
        auto moved = parse_envelope(format_envelope(envelope));
        auto text = moved.payload;
        const auto at_url = text.find("releases/tag/v1.2.0");
        check(at_url != std::string::npos, "the address is in the signed payload");
        text.replace(at_url, 3, "XXX");
        moved.payload = text;
        refuses(Kind::untrusted, "altered release page", [&] { verify_feed(moved); });
    }
    auto leaked = feed;
    leaked.releases[0].channel = Channel::experimental;
    refuses(Kind::untrusted, "experimental release in the stable feed",
            [&] { verify_feed(publisher.sign_feed(leaked)); });
    for (const char *text :
         {"", "{", "[]", "{\"type\":\"feed\",\"payload\":\"e30\",\"signatures\":[]}",
          "{\"type\":\"feed\",\"payload\":\"e31=\",\"signatures\":[]}"})
        refuses(Kind::untrusted, std::string("malformed envelope ") + text,
                [&] { (void)parse_envelope(text); });
    refuses(Kind::untrusted, "deeply nested metadata",
            [&] { (void)parse_envelope(std::string(100'000, '[')); });

    // Two signatures are required; one key twice does not count as two.
    auto strict = root;
    strict.feed.keys.push_back(strict.root.keys[0]);
    strict.feed.threshold = 2;
    auto repeated = envelope;
    repeated.signatures.push_back(repeated.signatures[0]);
    check(!verify(repeated, strict, strict.feed), "one key counted twice");
    sign(repeated, publisher.root_key);
    check(verify(repeated, strict, strict.feed), "two keys");

    // Rotation: the old root key introduces the new one.
    auto successor = publisher;
    successor.root_key = make_key(11);
    successor.feed_key = make_key(12);
    successor.set_keys();
    successor.root.version = 2;
    auto rotation = successor.sign_root();
    refuses(Kind::untrusted, "root not signed by its predecessor",
            [&] { (void)next_root(root, rotation); });
    sign(rotation, publisher.root_key);
    const auto second = next_root(root, rotation);
    check(second.version == 2, "rotated root");
    refuses(Kind::untrusted, "feed of a retired key",
            [&] { (void)check_feed(envelope, second, Channel::stable, {}, now); });
    (void)check_feed(successor.sign_feed(feed), second, Channel::stable, {}, now);
    refuses(Kind::untrusted, "old root again", [&] { (void)next_root(second, rotation); });
    auto disguised = successor;
    disguised.root.fixture = false;
    auto purpose = disguised.sign_root();
    sign(purpose, publisher.root_key);
    refuses(Kind::untrusted, "fixture root turning into production",
            [&] { (void)next_root(root, purpose); });

    // Ordering.
    check(older("1.0.0-beta.2", "1.0.0-beta.11") && older("1.0.0-rc.1", "1.0.0") &&
              older("1.9.0", "1.10.0") && !older("1.0.0+a", "1.0.0+b"),
          "version order");

    for (const char *url : {"https://example.org/a", "https://example.org:8443/a"})
        check(acceptable_url(url, false), url);
    for (const char *url :
         {"http://example.org/a", "http://127.0.0.1:80/a", "https://user@example.org/",
          "file:///etc", "https:///a", "https://example.org/a b", "https://example.org/#x", ""})
        check(!acceptable_url(url, false), url);
    check(acceptable_url("http://127.0.0.1:8000/x", true) &&
              !acceptable_url("http://127.0.0.1.example.org/", true) &&
              !acceptable_url("http://127.0.0.1@example.org/", true),
          "loopback only");
    check(resolve_url("https://e.org/f/", "packages/a.zip") == "https://e.org/f/packages/a.zip",
          "relative package");
    refuses(Kind::untrusted, "package outside the feed",
            [] { (void)resolve_url("https://e.org/f/", "../a.zip"); });
    return failures ? 1 : 0;
}
