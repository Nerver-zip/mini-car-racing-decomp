#include "mcr/launcher/bundle.hpp"

#include "json.hpp"

#include "mcr/core/sha256.hpp"
#include "mcr/platform/files.hpp"

#include <algorithm>

namespace mcr::launcher {
namespace fs = std::filesystem;
namespace {

constexpr std::string_view magic = "\x8dMCR-SETUP-1\r\n\x1a\n";
static_assert(magic.size() == 16);
constexpr std::uint64_t max_index = 64U << 10U;

[[noreturn]] void broken(const std::string &detail) {
    throw LauncherError(LauncherError::Kind::untrusted,
                        "This setup program is incomplete or damaged. Download it again.", detail);
}

std::string_view text_of(const std::vector<std::byte> &bytes) {
    return {reinterpret_cast<const char *>(bytes.data()), bytes.size()};
}

} // namespace

std::vector<PackageSource> read_bundle(const fs::path &program) {
    const auto size = fs::file_size(program);
    const auto tail_size = std::min<std::uint64_t>(size, max_after_trailer + magic.size() + 8);
    const auto tail = platform::read_range(program, size - tail_size, tail_size);
    const auto at = text_of(tail).rfind(magic);
    if (at == std::string_view::npos)
        return {};
    if (at < 8)
        broken("no index size");
    std::uint64_t index_size = 0;
    for (std::size_t i = 0; i < 8; ++i)
        index_size |= std::to_integer<std::uint64_t>(tail[at - 8 + i]) << (8 * i);
    const auto index_end = size - tail_size + at - 8;
    if (index_size == 0 || index_size > max_index || index_size > index_end)
        broken("invalid index size");
    const auto index_at = index_end - index_size;
    std::vector<PackageSource> result;
    try {
        const auto bytes = platform::read_range(program, index_at, index_size);
        const auto json = parse_json(text_of(bytes));
        auto next = index_at;
        const auto entries = field<Json>(json, "packages");
        // Packages lie back to back in front of the index.
        for (auto entry = entries.rbegin(); entry != entries.rend(); ++entry) {
            const auto length = field<std::uint64_t>(*entry, "size");
            if (length == 0 || length > next || length > max_package_size)
                throw std::runtime_error("invalid package size");
            next -= length;
            if (sha256_hex(platform::read_range(program, next, length)) !=
                field<std::string>(*entry, "sha256"))
                throw std::runtime_error("a package does not match its hash");
            result.insert(result.begin(), {program, next, length});
        }
    } catch (const std::exception &error) {
        broken(error.what());
    }
    if (result.empty())
        broken("no packages");
    return result;
}

void write_bundle(const fs::path &program, const std::vector<fs::path> &packages,
                  const fs::path &output) {
    const auto append = [](std::vector<std::byte> &to, std::string_view text) {
        const auto bytes = std::as_bytes(std::span(text.data(), text.size()));
        to.insert(to.end(), bytes.begin(), bytes.end());
    };
    auto all = platform::read_range(program, 0, fs::file_size(program));
    Json entries = Json::array();
    for (const auto &package : packages) {
        (void)read_package({package});
        const auto bytes = platform::read_range(package, 0, fs::file_size(package));
        entries.push_back({{"size", bytes.size()}, {"sha256", sha256_hex(bytes)}});
        all.insert(all.end(), bytes.begin(), bytes.end());
    }
    const auto index = Json{{"packages", entries}}.dump();
    append(all, index);
    for (std::size_t i = 0; i < 8; ++i)
        all.push_back(static_cast<std::byte>(static_cast<std::uint64_t>(index.size()) >> (8 * i)));
    append(all, magic);
    platform::write_durable(output, all);
    fs::permissions(output, static_cast<fs::perms>(0755));
    if (read_bundle(output).size() != packages.size())
        throw std::runtime_error("unreadable bundle");
}

} // namespace mcr::launcher
