#pragma once

// Writes small ISO 9660 images for the launcher tests, including broken ones.

#include "mcr/core/byte_reader.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fixture {

struct IsoNode {
    std::string name;       // the Joliet name
    std::string short_name; // the primary name, without ";1"
    std::string data;
    std::vector<IsoNode> children;
    bool folder{};
};

struct IsoOptions {
    bool joliet{true};
    // Changes a finished directory record, in both trees.
    std::function<void(const IsoNode &, std::string &record)> edit;
};

class IsoWriter {
  public:
    static constexpr std::size_t sector = 2048;

    static std::string write(const std::vector<IsoNode> &nodes, const IsoOptions &options = {}) {
        IsoWriter writer(options);
        const IsoNode root{{}, {}, {}, nodes, true};
        const auto primary = writer.folder(root, false);
        writer.descriptor(16, 1, primary);
        std::size_t next = 17;
        if (options.joliet) {
            writer.descriptor(next, 2, writer.folder(root, true));
            std::memcpy(writer.out_.data() + next++ * sector + 88, "%/E", 3);
        }
        writer.descriptor(next, 255, {});
        return writer.out_;
    }

  private:
    struct Extent {
        std::uint32_t at{}, size{};
    };
    explicit IsoWriter(const IsoOptions &options) : options_(options), out_(19 * sector, '\0') {}

    static void both16(std::string &to, std::size_t at, unsigned value) {
        to[at] = to[at + 3] = static_cast<char>(value);
        to[at + 1] = to[at + 2] = static_cast<char>(value >> 8U);
    }
    static void both32(std::string &to, std::size_t at, std::uint32_t value) {
        for (std::size_t i = 0; i < 4; ++i)
            to[at + i] = to[at + 7 - i] = static_cast<char>(value >> (8U * i));
    }
    Extent append(const std::string &data) {
        const Extent result{static_cast<std::uint32_t>(out_.size() / sector),
                            static_cast<std::uint32_t>(data.size())};
        out_ += data;
        out_.resize((out_.size() + sector - 1) / sector * sector);
        return result;
    }
    static std::string record(const std::string &name, Extent extent, bool folder) {
        std::string result(33 + name.size() + (name.size() % 2 == 0), '\0');
        result[0] = static_cast<char>(result.size());
        both32(result, 2, extent.at);
        both32(result, 10, extent.size);
        result[25] = folder ? 2 : 0;
        both16(result, 28, 1);
        result[32] = static_cast<char>(name.size());
        std::copy(name.begin(), name.end(), result.begin() + 33);
        return result;
    }
    Extent folder(const IsoNode &node, bool joliet) {
        std::vector<std::string> records{record(std::string(1, '\0'), {}, true),
                                         record(std::string(1, '\1'), {}, true)};
        for (const auto &child : node.children) {
            const auto extent = child.folder ? folder(child, joliet) : append(child.data);
            auto name = joliet ? child.name : child.short_name;
            if (!child.folder)
                name += ";1";
            if (joliet) {
                std::string wide;
                for (const char c : name)
                    wide += {'\0', c};
                name = wide;
            }
            records.push_back(record(name, extent, child.folder));
            if (options_.edit)
                options_.edit(child, records.back());
        }
        std::string data;
        for (const auto &entry : records) {
            if (data.size() / sector != (data.size() + entry.size() - 1) / sector)
                data.resize((data.size() / sector + 1) * sector);
            data += entry;
        }
        data.resize((data.size() + sector - 1) / sector * sector);
        return append(data);
    }
    void descriptor(std::size_t at, unsigned type, Extent root) {
        std::string data(sector, '\0');
        data[0] = static_cast<char>(type);
        std::memcpy(data.data() + 1, "CD001\1", 6);
        both16(data, 128, sector);
        data.replace(156, 34, record(std::string(1, '\0'), root, true));
        out_.replace(at * sector, sector, data);
    }

    const IsoOptions &options_;
    std::string out_;
};

class MemoryReader final : public mcr::ByteReader {
  public:
    explicit MemoryReader(std::string_view bytes) : bytes_(bytes) {}
    std::uint64_t size() const noexcept override { return bytes_.size(); }
    void read(std::uint64_t offset, std::span<std::byte> into) const override {
        if (offset > bytes_.size() || into.size() > bytes_.size() - offset)
            throw std::logic_error("read outside the image");
        std::ranges::copy(std::as_bytes(std::span(bytes_.substr(offset, into.size()))),
                          into.begin());
    }

  private:
    std::string_view bytes_;
};

} // namespace fixture
