#include "mcr/formats/asphalt_duell_msd.hpp"

#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

using namespace mcr::formats;

int main() {
    std::vector<std::byte> data(40);
    data[0] = std::byte{'M'}; data[1] = std::byte{'S'};
    data[2] = std::byte{'D'}; data[3] = std::byte{'0'};
    // The two length words precede the second payload, then the first.
    data.insert(data.end(), {std::byte{3}, {}, {}, {}, std::byte{2}, {}, {}, {},
                             std::byte{0xa1}, std::byte{0xa2},
                             std::byte{0xb1}, std::byte{0xb2}, std::byte{0xb3}});
    data.insert(data.end(), 8, std::byte{});
    auto parsed = parse_msd_container(data);
    const auto* container = std::get_if<MsdContainer>(&parsed);
    if (!container || container->chunks.size() != 1) return 1;
    const auto& c = container->chunks[0];
    if (c.first_offset != 50 || c.first_size != 3 || c.second_offset != 48 ||
        c.second_size != 2 || data[c.first_offset] != std::byte{0xb1} ||
        data[c.second_offset] != std::byte{0xa1}) return 2;
    auto check = [](const auto& bytes, MsdError error) {
        auto r = parse_msd_container(bytes);
        const auto* e = std::get_if<MsdError>(&r);
        return e && *e == error;
    };
    if (!check(std::span(data).first(39), MsdError::short_header)) return 3;
    auto bad = data; bad[0] = std::byte{'X'};
    if (!check(bad, MsdError::bad_magic)) return 4;
    if (!check(std::span(data).first(45), MsdError::truncated_chunk_header)) return 5;
    if (!check(std::span(data).first(50), MsdError::truncated_chunk)) return 6;
    if (!check(std::span(data).first(53), MsdError::missing_terminator)) return 7;
    bad = data; bad.push_back(std::byte{1});
    if (!check(bad, MsdError::trailing_bytes)) return 8;
    bad = data; bad[40] = std::byte{0xff}; bad[41] = std::byte{0xff};
    bad[42] = std::byte{0xff}; bad[43] = std::byte{0xff};
    if (!check(bad, MsdError::truncated_chunk)) return 9;
    const std::vector<std::byte> frames{std::byte{4}, {}, std::byte{1}, std::byte{2},
                                        std::byte{3}, {}, std::byte{3}};
    const auto frame_result = parse_msd_frames(frames);
    const auto* parsed_frames = std::get_if<std::vector<MsdFrame>>(&frame_result);
    if (!parsed_frames || parsed_frames->size() != 2 || (*parsed_frames)[0].offset != 0 ||
        (*parsed_frames)[0].size != 4 || (*parsed_frames)[1].offset != 4 ||
        (*parsed_frames)[1].size != 3) return 10;
    auto truncated = frames; truncated.pop_back();
    const auto truncated_result = parse_msd_frames(truncated);
    const auto* frame_error = std::get_if<MsdFrameError>(&truncated_result);
    if (!frame_error || *frame_error != MsdFrameError::invalid_length) return 11;
    truncated = {std::byte{1}};
    const auto short_result = parse_msd_frames(truncated);
    frame_error = std::get_if<MsdFrameError>(&short_result);
    if (!frame_error || *frame_error != MsdFrameError::truncated_length) return 12;
    truncated = {std::byte{0}, std::byte{0}};
    const auto zero_result = parse_msd_frames(truncated);
    frame_error = std::get_if<MsdFrameError>(&zero_result);
    if (!frame_error || *frame_error != MsdFrameError::invalid_length) return 13;
    return 0;
}
