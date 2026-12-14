#include "mcr/app/championship_ending.hpp"
#include "mcr/formats/asphalt_duell_msd.hpp"
#include "mcr/formats/asphalt_duell_msd_decoder.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/audio/audio_clip.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <span>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

int main(int argc, char** argv) {
    // With a reference, compare every decoded pixel in order. Normal CTest
    // only needs the local DAT and the two original fingerprints below.
    if (argc != 2 && argc != 4) return 1;
    const std::string_view selected = argc == 4 ? argv[2] : "";
    if (argc == 4 && selected != "358" && selected != "359") return 1;
    std::ifstream reference;
    if (argc == 4) {
        reference.open(argv[3], std::ios::binary);
        if (!reference) return 1;
    }
    std::ifstream file(argv[1], std::ios::binary | std::ios::ate);
    if (!file) return 1;
    const auto size = file.tellg();
    if (size < 0) return 1;
    file.seekg(0);
    std::array<std::byte, mcr::formats::datfile_index_size> bytes{};
    file.read(reinterpret_cast<char*>(bytes.data()), bytes.size());
    if (!file) return 1;
    const auto index_result = mcr::formats::parse_datfile_index(bytes, static_cast<std::uint64_t>(size));
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&index_result);
    if (!index) return 1;
    for (const auto [id, expected] : {std::pair{358U, 183U}, std::pair{359U, 104U}}) {
        if (!selected.empty() && selected != (id == 358U ? "358" : "359")) continue;
        const auto extent = index->entry(id);
        if (!extent) return 1;
        std::vector<std::byte> data(extent->length);
        file.seekg(extent->offset);
        file.read(reinterpret_cast<char*>(data.data()), data.size());
        if (!file) return 1;
        const auto parsed = mcr::formats::parse_msd_container(data);
        const auto* container = std::get_if<mcr::formats::MsdContainer>(&parsed);
        if (!container || container->chunks.size() != expected) return 1;
        if (id == mcr::app::championship_ending_resource_id &&
            !mcr::app::valid_championship_movie(container->header)) return 1;
        std::size_t total_frames = 0;
        constexpr std::array<std::size_t, 5U> frames_to_inspect{
            0U, 100U, 300U, 600U, 1200U};
        std::array<bool, frames_to_inspect.size()> inspected_samples{};
        constexpr std::size_t width = 320, height = 168;
        std::array<std::uint8_t, width * height * 2> original{};
        // FNV-1a of every output word, little-endian. The expected value comes
        // from the original routines (analysis/scripts/mcr_msd_oracle.py).
        std::uint64_t fingerprint = 0xcbf29ce484222325ULL;
        for (const auto& chunk : container->chunks) {
            if (chunk.second_size != 88'200) return 1;
            const auto pcm = std::span<const std::byte>(data).subspan(
                chunk.second_offset, chunk.second_size);
            const auto clip = mcr::audio::decode_pcm_s16le(pcm, 22'050, 2);
            if (!clip || clip->samples.size() != 44'100) {
                std::cerr << "entry " << id << " PCM record " << total_frames / 20U
                          << " did not decode as one second of stereo audio\n";
                return 1;
            }
            for (std::size_t i = 0; i < clip->samples.size(); ++i) {
                const auto word = std::to_integer<unsigned>(pcm[2*i]) |
                                  (std::to_integer<unsigned>(pcm[2*i+1]) << 8U);
                const auto sample = static_cast<int>(clip->samples[i] * 32768.0F);
                if (static_cast<std::uint16_t>(sample) != word) return 1;
            }
            const auto payload = std::span<const std::byte>(data).subspan(
                chunk.first_offset, chunk.first_size);
            const auto frames = mcr::formats::parse_msd_frames(payload);
            const auto* parsed_frames = std::get_if<std::vector<mcr::formats::MsdFrame>>(&frames);
            if (!parsed_frames || parsed_frames->empty() || parsed_frames->size() > 20) return 1;
            for (const auto& frame : *parsed_frames) {
                const auto encoded_frame = payload.subspan(frame.offset, frame.size);
                const auto decoded_frame = mcr::formats::decode_msd_intro_frame(
                    encoded_frame);
                const auto* image =
                    std::get_if<mcr::formats::MsdDecodedFrame>(&decoded_frame);
                if (image == nullptr || image->rgb565.size() != width * height) {
                    std::cerr << "entry " << id << " frame " << total_frames
                              << " did not produce a complete RGB565 frame (decode error ";
                    if (image == nullptr) {
                        std::cerr << static_cast<int>(std::get<mcr::formats::MsdDecodeError>(
                            decoded_frame));
                    }
                    std::cerr << ")\n";
                    return 1;
                }
                if (reference.is_open() &&
                    !reference.read(reinterpret_cast<char*>(original.data()), original.size())) {
                    std::cerr << "truncated reference at frame " << total_frames << '\n';
                    return 1;
                }
                for (std::size_t pixel = 0; pixel < image->rgb565.size(); ++pixel) {
                    const auto word = image->rgb565[pixel];
                    if (reference.is_open() &&
                        word != (original[2*pixel] | (original[2*pixel+1] << 8))) {
                        std::cerr << "entry " << id << " frame " << total_frames << " differs at "
                                  << pixel % width << ',' << pixel / width << '\n';
                        return 1;
                    }
                    fingerprint = (fingerprint ^ (word & 0xffU)) * 0x100000001b3ULL;
                    fingerprint = (fingerprint ^ (word >> 8U)) * 0x100000001b3ULL;
                }
                if (id == 358U) {
                    for (std::size_t sample = 0U;
                         sample < frames_to_inspect.size(); ++sample) {
                        if (total_frames != frames_to_inspect[sample]) continue;
                        if (image->rgb565.front() == 0U || image->rgb565.back() == 0U) {
                            std::cerr << "entry 358 sampled frame " << total_frames
                                      << " has an empty output corner\n";
                            return 1;
                        }
                        inspected_samples[sample] = true;
                    }
                }
                ++total_frames;
            }
        }
        if (total_frames != (id == 358 ? 3650U : 2079U)) return 1;
        if (reference.is_open() && reference.peek() != std::char_traits<char>::eof()) {
            std::cerr << "trailing reference pixels\n";
            return 1;
        }
        const auto expected_pixels = id == 358U ? 0xb03e2ba4bf06a977ULL : 0xf139b774c02b63a3ULL;
        if (fingerprint != expected_pixels) {
            std::cerr << "entry " << id << " output differs from the original decoder\n";
            return 1;
        }
        if (id == 358U) {
            for (std::size_t sample = 0U; sample < inspected_samples.size(); ++sample) {
                if (!inspected_samples[sample]) return 1;
            }
        }
        std::cout << "entry " << id << ": " << container->chunks.size() << " records, "
                  << total_frames << " frames\n";
    }
}
