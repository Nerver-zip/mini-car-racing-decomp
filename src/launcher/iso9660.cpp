#include "mcr/launcher/iso9660.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

namespace mcr::launcher::iso9660 {
namespace {

constexpr std::size_t sector = 2048;
constexpr std::uint64_t first_descriptor = 16;
constexpr std::uint64_t most_descriptors = 64;
// About 10,000 files. Larger sizes come from damage or hostile images.
constexpr std::uint64_t largest_folder = std::uint64_t{1} << 20U;
constexpr std::size_t smallest_record = 34;

using Bytes = std::span<const std::byte>;

unsigned u8(Bytes bytes, std::size_t at) { return std::to_integer<unsigned>(bytes[at]); }
// Numbers are stored in both byte orders; these read the little-endian half.
std::uint32_t u16(Bytes bytes, std::size_t at) { return u8(bytes, at) | u8(bytes, at + 1) << 8U; }
std::uint32_t u32(Bytes bytes, std::size_t at) {
    return u16(bytes, at) | u16(bytes, at + 2) << 16U;
}

std::string name_of(Bytes raw, bool joliet) {
    std::string name;
    const auto add = [&](unsigned character) {
        name += character >= 0x20 && character < 0x7F ? static_cast<char>(character) : '?';
    };
    if (joliet) { // UCS-2, big-endian
        for (std::size_t i = 0; i + 1 < raw.size(); i += 2)
            add(u8(raw, i) << 8U | u8(raw, i + 1));
    } else {
        for (std::size_t i = 0; i < raw.size(); ++i)
            add(u8(raw, i));
    }
    const auto version = name.rfind(';');
    if (version != std::string::npos &&
        name.find_first_not_of("0123456789", version + 1) == std::string::npos)
        name.resize(version);
    if (name.ends_with('.')) // "NAME." has no extension
        name.pop_back();
    return name;
}

// `record` starts at a directory record and ends with its sector.
Entry entry_of(Bytes record, bool joliet) {
    const std::size_t length = u8(record, 0);
    if (length < smallest_record || length > record.size() || 33U + u8(record, 32) > length)
        throw Error(Error::Kind::damaged, "directory record");
    Entry entry;
    entry.name = name_of(record.subspan(33, u8(record, 32)), joliet);
    entry.offset = (std::uint64_t{u32(record, 2)} + u8(record, 1)) * sector;
    entry.size = u32(record, 10);
    const auto flags = u8(record, 25);
    entry.folder = flags & 0x02U;
    entry.contiguous = !(flags & 0x80U) && u8(record, 26) == 0 && u8(record, 27) == 0;
    return entry;
}

} // namespace

Image::Image(const ByteReader &bytes) : bytes_(bytes) {
    std::array<std::byte, sector> data;
    std::optional<Entry> primary, joliet;
    for (std::uint64_t i = 0;; ++i) {
        const auto at = (first_descriptor + i) * sector;
        if (at + sector > bytes.size())
            throw Error(i == 0 ? Error::Kind::not_iso : Error::Kind::truncated,
                        "volume descriptors");
        bytes.read(at, data);
        const std::string_view magic(reinterpret_cast<const char *>(data.data()) + 1, 5);
        if (magic != "CD001")
            throw Error(i == 0 ? Error::Kind::not_iso : Error::Kind::damaged, "volume descriptor");
        const auto type = u8(data, 0);
        if (type == 255)
            break;
        if (i + 1 == most_descriptors)
            throw Error(Error::Kind::damaged, "too many volume descriptors");
        const bool is_primary = type == 1 && !primary;
        // The escape sequences of UCS-2 levels 1 to 3 mark a Joliet volume.
        const bool is_joliet =
            type == 2 && !joliet && u8(data, 88) == 0x25 && u8(data, 89) == 0x2F &&
            (u8(data, 90) == 0x40 || u8(data, 90) == 0x43 || u8(data, 90) == 0x45);
        if (!is_primary && !is_joliet)
            continue;
        if (u16(data, 128) != sector)
            throw Error(Error::Kind::unsupported, "logical block size");
        (is_primary ? primary : joliet) =
            entry_of(Bytes(data).subspan(156, smallest_record), false);
    }
    if (!primary)
        throw Error(Error::Kind::damaged, "no primary volume");
    joliet_ = joliet.has_value();
    root_ = joliet ? *joliet : *primary;
    if (!root_.folder)
        throw Error(Error::Kind::damaged, "root folder");
}

std::vector<Entry> Image::list(const Entry &folder) const {
    if (!folder.contiguous || folder.size > largest_folder)
        throw Error(Error::Kind::unsupported, "folder size");
    if (folder.offset > bytes_.size() || folder.size > bytes_.size() - folder.offset)
        throw Error(Error::Kind::truncated, "folder");
    std::vector<std::byte> data(static_cast<std::size_t>(folder.size));
    bytes_.read(folder.offset, data);
    std::vector<Entry> result;
    for (std::size_t at = 0; at < data.size();) {
        // Records never cross a sector; zeros fill what is left of one.
        const auto end = std::min(data.size(), (at / sector + 1) * sector);
        if (data[at] == std::byte{0}) {
            at = end;
            continue;
        }
        const auto record = Bytes(data).subspan(at, end - at);
        if (record.size() < smallest_record)
            throw Error(Error::Kind::damaged, "directory record");
        auto entry = entry_of(record, joliet_);
        // The folder itself and its parent are named 0 and 1.
        if (u8(record, 32) != 1 || u8(record, 33) > 1)
            result.push_back(std::move(entry));
        at += u8(record, 0);
    }
    return result;
}

} // namespace mcr::launcher::iso9660
