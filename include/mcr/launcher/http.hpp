#pragma once

#include "mcr/launcher/progress.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace mcr::launcher {

struct HttpRequest {
    std::string url;
    std::uint64_t range_from{}; // continue a partial file
    std::string if_range;       // only while the remote entity is unchanged
    std::uint64_t max_bytes{};  // refuse a longer body
};

struct HttpResponse {
    int status{};
    std::string etag;
};

// One GET over HTTPS. Implementations validate certificates and bound
// redirects and time. Return false from `body` to stop.
class HttpClient {
  public:
    using Body = std::function<bool(std::span<const std::byte>)>;
    using Head = std::function<bool(const HttpResponse &)>; // before the body
    virtual ~HttpClient() = default;
    // Throws LauncherError{network}. A stop from a callback returns normally.
    virtual HttpResponse get(const HttpRequest &request, const Head &head, const Body &body) = 0;
};

// libcurl with the system's trust store. `loopback_http` admits
// http://127.0.0.1 for a local test feed and exists only in fixture builds.
[[nodiscard]] std::unique_ptr<HttpClient> make_http_client(bool loopback_http);

// https://…, or http://127.0.0.1 when allowed. No credentials, no fragments.
[[nodiscard]] bool acceptable_url(std::string_view url, bool loopback_http);
// `reference` is absolute, or a plain relative path below the base folder.
[[nodiscard]] std::string resolve_url(std::string_view base, std::string_view reference);

// A small document, entirely in memory.
[[nodiscard]] std::string fetch_text(HttpClient &http, const std::string &url,
                                     std::uint64_t max_bytes, ProgressSink &progress);
// nullopt for 404.
[[nodiscard]] std::optional<std::string> fetch_optional(HttpClient &http, const std::string &url,
                                                        std::uint64_t max_bytes,
                                                        ProgressSink &progress);

struct Download {
    std::string url;
    std::filesystem::path target; // the finished, verified file
    std::uint64_t size{};
    std::string sha256;
};
// Resumes `<target>.part` when the server still offers the same entity,
// restarts otherwise, retries a few times, and checks size and SHA-256 over
// the whole file before it appears under its final name.
void download(HttpClient &http, const Download &item, ProgressSink &progress);

} // namespace mcr::launcher
