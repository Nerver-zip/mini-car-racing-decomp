// Replays the original machine-gun line draw (FUN_00437750 -> FUN_004377a0 / FUN_004379a0)
// natively and compares it with the original's raster after the call.
//
// Inputs (written by the QA shim under qa-io/):
//   fun_line_pixels.bin  per call: head {tick, call, pitch, width, height, framebuffer} (24 B),
//                        object (0x100 B), height rows of {u32 run pointer, 128 B run data},
//                        raster before (pitch*height*2 B), raster after (pitch*height*2 B).
//   fun_line_dda.bin     per DDA entry (0x437794): head {tick, call, pitch, width, height, 0},
//                        object (0x100 B, post-clip), rows as above (no rasters).
//
// The segment is rebuilt from the DDA-time object: base = +0x74/+0x78, P1 = base + (+0x44/+0x48),
// P2 = base + (+0x3c/+0x40); masks at +0x1c/+0x1e/+0x20, colour words at +0x7c/+0x80/+0x84.
// Usage: fun-line-verify <fun_line_pixels.bin> <fun_line_dda.bin> [--no-visibility]
// Visibility runs are not replayed yet: samples are drawn unconditionally, so any mismatch
// that sits on a hidden sample is reported as a mismatch and must be read with that in mind.
#include "mcr/render/fun_tracer_line.hpp"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace {

constexpr std::size_t kHeadBytes = 24U;
constexpr std::size_t kObjectBytes = 0x100U;
constexpr std::size_t kRunEntryBytes = 4U + 128U;

std::uint32_t u32(const std::vector<std::byte>& b, std::size_t p) {
    std::uint32_t v = 0;
    std::memcpy(&v, b.data() + p, 4);
    return v;
}

std::int32_t i32(const std::vector<std::byte>& b, std::size_t p) {
    return static_cast<std::int32_t>(u32(b, p));
}

std::uint16_t u16(const std::vector<std::byte>& b, std::size_t p) {
    std::uint16_t v = 0;
    std::memcpy(&v, b.data() + p, 2);
    return v;
}

mcr::render::OriginalTracerLine line_from_object(const std::vector<std::byte>& file, std::size_t obj) {
    mcr::render::OriginalTracerLine line{};
    line.base_x = i32(file, obj + 0x74U);
    line.base_y = i32(file, obj + 0x78U);
    line.p1_x = line.base_x + i32(file, obj + 0x44U);
    line.p1_y = line.base_y + i32(file, obj + 0x48U);
    line.p2_x = line.base_x + i32(file, obj + 0x3cU);
    line.p2_y = line.base_y + i32(file, obj + 0x40U);
    line.mask_r = u16(file, obj + 0x1cU);
    line.mask_g = u16(file, obj + 0x1eU);
    line.mask_b = u16(file, obj + 0x20U);
    line.colour_r = u16(file, obj + 0x7cU);
    line.colour_g = u16(file, obj + 0x80U);
    line.colour_b = u16(file, obj + 0x84U);
    return line;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: fun-line-verify <fun_line_pixels.bin> <fun_line_dda.bin>\n";
        return 2;
    }
    const auto read = [](const char* path) {
        std::ifstream f(path, std::ios::binary);
        const std::vector<char> raw{std::istreambuf_iterator<char>(f), {}};
        std::vector<std::byte> out(raw.size());
        std::memcpy(out.data(), raw.data(), raw.size());
        return out;
    };
    if (!std::ifstream(argv[1]) || !std::ifstream(argv[2])) {
        std::cout << "SKIP: local Original capture not present\n";
        return 77;
    }
    const auto pixels = read(argv[1]);
    const auto dda = read(argv[2]);

    // DDA records keyed by call index (the object after the course-run routine).
    std::map<std::uint32_t, std::size_t> dda_by_call;
    for (std::size_t p = 0; p + kHeadBytes + kObjectBytes <= dda.size();) {
        const auto height = u32(dda, p + 16);
        const auto call = u32(dda, p + 4);
        dda_by_call[call] = p + kHeadBytes;
        p += kHeadBytes + kObjectBytes + height * kRunEntryBytes;
    }

    std::size_t calls = 0, matched = 0, changed = 0, mismatches = 0, skipped = 0;
    for (std::size_t p = 0; p + kHeadBytes + kObjectBytes <= pixels.size();) {
        const auto pitch = u32(pixels, p + 8);
        const auto width = u32(pixels, p + 12);
        const auto height = u32(pixels, p + 16);
        const auto call = u32(pixels, p + 4);
        const std::size_t rows = kHeadBytes + kObjectBytes + height * kRunEntryBytes;
        const std::size_t raster_bytes = static_cast<std::size_t>(pitch) * height * 2U;
        if (p + rows + 2 * raster_bytes > pixels.size()) break;
        ++calls;
        const auto found = dda_by_call.find(call);
        if (found == dda_by_call.end()) {
            ++skipped;
        } else {
            ++matched;
            const auto line = line_from_object(dda, found->second);
            const std::size_t before_at = p + rows, after_at = before_at + raster_bytes;
            std::vector<std::uint16_t> before(static_cast<std::size_t>(pitch) * height);
            std::vector<std::uint16_t> after(before.size());
            std::memcpy(before.data(), pixels.data() + before_at, raster_bytes);
            std::memcpy(after.data(), pixels.data() + after_at, raster_bytes);
            std::vector<std::uint16_t> replay(before);
            mcr::render::draw_original_tracer_line(replay, static_cast<std::int32_t>(pitch),
                                                   static_cast<std::int32_t>(width),
                                                   static_cast<std::int32_t>(height), 0, line);
            for (std::size_t i = 0; i < before.size(); ++i) {
                if (before[i] != after[i]) ++changed;
                if (replay[i] != after[i]) ++mismatches;
            }
        }
        p += rows + 2 * raster_bytes;
    }
    std::cout << "calls=" << calls << " matched_dda=" << matched << " skipped=" << skipped
              << " original_changed_pixels=" << changed << " mismatches=" << mismatches << '\n';
    return (calls && matched && !mismatches && changed) ? 0 : 1;
}
