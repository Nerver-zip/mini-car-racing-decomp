#include "mcr/hd/art_file.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace mcr::hd {
namespace {

constexpr std::array<char, 8> magic{'M', 'C', 'R', 'A', 'R', 'T', '1', '\n'};
constexpr std::uint32_t longest_recipe = 256U, most_pictures = 4096U, largest_side = 16384U;

bool possible(PixelFormat format, std::uint32_t width, std::uint32_t height, std::uint32_t levels,
              std::uint64_t size) {
    if (format != PixelFormat::jpeg)
        return art_picture_size(format, width, height, levels) == size;
    const auto most = art_picture_size(PixelFormat::rgba8, width, height, levels);
    return most && size > 0U && size <= *most;
}

struct Writer {
    std::vector<std::byte> bytes;
    void number(std::uint64_t value, std::size_t size) {
        for (std::size_t i = 0; i < size; ++i) bytes.push_back(static_cast<std::byte>(value >> 8U * i));
    }
    void raw(std::span<const std::byte> data) { bytes.insert(bytes.end(), data.begin(), data.end()); }
};

struct Reader {
    std::ifstream &file;
    std::vector<std::byte> seen;
    std::span<const std::byte> raw(std::size_t size) {
        const auto at = seen.size();
        seen.resize(at + size);
        file.read(reinterpret_cast<char *>(seen.data() + at), static_cast<std::streamsize>(size));
        if (!file) throw std::runtime_error("cut off");
        return std::span(seen).subspan(at, size);
    }
    std::uint64_t number(std::size_t size) {
        std::uint64_t value{};
        const auto data = raw(size);
        for (std::size_t i = 0; i < size; ++i)
            value |= std::to_integer<std::uint64_t>(data[i]) << 8U * i;
        return value;
    }
    std::uint32_t word() { return static_cast<std::uint32_t>(number(4U)); }
};

} // namespace

std::uint32_t crc32(std::span<const std::byte> bytes) noexcept {
    // Eight tables read eight bytes at a time; course files are large.
    static const auto tables = [] {
        std::array<std::array<std::uint32_t, 256>, 8> t{};
        for (std::uint32_t i = 0; i < 256U; ++i) {
            auto c = i;
            for (int bit = 0; bit < 8; ++bit) c = c & 1U ? 0xedb88320U ^ (c >> 1U) : c >> 1U;
            t[0][i] = c;
        }
        for (std::uint32_t i = 0; i < 256U; ++i)
            for (std::size_t k = 1; k < 8U; ++k)
                t[k][i] = (t[k - 1U][i] >> 8U) ^ t[0][t[k - 1U][i] & 255U];
        return t;
    }();
    std::uint32_t c = ~0U;
    std::size_t at = 0;
    const auto byte = [&](std::size_t i) { return std::to_integer<std::uint32_t>(bytes[i]); };
    for (; at + 8U <= bytes.size(); at += 8U) {
        c ^= byte(at) | byte(at + 1U) << 8U | byte(at + 2U) << 16U | byte(at + 3U) << 24U;
        c = tables[7][c & 255U] ^ tables[6][c >> 8U & 255U] ^ tables[5][c >> 16U & 255U] ^
            tables[4][c >> 24U] ^ tables[3][byte(at + 4U)] ^ tables[2][byte(at + 5U)] ^
            tables[1][byte(at + 6U)] ^ tables[0][byte(at + 7U)];
    }
    for (; at < bytes.size(); ++at) c = tables[0][(c ^ byte(at)) & 255U] ^ (c >> 8U);
    return ~c;
}

