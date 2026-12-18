#include "mcr/launcher/http.hpp"

#include "mcr/launcher/version.hpp"

#include <curl/curl.h>

#include <array>
#include <cstdlib>
#include <mutex>

namespace mcr::launcher {
namespace {

class CurlClient final : public HttpClient {
  public:
    explicit CurlClient(bool loopback_http) : loopback_(loopback_http) {
        static std::once_flag once;
        std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
        curl_ = curl_easy_init();
        if (!curl_)
            throw LauncherError(LauncherError::Kind::network, "The network is unavailable.");
    }
    ~CurlClient() override { curl_easy_cleanup(curl_); }

    HttpResponse get(const HttpRequest &request, const Head &head, const Body &body) override {
        if (!acceptable_url(request.url, loopback_))
            throw LauncherError(LauncherError::Kind::untrusted,
                                "The update address is not secure, so it was not used.",
                                request.url);
        State state{head, body, curl_, {}, false, false};
        std::array<char, CURL_ERROR_SIZE> problem{};
        curl_easy_reset(curl_);
        const auto set = [&](CURLoption option, auto value) {
            if (const auto code = curl_easy_setopt(curl_, option, value); code != CURLE_OK)
                throw LauncherError(LauncherError::Kind::network, "The network is unavailable.",
                                    curl_easy_strerror(code));
        };
        const char *protocols = loopback_ ? "https,http" : "https";
        set(CURLOPT_URL, request.url.c_str());
        set(CURLOPT_PROTOCOLS_STR, protocols);
        set(CURLOPT_REDIR_PROTOCOLS_STR, protocols);
        set(CURLOPT_FOLLOWLOCATION, 1L);
        set(CURLOPT_MAXREDIRS, 5L);
        set(CURLOPT_SSL_VERIFYPEER, 1L);
        set(CURLOPT_SSL_VERIFYHOST, 2L);
        set(CURLOPT_CONNECTTIMEOUT, 15L);
        // Give up on a stalled transfer, not on a slow but steady one.
        set(CURLOPT_LOW_SPEED_LIMIT, 512L);
        set(CURLOPT_LOW_SPEED_TIME, 30L);
        set(CURLOPT_NOSIGNAL, 1L);
        set(CURLOPT_ERRORBUFFER, problem.data());
        const std::string agent = "MiniCarRacingLauncher/" + std::string(launcher_version());
        set(CURLOPT_USERAGENT, agent.c_str());
        if (request.max_bytes)
            set(CURLOPT_MAXFILESIZE_LARGE, static_cast<curl_off_t>(request.max_bytes));
#ifndef _WIN32
        // A static TLS library has no built-in idea where this distribution
        // keeps its certificates.
        for (const char *path :
             {const_cast<const char *>(std::getenv("SSL_CERT_FILE")),
              "/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt",
              "/etc/ssl/ca-bundle.pem", "/etc/ssl/cert.pem"}) {
            std::error_code error;
            if (path && *path && std::filesystem::is_regular_file(path, error)) {
                set(CURLOPT_CAINFO, path);
                break;
            }
        }
#endif
        curl_slist *headers = nullptr;
        struct FreeList {
            curl_slist *&list;
            ~FreeList() { curl_slist_free_all(list); }
        } free_list{headers};
        std::string range;
        if (request.range_from) {
            range = std::to_string(request.range_from) + "-";
            set(CURLOPT_RANGE, range.c_str());
            if (!request.if_range.empty())
                headers = curl_slist_append(headers, ("If-Range: " + request.if_range).c_str());
        }
        set(CURLOPT_HTTPHEADER, headers);
        set(CURLOPT_HEADERDATA, &state);
        set(CURLOPT_HEADERFUNCTION, &CurlClient::on_header);
        set(CURLOPT_WRITEDATA, &state);
        set(CURLOPT_WRITEFUNCTION, &CurlClient::on_body);

        const auto code = curl_easy_perform(curl_);
        if (state.error)
            std::rethrow_exception(state.error);
        long status = 0;
        curl_easy_getinfo(curl_, CURLINFO_RESPONSE_CODE, &status);
        state.response.status = static_cast<int>(status);
        // An empty body never reaches on_body.
        if (code == CURLE_OK && !state.started && !state.stopped)
            (void)head(state.response);
        if (code != CURLE_OK && !state.stopped)
            throw LauncherError(LauncherError::Kind::network,
                                "The update server could not be reached. You can keep playing "
                                "offline.",
                                problem[0] ? problem.data() : curl_easy_strerror(code));
        return state.response;
    }

  private:
    struct State {
        const Head &head;
        const Body &body;
        CURL *curl;
        HttpResponse response;
        bool started;
        bool stopped;
        std::exception_ptr error{};
    };

    static std::size_t on_header(char *data, std::size_t size, std::size_t count, void *user) {
        auto &state = *static_cast<State *>(user);
        std::string_view line(data, size * count);
        // A redirect starts another block of headers.
        if (line.starts_with("HTTP/"))
            state.response.etag.clear();
        const auto colon = line.find(':');
        if (colon == 4 && (line[0] == 'E' || line[0] == 'e') &&
            (line[1] == 'T' || line[1] == 't') && (line[2] == 'a' || line[2] == 'A') &&
            (line[3] == 'g' || line[3] == 'G')) {
            auto value = line.substr(5);
            while (!value.empty() && (value.front() == ' '))
                value.remove_prefix(1);
            while (!value.empty() &&
                   (value.back() == '\r' || value.back() == '\n' || value.back() == ' '))
                value.remove_suffix(1);
            // A weak validator does not promise identical bytes.
            if (!value.starts_with("W/") && value.size() < 256)
                state.response.etag = value;
        }
        return size * count;
    }

    static std::size_t on_body(char *data, std::size_t size, std::size_t count, void *user) {
        auto &state = *static_cast<State *>(user);
        const auto bytes = size * count;
        try {
            if (!state.started) {
                long status = 0;
                curl_easy_getinfo(state.curl, CURLINFO_RESPONSE_CODE, &status);
                state.response.status = static_cast<int>(status);
                state.started = true;
                if (!state.head(state.response))
                    state.stopped = true;
            }
            if (!state.stopped && !state.body(std::as_bytes(std::span(data, bytes))))
                state.stopped = true;
        } catch (...) {
            state.error = std::current_exception();
            state.stopped = true;
        }
        return state.stopped ? CURL_WRITEFUNC_ERROR : bytes;
    }

    bool loopback_;
    CURL *curl_{};
};

} // namespace

std::unique_ptr<HttpClient> make_http_client(bool loopback_http) {
    return std::make_unique<CurlClient>(loopback_http);
}

} // namespace mcr::launcher
