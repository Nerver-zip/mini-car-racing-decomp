// Compare captured original type-1 weapon sprite draws with the native sprite
// compositor using original backgrounds, origin, frame and local DAT resource.
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/formats/asphalt_duell_course.hpp"
#include <bit>
#include <cstring>
#include <string_view>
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
    const bool plasma = argc > 1 && std::string_view(argv[1]) == "--plasma";
    const bool fragment = argc > 1 && std::string_view(argv[1]) == "--fragment";
    if (plasma || fragment) { ++argv; --argc; }
    if (argc != 3 && argc != 4 && argc != 7) { std::cerr << "usage: verifier [--plasma|--fragment] sprite-pixels.bin dat357.bin [visibility.bin [course.bin telemetry.bin shots.bin]]\n"; return 2; }
    try {
        const auto capture = read(argv[1]), resource = read(argv[2]);
        // Bank 1 (52048) is Plasma; bank 2 (55067, one 8x7 frame) is the cluster fragment (weapon 9).
        const std::size_t bank_offset = plasma ? 52048U : fragment ? 55067U : 55695U;
        if (resource.size() <= bank_offset) throw std::runtime_error("short DAT 357 resource");
        const auto parsed = mcr::formats::parse_bm15_sprite_bank(std::span{resource}.subspan(bank_offset));
        const auto* bank = std::get_if<mcr::formats::Bm15SpriteBank>(&parsed);
        if (!bank || bank->frames.size() != (plasma || fragment ? 1U : 6U)) throw std::runtime_error("projectile bank unavailable");
        constexpr std::size_t area = 640U * 220U, recsize = 16U + 128U + area * 4U;
        if (capture.empty() || capture.size() % recsize) throw std::runtime_error("capture size mismatch");
        constexpr std::size_t vis_size = 12U + 256U * 200U;
        const auto visibility = argc >= 4 ? read(argv[3]) : std::vector<std::byte>{};
        if (argc >= 4 && visibility.size() != capture.size() / recsize * vis_size)
            throw std::runtime_error("visibility capture size mismatch");
        std::size_t total = 0, changed = 0, mismatches = 0, unmasked_mismatches = 0;
        const auto course = argc == 7 ? read(argv[4]) : std::vector<std::byte>{};
        const auto telemetry = argc == 7 ? read(argv[5]) : std::vector<std::byte>{};
        const auto shots = argc == 7 ? read(argv[6]) : std::vector<std::byte>{};
        std::optional<mcr::render::NativeVisibilityMap> map;
        std::array<float, 2U> offsets{};
        if (argc == 7) {
            map = mcr::render::decode_native_visibility_map(course);
            const auto parsed_course = mcr::formats::decode_asphalt_duell_course_payload(course);
            const auto* payload = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&parsed_course);
            if (!map || !payload || telemetry.size() % 256U || shots.size() % 472U)
                throw std::runtime_error("invalid native visibility inputs");
            offsets = {std::bit_cast<float>(payload->metadata_words[0]), std::bit_cast<float>(payload->metadata_words[1])};
        }
        std::size_t native_records = 0, native_mismatches = 0, native_raw_mismatches = 0;
        for (std::size_t p = 0; p < capture.size(); p += recsize) {
            const auto tick = u32(capture,p), pitch = u32(capture,p+4), height = u32(capture,p+8);
            const auto layer = static_cast<std::uint8_t>(u32(capture,p+12));
            if (pitch != 640U || height != 220U) throw std::runtime_error("unexpected viewport");
            const auto object = p + 16U;
            const auto frame = std::to_integer<std::uint8_t>(capture[object+0x68U]);
            const auto left = static_cast<std::int32_t>(u32(capture,object+0x50U));
            const auto top = static_cast<std::int32_t>(u32(capture,object+0x54U));
            if (frame >= bank->frames.size()) throw std::runtime_error("invalid frame");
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
            if (argc == 7) {
                std::size_t t = 0, s = 0;
                while (t < telemetry.size() && u32(telemetry, t + 0xe4U) != tick) t += 256U;
                while (s < shots.size() && u32(shots, s) != tick) s += 472U;
                if (t == telemetry.size() || s == shots.size() || u32(shots, s + 8U) == 0U) {
                    std::cout << "native tick=" << tick << " skipped=missing_telemetry_or_projectile\n";
                } else {
                const auto cx = static_cast<std::int32_t>(u32(telemetry, t + 0xdcU));
                const auto cy = static_cast<std::int32_t>(u32(telemetry, t + 0xe0U));
                const auto sp = s + 88U;
                const auto projected = mcr::render::project_original_race_world_point(
                    {std::bit_cast<float>(u32(shots, sp)), std::bit_cast<float>(u32(shots, sp+4U)),
                     std::bit_cast<float>(u32(shots, sp+8U))}, mcr::render::original_race_camera_matrix(), offsets);
                if (projected && (*projected)[0] - cx + bank->frames[frame].x_offset == left &&
                    (*projected)[1] - cy + bank->frames[frame].y_offset == top) {
                    const auto built = mcr::render::build_native_visibility_runs(map->grid(),
                        {left, top, left + bank->frames[frame].width, top + bank->frames[frame].height}, cx, cy);
                    const auto* native = std::get_if<mcr::render::NativeVisibilityRuns>(&built);
                    if (!native) throw std::runtime_error("native visibility build failed");
                    auto native_pixels = before;
                    if (!mcr::render::composite_original_weapon_sprite(native_pixels, 640, 220,
                            bank->frames[frame], bank->palette, left, top, layer, native))
                        throw std::runtime_error("native visibility compositor failed");
                    std::size_t n = 0;
                    for (std::size_t i = 0; i < area; ++i) n += native_pixels[i] != expected[i];
                    std::cout << "native tick=" << tick << " mismatches=" << n << '\n';
                    ++native_records; native_mismatches += n; native_raw_mismatches += raw;
                } else std::cout << "native tick=" << tick << " skipped=other_view_or_origin_mismatch\n";
                }
            }
            std::cout << "tick=" << tick << " frame=" << unsigned(frame) << " layer=" << unsigned(layer) << " changed=" << c << " mismatches=" << m << " unmasked_mismatches=" << raw << '\n';
            ++total; changed += c; mismatches += m; unmasked_mismatches += raw;
        }
        std::cout << "records=" << total << " changed=" << changed << " mismatches=" << mismatches << " unmasked_mismatches=" << unmasked_mismatches << '\n';
        if (argc == 7) std::cout << "native_records=" << native_records << " native_mismatches=" << native_mismatches << " native_unmasked_mismatches=" << native_raw_mismatches << '\n';
        return changed && !mismatches && (argc != 7 || (native_records && native_raw_mismatches && !native_mismatches)) ? 0 : 1;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 2; }
}
