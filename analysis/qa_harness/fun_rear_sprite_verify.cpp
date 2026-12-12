// Compare captured original rear-object blits (rear banks at scene slots 4..8) and impact or mine
// effect blits (scene slots 11..24, MCR-13 round 21) with the native sprite compositor on the
// captured original backgrounds (MCR-13 visual pass V6).
//
// Input (written by the FUN_REAR_SPRITE_PIXELS or FUN_IMPACT_SPRITE_PIXELS shim keys):
//   fun_rear_sprite_pixels.bin      32-byte head {tick, pitch, height, flag, slot, object, 0, 0},
//                                   the 0x80-byte sprite object, pre-blit and post-blit rasters
//                                   (640x220 RGB565 each).
//   fun_rear_sprite_visibility.bin  optional, the original course-visibility spans (one record per
//                                   pixel record, fun_sprite_visibility.bin layout).
//   dat357.bin                      a local copy of DAT resource 357 (not tracked).
//
// For each record the native compositor draws the frame selected by object+0x68 at the object's
// screen origin (object+0x50/+0x54) over the captured pre-blit raster. Two results are reported:
//   masked    composite_original_weapon_sprite with the original spans (the shipped compositor);
//   unmasked  the same blend with no course runs, which is the arithmetic of the viewer's
//             composite_bm15_sprite (the rear path before this pass).
// Exit codes: 0 all masked records match, 1 mismatch, 2 error, 77 local capture absent.
#include "mcr/formats/asphalt_duell_bm15_sprite_bank.hpp"
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_visibility_runs.hpp"

#include <bit>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

constexpr std::size_t kWidth = 640U, kHeight = 220U;
constexpr std::size_t kArea = kWidth * kHeight;
constexpr std::size_t kHead = 32U, kObject = 128U;
constexpr std::size_t kRecord = kHead + kObject + 2U * kArea * 2U;
constexpr std::size_t kVisRecord = 12U + 256U * 200U;

struct RearBank {
    std::uint32_t slot;
    std::size_t offset;  // DAT 357 resource offset (effect 40, 41, 42, 50, 51)
    const char* name;
};
constexpr RearBank kRearBanks[] = {
    {4U, 73313U, "mine"}, {5U, 79005U, "emp-mine"}, {6U, 84697U, "cluster"},
    {7U, 85703U, "oil"}, {8U, 94356U, "glue"},
};
// Impact, mine-contact, cluster-expiry and pickup banks (scene slots 11..24). Offsets are the
// k-th BM15 header of DAT 357 (MCR-13-LASER-PRESENTATION.md, "Bank order"). Names follow the
// captured use; slot 23 is the one-frame refill bank (FUN-MODE-RULE-STATIC.md, effect 122).
constexpr RearBank kImpactBanks[] = {
    {11U, 130138U, "impact-11"}, {12U, 142829U, "cluster-expiry-12"}, {13U, 178661U, "impact-13"},
    {14U, 222645U, "slot-14"}, {15U, 459151U, "emp-hit-15"}, {16U, 474534U, "laser-16"},
    {18U, 501246U, "emp-active-18"}, {19U, 565031U, "impact-19"}, {20U, 575374U, "impact-20"},
    {22U, 703254U, "slot-22"}, {23U, 704428U, "slot-23"}, {24U, 705602U, "slot-24"},
};

std::vector<std::byte> read_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open " + path.string());
    std::vector<char> bytes{std::istreambuf_iterator<char>(file), {}};
    std::vector<std::byte> out(bytes.size());
    std::memcpy(out.data(), bytes.data(), bytes.size());
    return out;
}

std::uint32_t u32(std::span<const std::byte> data, std::size_t offset) {
    if (offset + 4U > data.size()) throw std::runtime_error("truncated input");
    return std::to_integer<std::uint32_t>(data[offset]) |
           std::to_integer<std::uint32_t>(data[offset + 1U]) << 8U |
           std::to_integer<std::uint32_t>(data[offset + 2U]) << 16U |
           std::to_integer<std::uint32_t>(data[offset + 3U]) << 24U;
}

std::int32_t i32(std::span<const std::byte> data, std::size_t offset) {
    return std::bit_cast<std::int32_t>(u32(data, offset));
}