std::optional<std::size_t> art_picture_size(PixelFormat format, std::uint32_t width,
                                            std::uint32_t height, std::uint32_t levels) noexcept {
    if (width == 0U || height == 0U || width > largest_side || height > largest_side ||
        levels == 0U || levels > 15U || (std::max(width, height) >> (levels - 1U)) == 0U)
        return std::nullopt;
    std::size_t total = 0;
    for (std::uint32_t level = 0; level < levels; ++level) {
        const std::size_t w = std::max(1U, width >> level), h = std::max(1U, height >> level);
        switch (format) {
        case PixelFormat::rgba8: total += w * h * 4U; break;
        case PixelFormat::bc7: total += (w + 3U) / 4U * ((h + 3U) / 4U) * 16U; break;
        case PixelFormat::rgb565:
        case PixelFormat::rgba4: total += w * h * 2U; break;
        case PixelFormat::r8: total += w * h; break;
        default: return std::nullopt;
        }
    }
    return total;
}

ArtFile::ArtFile(const std::filesystem::path &path) : ArtFile(path, false) {}

ArtFile::ArtFile(const std::filesystem::path &path, bool unfinished)
    : file_(path, std::ios::binary), path_(path) {
    if (!file_) throw std::runtime_error("cannot open " + path.string());
    try {
        file_.seekg(0, std::ios::end);
        const auto file_size = static_cast<std::uint64_t>(file_.tellg());
        file_.seekg(0);
        Reader in{file_, {}};
        const auto start = in.raw(magic.size());
        if (!std::equal(start.begin(), start.end(), magic.begin(),
                        [](std::byte a, char b) { return a == static_cast<std::byte>(b); }))
            throw std::runtime_error("not an art file");
        stamp_.resource = in.word();
        stamp_.scale = in.word();
        const auto digest = in.raw(stamp_.source.size());
        std::copy(digest.begin(), digest.end(), stamp_.source.begin());
        const auto recipe_size = in.word();
        if (recipe_size > longest_recipe) throw std::runtime_error("damaged");
        for (const auto c : in.raw(recipe_size)) stamp_.recipe += static_cast<char>(c);
        const auto count = in.word();
        if (count > most_pictures) throw std::runtime_error("damaged");
        for (std::uint32_t i = 0; i < count; ++i) {
            Entry entry;
            entry.format = static_cast<PixelFormat>(in.word());
            entry.width = in.word(), entry.height = in.word(), entry.levels = in.word();
            entry.checksum = in.word();
            entry.offset = in.number(8U), entry.size = in.number(8U);
            if (unfinished && entry.size == 0U) continue; // pictures are added in order
            if (!possible(entry.format, entry.width, entry.height, entry.levels, entry.size) ||
                entry.offset > file_size ||
                entry.size > file_size - entry.offset)
                throw std::runtime_error("damaged");
            entries_.push_back(entry);
        }
        const auto sum = crc32(in.seen);
        if (in.word() != sum) throw std::runtime_error("damaged");
    } catch (const std::exception &error) {
        throw std::runtime_error("enhanced art " + path.string() + ": " + error.what());
    }
}

ArtPicture ArtFile::read(std::size_t index) {
    const auto &entry = entries_.at(index);
    ArtPicture result{entry.format, entry.width, entry.height, entry.levels, {}};
    result.bytes.resize(static_cast<std::size_t>(entry.size));
    file_.clear();
    file_.seekg(static_cast<std::streamoff>(entry.offset));
    file_.read(reinterpret_cast<char *>(result.bytes.data()),
               static_cast<std::streamsize>(entry.size));
    if (!file_ || crc32(result.bytes) != entry.checksum)
        throw std::runtime_error("enhanced art " + path_.string() + ": picture " +
                                 std::to_string(index) + " is damaged");
    return result;
}

ArtWriter::ArtWriter(std::filesystem::path path, const ArtStamp &stamp, std::size_t pictures)
    : path_(std::move(path)), unfinished_(path_), stamp_(stamp), pictures_(pictures) {
    if (stamp.recipe.size() > longest_recipe || pictures > most_pictures)
        throw std::invalid_argument("enhanced art does not fit its file format");
    std::filesystem::create_directories(path_.parent_path());
    unfinished_ += unfinished_art;
    end_ = head().size();
    try {
        ArtFile left(unfinished_, true);
        if (left.stamp() == stamp && left.entries().size() <= pictures)
            for (std::size_t i = 0; i < left.entries().size(); ++i) {
                (void)left.read(i); // the computer may have lost power
                entries_.push_back(left.entries()[i]);
                end_ = entries_.back().offset + entries_.back().size;
            }
    } catch (const std::exception &) {
        // Whatever is missing or damaged is made again.
    }
    kept_ = entries_.size();
    out_.open(unfinished_, kept_ ? std::ios::binary | std::ios::in | std::ios::out
                                 : std::ios::binary | std::ios::out | std::ios::trunc);
    if (!out_) throw std::runtime_error("cannot write " + unfinished_.string());
}

