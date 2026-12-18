#include "mcr/launcher/http.hpp"

#include "json.hpp"

#include "mcr/core/sha256.hpp"
#include "mcr/launcher/package.hpp"
#include "mcr/platform/files.hpp"

#include <chrono>
#include <fstream>
#include <thread>

namespace mcr::launcher {
namespace fs = std::filesystem;
namespace {

using Kind = LauncherError::Kind;

[[noreturn]] void offline(const std::string &detail) {
    throw LauncherError(Kind::network,
                        "The update server could not be reached. You can keep playing offline.",
                        detail);
}

void pause(ProgressSink &progress, std::chrono::milliseconds duration) {
    const auto end = std::chrono::steady_clock::now() + duration;
    while (std::chrono::steady_clock::now() < end) {
        progress.check();
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}

} // namespace

bool acceptable_url(std::string_view url, bool loopback_http) {
    for (const char c : url)
        if (static_cast<unsigned char>(c) <= 0x20U || static_cast<unsigned char>(c) > 0x7eU)
            return false;
    const bool secure = url.starts_with("https://");
    if (!secure && !(loopback_http && url.starts_with("http://127.0.0.1")))
        return false;
    const auto rest = url.substr(url.find("//") + 2);
    const auto host = rest.substr(0, rest.find_first_of("/?#"));
    if (!secure && host != "127.0.0.1" && !host.starts_with("127.0.0.1:"))
        return false;
    return !host.empty() && host.find('@') == std::string_view::npos &&
           url.find('#') == std::string_view::npos;
}

std::string resolve_url(std::string_view base, std::string_view reference) {
    if (reference.find("://") != std::string_view::npos)
        return std::string(reference);
    if (!safe_path(reference))
        throw LauncherError(Kind::untrusted, "The update information is not valid.",
                            "unsafe reference " + std::string(reference));
    std::string result(base.substr(0, base.rfind('/') + 1));
    return result + std::string(reference);
}

std::optional<std::string> fetch_optional(HttpClient &http, const std::string &url,
                                          std::uint64_t max_bytes, ProgressSink &progress) {
    std::string text;
    const auto response = http.get(
        {url, 0, {}, max_bytes}, [](const HttpResponse &) { return true; },
        [&](std::span<const std::byte> bytes) {
            progress.check();
            text.append(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            return text.size() <= max_bytes;
        });
    if (response.status == 404)
        return std::nullopt;
    if (response.status != 200)
        offline(url + " answered " + std::to_string(response.status));
    if (text.size() > max_bytes)
        offline(url + " is larger than allowed");
    return text;
}

std::string fetch_text(HttpClient &http, const std::string &url, std::uint64_t max_bytes,
                       ProgressSink &progress) {
    auto text = fetch_optional(http, url, max_bytes, progress);
    if (!text)
        offline(url + " answered 404");
    return *std::move(text);
}

void download(HttpClient &http, const Download &item, ProgressSink &progress) {
    auto part = item.target;
    part += ".part";
    auto note = item.target;
    note += ".part.json";
    std::error_code error;
    fs::create_directories(item.target.parent_path());
    const auto discard = [&] {
        fs::remove(part, error);
        fs::remove(note, error);
    };
    // A finished download from an earlier, interrupted update.
    if (fs::is_regular_file(item.target, error)) {
        if (fs::file_size(item.target, error) == item.size &&
            platform::hash_file(item.target) == item.sha256)
            return;
        fs::remove(item.target, error);
    }

    std::string problem;
    bool mismatch = false;
    constexpr int attempts = 5;
    for (int attempt = 0; attempt < attempts; ++attempt) {
        if (attempt)
            pause(progress, std::chrono::milliseconds(250 << attempt));
        // Resume only bytes of the same authenticated artifact whose server
        // entity is named; the final hash still covers the whole file.
        std::uint64_t have = 0;
        std::string etag;
        if (const auto text = platform::read_text(note, 4096)) {
            try {
                const auto json = parse_json(*text);
                if (field<std::string>(json, "sha256") == item.sha256)
                    etag = field<std::string>(json, "etag");
            } catch (const std::exception &) {
            }
        }
        if (!etag.empty() && fs::is_regular_file(fs::symlink_status(part, error)))
            have = fs::file_size(part, error);
        if (have == 0 || have >= item.size) {
            discard();
            have = 0;
            etag.clear();
        }
        std::ofstream file;
        bool restarted = false;
        try {
            const auto response = http.get(
                {item.url, have, etag, item.size},
                [&](const HttpResponse &head) {
                    if (head.status != 200 && head.status != 206)
                        return false;
                    if (head.status == 200 && have) {
                        // The server ignored the range or has a new file.
                        have = 0;
                        restarted = true;
                    }
                    file.open(part, std::ios::binary | (have ? std::ios::app : std::ios::trunc));
                    if (!head.etag.empty())
                        platform::write_durable(
                            note, Json{{"etag", head.etag}, {"sha256", item.sha256}}.dump());
                    else
                        fs::remove(note, error); // cannot be resumed safely
                    return static_cast<bool>(file);
                },
                [&](std::span<const std::byte> bytes) {
                    if (bytes.size() > item.size - have)
                        return false;
                    file.write(reinterpret_cast<const char *>(bytes.data()),
                               static_cast<std::streamsize>(bytes.size()));
                    if (!file)
                        return false;
                    have += bytes.size();
                    progress.advance(have);
                    return true;
                });
            if (response.status == 404 || response.status == 403 || response.status == 410)
                offline(item.url + " answered " + std::to_string(response.status));
            problem = "answered " + std::to_string(response.status);
        } catch (const LauncherError &failure) {
            if (failure.kind != Kind::network)
                throw;
            problem = failure.detail;
        }
        const bool written = !file.is_open() || (file.flush() && true);
        file.close();
        if (!written)
            throw LauncherError(Kind::no_space, "There is not enough free space for the download.",
                                platform::utf8(part));
        if (have != item.size) {
            if (restarted)
                problem += " (restarted)";
            continue;
        }
        if (platform::hash_file(part) == item.sha256) {
            platform::sync_file(part);
            platform::rename_durable(part, item.target);
            fs::remove(note, error);
            return;
        }
        // Wrong bytes are never kept, not even for resuming.
        discard();
        problem = "the download does not match its signed hash";
        if (std::exchange(mismatch, true))
            throw LauncherError(Kind::untrusted,
                                "The download does not match the signed release, so it was "
                                "discarded.",
                                item.url);
    }
    offline(item.url + ": " + problem);
}

} // namespace mcr::launcher