std::int16_t i16(std::span<const std::byte> data, std::size_t offset) {
    if (offset + 2U > data.size()) throw std::runtime_error("truncated span");
    return static_cast<std::int16_t>(static_cast<std::uint16_t>(
        std::to_integer<unsigned>(data[offset]) | (std::to_integer<unsigned>(data[offset + 1U]) << 8U)));
}

std::vector<std::uint16_t> read_raster(std::span<const std::byte> data, std::size_t offset) {
    std::vector<std::uint16_t> out(kArea);
    std::memcpy(out.data(), data.data() + offset, kArea * 2U);
    return out;
}

std::size_t count_diff(const std::vector<std::uint16_t>& a, const std::vector<std::uint16_t>& b) {
    std::size_t n = 0;
    for (std::size_t i = 0; i < kArea; ++i) n += a[i] != b[i];
    return n;
}

void write_raster(const std::filesystem::path& path, const std::vector<std::uint16_t>& pixels) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(pixels.data()),
              static_cast<std::streamsize>(pixels.size() * 2U));
}

}  // namespace

int main(int argc, char** argv) {
    try {
        std::vector<std::string> args(argv + 1, argv + argc);
        std::filesystem::path out_dir;
        for (std::size_t i = 0; i + 1U < args.size(); ++i)
            if (args[i] == "--out") { out_dir = args[i + 1U]; args.erase(args.begin() + i, args.begin() + i + 2); break; }
        if (args.size() != 2U && args.size() != 3U) {
            std::cerr << "usage: fun_rear_sprite_verify [--out DIR] fun_rear_sprite_pixels.bin dat357.bin [fun_rear_sprite_visibility.bin]\n";
            return 2;
        }
        for (const auto& path : args)
            if (!std::filesystem::is_regular_file(path)) return 77;
        const auto capture = read_file(args[0]);
        const auto resource = read_file(args[1]);
        const auto visibility = args.size() == 3U ? read_file(args[2]) : std::vector<std::byte>{};
        if (capture.empty() || capture.size() % kRecord) throw std::runtime_error("capture size mismatch");
        const auto records = capture.size() / kRecord;
        if (args.size() == 3U && visibility.size() != records * kVisRecord)
            throw std::runtime_error("visibility capture size mismatch");

        // Banks are parsed once per slot, on first use.
        std::map<std::uint32_t, std::pair<RearBank, mcr::formats::Bm15SpriteBank>> banks;
        const auto bank_for = [&](std::uint32_t slot) -> const std::pair<RearBank, mcr::formats::Bm15SpriteBank>& {
            if (const auto found = banks.find(slot); found != banks.end()) return found->second;
            const RearBank* spec = nullptr;
            for (const auto& candidate : kRearBanks) if (candidate.slot == slot) spec = &candidate;
            for (const auto& candidate : kImpactBanks) if (candidate.slot == slot) spec = &candidate;
            if (!spec) throw std::runtime_error("record is not a rear or impact bank slot");
            if (resource.size() <= spec->offset) throw std::runtime_error("short DAT 357 resource");
            const auto parsed = mcr::formats::parse_bm15_sprite_bank(std::span{resource}.subspan(spec->offset));
            const auto* bank = std::get_if<mcr::formats::Bm15SpriteBank>(&parsed);
            if (!bank || bank->frames.empty()) throw std::runtime_error(std::string("bank unavailable: ") + spec->name);
            return banks.emplace(slot, std::pair{*spec, *bank}).first->second;
        };
        if (!out_dir.empty()) std::filesystem::create_directories(out_dir);

        std::size_t changed_total = 0, masked_total = 0, unmasked_total = 0, measured = 0;
        for (std::size_t r = 0; r < records; ++r) {
            const std::size_t p = r * kRecord;
            const auto tick = u32(capture, p), pitch = u32(capture, p + 4U), height = u32(capture, p + 8U);
            const auto flag = u32(capture, p + 12U), slot = u32(capture, p + 16U);
            if (pitch != kWidth || height != kHeight) throw std::runtime_error("unexpected viewport");
            const auto& [spec, bank] = bank_for(slot);
            const std::size_t object = p + kHead;
            const auto layer = static_cast<std::uint8_t>(flag & 0xffU);
            const auto frame_index = std::to_integer<std::size_t>(capture[object + 0x68U]);
            if (frame_index >= bank.frames.size()) throw std::runtime_error("frame out of range");
            const auto& frame = bank.frames[frame_index];
            const auto left = i32(capture, object + 0x50U), top = i32(capture, object + 0x54U);

            const auto before = read_raster(capture, p + kHead + kObject);
            const auto expected = read_raster(capture, p + kHead + kObject + kArea * 2U);
            std::optional<mcr::render::NativeVisibilityRuns> runs;
            if (args.size() == 3U) {
                const auto base = r * kVisRecord;
                const auto rows = u32(visibility, base + 4U);
                const auto clip_top = i32(capture, object + 0x5cU), clip_bottom = i32(capture, object + 0x64U);
                if (u32(visibility, base) != tick || static_cast<std::uint8_t>(u32(visibility, base + 8U)) != layer ||
                    clip_top < 0 || clip_bottom < clip_top || clip_bottom > frame.height ||
                    rows != static_cast<std::uint32_t>(clip_bottom - clip_top))
                    throw std::runtime_error("visibility header or clipping mismatch");
                mcr::render::NativeVisibilityRuns built;
                built.rows.resize(frame.height);
                for (std::size_t y = 0; y < rows; ++y) {
                    const auto row = base + 12U + y * 200U;
                    const auto count = u32(visibility, row), received = u32(visibility, row + 4U);
                    if (count > 32U || received < count * 6U) throw std::runtime_error("incomplete visibility row");
                    auto& out = built.rows[static_cast<std::size_t>(clip_top) + y];
                    for (std::size_t i = 0; i < count; ++i) {
                        const auto span = row + 8U + i * 6U;
                        out.push_back({i16(visibility, span), i16(visibility, span + 2U),
                                       static_cast<std::uint16_t>(i16(visibility, span + 4U))});
                    }
                }
                runs = std::move(built);
            }

            auto masked = before;
            auto unmasked = before;
            if (!mcr::render::composite_original_weapon_sprite(unmasked, kWidth, kHeight, frame, bank.palette,
                                                               left, top, layer) ||
                !mcr::render::composite_original_weapon_sprite(masked, kWidth, kHeight, frame, bank.palette,
                                                               left, top, layer, runs ? &*runs : nullptr))
                throw std::runtime_error("native compositor failed");
            const auto changed = count_diff(before, expected);
            const auto masked_mismatches = count_diff(masked, expected);
            const auto unmasked_mismatches = count_diff(unmasked, expected);
            std::cout << "rec=" << r << " tick=" << tick << " slot=" << slot << " name=" << spec.name
                      << " frame=" << frame_index << " layer=" << unsigned(layer)
                      << " origin=(" << left << ',' << top << ") size=" << frame.width << 'x' << frame.height
                      << " changed=" << changed << " masked_mismatches=" << masked_mismatches
                      << " unmasked_mismatches=" << unmasked_mismatches << '\n';
            if (!out_dir.empty()) {
                const std::string stem = "rec" + std::to_string(r) + "_" + spec.name + "_t" + std::to_string(tick);
                write_raster(out_dir / (stem + "_pre.rgb565"), before);
                write_raster(out_dir / (stem + "_orig.rgb565"), expected);
                write_raster(out_dir / (stem + "_native.rgb565"), masked);
                write_raster(out_dir / (stem + "_unmasked.rgb565"), unmasked);
                std::ofstream meta(out_dir / (stem + ".txt"));
                meta << "tick " << tick << "\nslot " << slot << "\nname " << spec.name << "\nframe " << frame_index
                     << "\nlayer " << unsigned(layer) << "\nleft " << left << "\ntop " << top
                     << "\nwidth " << frame.width << "\nheight " << frame.height
                     << "\nflag_raw " << flag << "\n";
            }
            changed_total += changed;
            masked_total += masked_mismatches;
            unmasked_total += unmasked_mismatches;
            ++measured;
        }
        std::cout << "records=" << measured << " changed=" << changed_total
                  << " masked_mismatches=" << masked_total << " unmasked_mismatches=" << unmasked_total << '\n';
        return changed_total && measured && !masked_total ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