std::size_t ArtWriter::kept(const std::filesystem::path &path, const ArtStamp &stamp) {
    auto unfinished = path;
    unfinished += unfinished_art;
    std::error_code error;
    if (!std::filesystem::exists(unfinished, error)) return 0;
    try {
        const ArtFile left(unfinished, true);
        return left.stamp() == stamp ? left.entries().size() : 0U;
    } catch (const std::exception &) {
        return 0;
    }
}

ArtWriter::~ArtWriter() {
    if (!out_.is_open()) return;
    out_.close();
    if (!entries_.empty()) return;
    std::error_code ignored;
    std::filesystem::remove(unfinished_, ignored);
}

// As long for no pictures as for all of them, so it can be written again.
std::vector<std::byte> ArtWriter::head() const {
    Writer result;
    for (const auto c : magic) result.bytes.push_back(static_cast<std::byte>(c));
    result.number(stamp_.resource, 4U);
    result.number(stamp_.scale, 4U);
    result.raw(stamp_.source);
    result.number(stamp_.recipe.size(), 4U);
    for (const auto c : stamp_.recipe) result.bytes.push_back(static_cast<std::byte>(c));
    result.number(pictures_, 4U);
    for (std::size_t i = 0; i < pictures_; ++i) {
        const auto entry = i < entries_.size() ? entries_[i] : ArtFile::Entry{};
        result.number(static_cast<std::uint32_t>(entry.format), 4U);
        result.number(entry.width, 4U);
        result.number(entry.height, 4U);
        result.number(entry.levels, 4U);
        result.number(entry.checksum, 4U);
        result.number(entry.offset, 8U);
        result.number(entry.size, 8U);
    }
    result.number(crc32(result.bytes), 4U);
    return std::move(result.bytes);
}

void ArtWriter::add(const ArtPicture &picture) {
    if (entries_.size() == pictures_ ||
        !possible(picture.format, picture.width, picture.height, picture.levels,
                  picture.bytes.size()))
        throw std::invalid_argument("enhanced picture has the wrong size");
    entries_.push_back({picture.format, picture.width, picture.height, picture.levels,
                        crc32(picture.bytes), end_, picture.bytes.size()});
    out_.seekp(static_cast<std::streamoff>(end_));
    out_.write(reinterpret_cast<const char *>(picture.bytes.data()),
               static_cast<std::streamsize>(picture.bytes.size()));
    end_ += picture.bytes.size();
    write_head();
}

void ArtWriter::write_head() {
    const auto start = head();
    out_.seekp(0);
    out_.write(reinterpret_cast<const char *>(start.data()),
               static_cast<std::streamsize>(start.size()));
    out_.flush();
    if (!out_) throw std::runtime_error("cannot write " + unfinished_.string());
}

void ArtWriter::finish() {
    if (entries_.size() != pictures_) throw std::logic_error("enhanced art is not complete");
    write_head();
    out_.close();
    std::filesystem::rename(unfinished_, path_);
}

void write_art_file(const std::filesystem::path &path, const ArtStamp &stamp,
                    std::span<const ArtPicture> pictures) {
    ArtWriter file(path, stamp, pictures.size());
    for (const auto &picture : pictures) file.add(picture);
    file.finish();
}

std::filesystem::path art_file_path(const std::filesystem::path &cache, const ArtStamp &stamp) {
    return cache / stamp.recipe / (std::to_string(stamp.scale) + "x") /
           (std::to_string(stamp.resource) + ".art");
}

} // namespace mcr::hd
