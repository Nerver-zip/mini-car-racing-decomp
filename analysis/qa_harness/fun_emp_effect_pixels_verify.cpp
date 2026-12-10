// Compare captured original EMP-hit sprites with the native compositor.
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/formats/asphalt_duell_bm15_sprite_bank.hpp"
#include <array>
#include <bit>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>

static std::vector<std::byte> read(const char* path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open input");
    std::vector<char> bytes{std::istreambuf_iterator<char>(f), {}};
    std::vector<std::byte> out(bytes.size());
    std::memcpy(out.data(), bytes.data(), bytes.size());
    return out;
}
static std::uint32_t u32(std::span<const std::byte> data, std::size_t offset) {
    if (offset + 4 > data.size()) throw std::runtime_error("truncated input");
    return std::to_integer<std::uint32_t>(data[offset]) |
           std::to_integer<std::uint32_t>(data[offset+1]) << 8U |
           std::to_integer<std::uint32_t>(data[offset+2]) << 16U |
           std::to_integer<std::uint32_t>(data[offset+3]) << 24U;
}
static std::int16_t i16(std::span<const std::byte> data, std::size_t offset) {
    if (offset + 2U > data.size()) throw std::runtime_error("truncated span");
    const auto value = static_cast<std::uint16_t>(std::to_integer<unsigned>(data[offset]) |
        (std::to_integer<unsigned>(data[offset + 1U]) << 8U));
    return static_cast<std::int16_t>(value);
}
int main(int argc, char** argv) {
    if (argc != 4) { std::cerr << "usage: verifier hit-effect-pixels.bin dat357.bin visibility.bin\n"; return 2; }
    try {
        const auto capture = read(argv[1]), resource = read(argv[2]);
        if (resource.size() <= 501246U) throw std::runtime_error("short DAT 357 resource");
        const auto hit_parsed = mcr::formats::parse_bm15_sprite_bank(std::span<const std::byte>{resource}.subspan(459151U));
        const auto active_parsed = mcr::formats::parse_bm15_sprite_bank(std::span<const std::byte>{resource}.subspan(501246U));
        const auto* hit_bank = std::get_if<mcr::formats::Bm15SpriteBank>(&hit_parsed);
        const auto* active_bank = std::get_if<mcr::formats::Bm15SpriteBank>(&active_parsed);
        if (!hit_bank || hit_bank->frames.size() != 9U || !active_bank || active_bank->frames.size() != 30U)
            throw std::runtime_error("EMP effect banks unavailable");
        constexpr std::size_t area = 640U * 220U, recsize = 16U + 128U + area * 4U;
        if (capture.empty() || capture.size() % recsize) throw std::runtime_error("capture size mismatch");
        constexpr std::size_t vis_size = 12U + 256U * 200U;
        const auto visibility = argc >= 4 ? read(argv[3]) : std::vector<std::byte>{};
        if (argc >= 4 && visibility.size() != capture.size() / recsize * vis_size)
            throw std::runtime_error("visibility capture size mismatch");
        std::size_t total = 0, changed = 0, mismatches = 0, unmasked_mismatches = 0;
        std::array<unsigned, 4> tick_counts{};
        std::array<unsigned, 4> active_counts{}, hit_counts{};
        std::uint32_t active_descriptor = 0U, hit_descriptor = 0U;
        for (std::size_t p = 0; p < capture.size(); p += recsize) {
            if (u32(capture, p) != 538U) continue;
            const auto frame = std::to_integer<std::uint8_t>(capture[p + 16U + 0x68U]);
            const auto descriptor = u32(capture, p + 16U + 0x3cU);
            if (frame == 5U) active_descriptor = descriptor;
            if (frame == 1U) hit_descriptor = descriptor;
        }
        if (!active_descriptor || !hit_descriptor || active_descriptor == hit_descriptor)
            throw std::runtime_error("cannot identify captured effect banks");
        for (std::size_t p = 0; p < capture.size(); p += recsize) {
            const auto tick = u32(capture,p), pitch = u32(capture,p+4), height = u32(capture,p+8);
            const auto layer = static_cast<std::uint8_t>(u32(capture,p+12));
            if (pitch != 640U || height != 220U) throw std::runtime_error("unexpected viewport");
            const auto object = p + 16U;
            const auto frame = std::to_integer<std::uint8_t>(capture[object+0x68U]);
            const auto left = static_cast<std::int32_t>(u32(capture,object+0x50U));
            const auto top = static_cast<std::int32_t>(u32(capture,object+0x54U));
            const auto descriptor = u32(capture, object + 0x3cU);
            const auto* bank = descriptor == active_descriptor ? active_bank : descriptor == hit_descriptor ? hit_bank : nullptr;
            if (!bank) throw std::runtime_error("unexpected effect descriptor");
            if (frame >= bank->frames.size()) throw std::runtime_error("invalid frame");
            const std::array<std::uint32_t, 4> ticks{529U, 530U, 538U, 545U};
            const std::array<std::uint8_t, 4> active_frames{0U, 1U, 5U, 8U};
            const std::array<std::uint8_t, 4> hit_frames{0U, 0U, 1U, 2U};
            bool found = false;
            for (std::size_t i = 0; i < ticks.size(); ++i) {
                if (tick == ticks[i] && frame == (bank == active_bank ? active_frames[i] : hit_frames[i])) {
                    ++tick_counts[i];
                    if (bank == active_bank) ++active_counts[i]; else ++hit_counts[i];
                    found = true; break;
                }
            }
            if (!found) throw std::runtime_error("unexpected tick or frame");
            std::vector<std::uint16_t> pixels(area), expected(area);
            std::memcpy(pixels.data(),capture.data()+p+144U,area*2U);
            std::memcpy(expected.data(),capture.data()+p+144U+area*2U,area*2U);
            const auto before = pixels;
            mcr::render::NativeVisibilityRuns runs;
            const mcr::render::NativeVisibilityRuns* cover = nullptr;
            if (argc >= 4) {
                const auto base = total * vis_size;
                const auto rows = u32(visibility, base + 4U);
                const auto clip_top = static_cast<std::int32_t>(u32(capture, object + 0x5cU));
                const auto clip_bottom = static_cast<std::int32_t>(u32(capture, object + 0x64U));
                if (u32(visibility, base) != tick || static_cast<std::uint8_t>(u32(visibility, base+8U)) != layer ||
                    clip_top < 0 || clip_bottom < clip_top || clip_bottom > bank->frames[frame].height ||
                    rows != static_cast<std::uint32_t>(clip_bottom - clip_top))
                    throw std::runtime_error("visibility header or clipping mismatch");
                runs.rows.resize(bank->frames[frame].height);
                for (std::size_t y = 0; y < rows; ++y) {
                    const auto row = base + 12U + y * 200U;
                    const auto count = u32(visibility, row), received = u32(visibility, row + 4U);
                    if (count > 32U || received < count * 6U) throw std::runtime_error("incomplete visibility row");
                    auto& out = runs.rows[static_cast<std::size_t>(clip_top) + y];
                    for (std::size_t i = 0; i < count; ++i) {
                        const auto span = row + 8U + i * 6U;
                        out.push_back({i16(visibility, span), i16(visibility, span + 2U),
                                       static_cast<std::uint16_t>(i16(visibility, span + 4U))});
                    }
                }
                cover = &runs;
            }
            auto unmasked = pixels;
            if (!mcr::render::composite_original_weapon_sprite(unmasked, 640, 220, bank->frames[frame], bank->palette, left, top, layer) ||
                !mcr::render::composite_original_weapon_sprite(pixels, 640, 220, bank->frames[frame], bank->palette, left, top, layer, cover))
                throw std::runtime_error("native compositor failed");
            std::size_t c = 0, m = 0, raw = 0;
            for (std::size_t i=0;i<area;++i) { c += before[i] != expected[i]; m += pixels[i] != expected[i]; raw += unmasked[i] != expected[i]; }
            std::cout << "tick=" << tick << " effect=" << (bank == active_bank ? 18 : 15) << " frame=" << unsigned(frame) << " layer=" << unsigned(layer) << " changed=" << c << " mismatches=" << m << " unmasked_mismatches=" << raw << '\n';
            ++total; changed += c; mismatches += m; unmasked_mismatches += raw;
        }
        std::cout << "records=" << total << " changed=" << changed << " mismatches=" << mismatches << " unmasked_mismatches=" << unmasked_mismatches << '\n';
        return tick_counts == std::array<unsigned, 4>{6U, 6U, 6U, 6U} &&
            active_counts == std::array<unsigned, 4>{2U, 2U, 2U, 2U} &&
            hit_counts == std::array<unsigned, 4>{4U, 4U, 4U, 4U} && changed > 0U && !mismatches ? 0 : 1;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 2; }
}
