// Asset-gated (MCR-13 round 17): the combat sound resources of the canonical datfile.dat decode
// to the clips the race voice policy plays, and the offline mixer reproduces them at the gain
// that policy assigns. Run through analysis/scripts/run_canonical_dat_asset_test.py, which checks
// the archive SHA-256 first. The resource lengths and FNV-1a 64 hashes below are pins of the
// canonical archive's raw bytes (regression values, not Original playback evidence).
#include "mcr/audio/audio_clip.hpp"
#include "mcr/audio/audio_mixer.hpp"
#include "mcr/audio/combat_cues.hpp"
#include "mcr/audio/original_volume.hpp"
#include "mcr/audio/race_voice.hpp"
#include "mcr/formats/datfile_index.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace audio = mcr::audio;

namespace {

constexpr int skip_code = 77;
constexpr std::uint32_t output_rate = 22050U;

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

struct Pin {
    std::uint16_t key;
    std::uint32_t length;
    std::uint64_t fnv1a;
};

// Resource extents of the canonical archive; the hashes cover the raw resource bytes.
constexpr std::array<Pin, 10> pins{{
    {362, 41692U, 0xf112953743acd3fdULL},
    {365, 24319U, 0x3027f860f4dd3d7fULL},
    {370, 33856U, 0xde64512da526727dULL},
    {368, 8158U, 0x3a33cbf51d7dba6cULL},
    {382, 16010U, 0xbf93a1135748f665ULL},
    {397, 6082U, 0xe18223e9d5cfc315ULL},
    {400, 3567U, 0xb7c9f27cb7641a0bULL},
    {409, 11775U, 0x74a10af8702b7ffbULL},
    {417, 17245U, 0x0667382442072ea0ULL},
    {421, 42452U, 0xe7f16aa947ff2c55ULL},
}};

std::uint64_t fnv1a(std::span<const std::byte> bytes) {
    std::uint64_t hash = 0xcbf29ce484222325ULL;
    for (const auto b : bytes) {
        hash ^= std::to_integer<std::uint8_t>(b);
        hash *= 0x100000001b3ULL;
    }
    return hash;
}

double table_gain_reference(unsigned index) {
    const double hundredths = std::trunc(1000.0 * std::log2(static_cast<double>(index) / 255.0));
    return std::pow(10.0, hundredths / 2000.0);
}

std::vector<float> render(audio::AudioMixer& mixer, std::size_t frames) {
    std::vector<float> out(frames * 2U);
    mixer.mix(out);
    return out;
}

// One-shot: every rendered frame equals the decoded sample times the policy gain, then silence.
void check_one_shot(audio::AudioMixer& mixer, const audio::AudioClip& clip,
                    const audio::AudioMixer::Parameters& parameters, const char* label) {
    const int slot = mixer.play(clip, parameters);
    check(slot >= 0, label);
    if (slot < 0) return;
    const auto frames = clip.samples.size();
    const auto out = render(mixer, frames + 4U);
    bool exact = true;
    for (std::size_t i = 0; i < frames; ++i) {
        exact = exact && out[2U * i] == clip.samples[i] * parameters.gain &&
                out[2U * i + 1U] == clip.samples[i] * parameters.gain;
    }
    check(exact, label);
    bool silent = true;
    for (std::size_t i = frames; i < frames + 4U; ++i)
        silent = silent && out[2U * i] == 0.0F && out[2U * i + 1U] == 0.0F;
    check(silent, "one-shot ends with its clip");
}

// Decodes the resource at `key` from the archive and checks its extent, length and hash.
std::optional<audio::AudioClip> load_checked(std::ifstream& file, const mcr::formats::DatfileIndex& index,
                                             const Pin& pin) {
    const auto extent = index.entry(pin.key);
    if (!extent || extent->length != pin.length) {
        std::cerr << "FAIL: key " << pin.key << " extent does not match the pinned length\n";
        ++failures;
        return std::nullopt;
    }
    std::vector<std::byte> bytes(extent->length);
    file.clear();
    file.seekg(static_cast<std::streamoff>(extent->offset), std::ios::beg);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (file.gcount() != static_cast<std::streamsize>(bytes.size())) {
        std::cerr << "FAIL: key " << pin.key << " could not be read\n";
        ++failures;
        return std::nullopt;
    }
    if (fnv1a(bytes) != pin.fnv1a) {
        std::cerr << "FAIL: key " << pin.key << " hash differs from the canonical pin\n";
        ++failures;
    }
    auto clip = audio::decode_original_pcm_u8(bytes);
    check(clip.sample_rate == 22050U && clip.channels == 1U && clip.samples.size() == pin.length,
          "decoded clip is 22050 Hz mono with one sample per byte");
    check(std::any_of(clip.samples.begin(), clip.samples.end(), [](float v) { return v != 0.0F; }),
          "decoded clip is not silent");
    return clip;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: combat_audio_asset_test DATFILE\n";
        return 1;
    }
    const std::filesystem::path path(argv[1]);
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) {
        std::cerr << "SKIP: datfile.dat missing: " << path.string() << '\n';
        return skip_code;
    }
    const auto archive_size = std::filesystem::file_size(path, error);
    std::ifstream file(path, std::ios::binary);
    if (error || !file) {
        std::cerr << "FAIL: could not open " << path.string() << '\n';
        return 1;
    }
    std::vector<std::byte> index_bytes(mcr::formats::datfile_index_size);
    file.read(reinterpret_cast<char*>(index_bytes.data()),
              static_cast<std::streamsize>(index_bytes.size()));
    if (file.gcount() != static_cast<std::streamsize>(index_bytes.size())) {
        std::cerr << "FAIL: datfile index is truncated\n";
        return 1;
    }
    const auto parsed = mcr::formats::parse_datfile_index(index_bytes, archive_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (index == nullptr) {
        std::cerr << "FAIL: datfile index failed bounds validation\n";
        return 1;
    }

    // The live resolver now preloads all eleven machine-gun impact variants.
    // Verify that each canonical archive entry is present and decodable.
    for (std::uint16_t key = 384U; key <= 394U; ++key) {
        const auto extent = index->entry(key);
        if (!extent || extent->length == 0U || extent->length > 8U * 1024U * 1024U) {
            check(false, "machine-gun impact resource has a bounded nonempty extent");
            continue;
        }
        std::vector<std::byte> bytes(extent->length);
        file.clear();
        file.seekg(static_cast<std::streamoff>(extent->offset), std::ios::beg);
        file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (file.gcount() != static_cast<std::streamsize>(bytes.size())) {
            check(false, "machine-gun impact resource is readable");
            continue;
        }
        const auto clip = audio::decode_original_pcm_u8(bytes);
        check(!clip.samples.empty() && clip.sample_rate == 22050U,
              "machine-gun impact resource decodes as original PCM");
    }

    std::optional<audio::AudioClip> spark, segment, hazard, flag, terrain_382, terrain_397;
    std::optional<audio::AudioClip> engine, skid;
    for (const auto& pin : pins) {
        auto clip = load_checked(file, *index, pin);
        if (!clip) continue;
        switch (pin.key) {
        case 370: engine = std::move(clip); break;
        case 365: skid = std::move(clip); break;
        case 368: spark = std::move(clip); break;
        case 362: segment = std::move(clip); break;
        case 417: hazard = std::move(clip); break;
        case 421: flag = std::move(clip); break;
        case 382: terrain_382 = std::move(clip); break;
        case 397: terrain_397 = std::move(clip); break;
        default: break;
        }
    }
    if (!engine || !skid || !spark || !segment || !hazard || !flag || !terrain_382 || !terrain_397) {
        std::cerr << failures << " check(s) failed while loading the sound resources\n";
        return 1;
    }

    audio::AudioMixer mixer(output_rate);
    // Exercise the same request keys, pitch and level as the race viewer.
    audio::RaceAudioControls controls;
    audio::RaceLoopInputs input;
    input.nominal_speed = 2.0F;
    input.slip = 30.0F;
    const auto voices = audio::race_vehicle_loops(controls.step(input), false, 100, {}, {}, true);
    check(voices[0].active && voices[0].id == audio::SoundId::engine_loop &&
          voices[1].active && voices[1].id == audio::SoundId::skid_loop, "drift activates engine and tires");
    for (const auto& v : voices) {
        if (!v.active) continue;
        const bool motor = static_cast<unsigned>(v.id) == 370U;
        const auto& clip = motor ? *engine : *skid;
        check(motor || static_cast<unsigned>(v.id) == 365U, "only engine and tires during drift");
        check(v.parameters.loop && mixer.play(clip, v.parameters) >= 0, "vehicle loop reaches mixer");
        const auto out = render(mixer, 4096U);
        const double step = motor ? 13913.0F / 22050.0F : 1.0F;
        const double gain = table_gain_reference(motor ? 104U : 107U);
        bool matches = true;
        for (std::size_t i = 0; i < out.size() / 2; ++i) {
            const auto k = static_cast<std::size_t>(step * i);
            const auto expected = std::lerp(clip.samples[k], clip.samples[k + 1], step * i - k) * gain;
            matches = matches && std::abs(out[2*i] - expected) < 1e-6 && out[2*i] == out[2*i + 1];
        }
        check(matches, motor ? "370 at idle speed" : "365 at tire speed");
        mixer.clear();
    }
    // Eight synchronized Stallions. Neither local pitch nor level changes
    // when nearby opponents share their copy of the same engine recording.
    std::array<audio::RaceVehicleLoops, 7> opponents{};
    for (std::size_t i = 0; i < opponents.size(); ++i)
        opponents[i] = audio::race_vehicle_loops(controls.step(input), false, 100, {},
                                                 {0.2F * (i + 1), 0.0F}, false);
    const float nearest = opponents[0][0].parameters.gain;
    const float ratio = nearest / opponents.back()[0].parameters.gain;
    audio::balance_opponent_loops(opponents);
    check(std::abs(opponents[0][0].parameters.gain / opponents.back()[0].parameters.gain
                   - ratio) < 1e-5F, "remote engine distance ratios are preserved");
    check(mixer.play(*engine, voices[0].parameters) >= 0, "player engine starts");
    for (const auto& driver : opponents)
        check(mixer.play(*engine, driver[0].parameters) >= 0, "opponent engine starts");
    const auto grid = render(mixer, engine->samples.size());
    const auto peak = nearest + voices[0].parameters.gain;
    check(std::all_of(grid.begin(), grid.end(), [peak](float v) {
        return std::abs(v) <= peak + 1e-6F;
    }), "synchronized grid stays within local plus nearest engine gain");
    mixer.clear();
    // Spark: byte 113 at master 100, positional, unattenuated at the listener.
    const auto spark_voice = audio::race_one_shot_voice(audio::SoundId::barrier, 113U, 100U);
    check(std::abs(spark_voice.parameters.gain - static_cast<float>(table_gain_reference(113U))) < 1e-6F,
          "spark gain is the table value of byte 113");
    check_one_shot(mixer, *spark, spark_voice.parameters, "spark 368 reaches the mixer at byte 113");

    // Tracked segment 362: byte 153 (index 1 of 3 laps).
    const auto segment_voice = audio::race_one_shot_voice(audio::SoundId::segment_tracked, 153U, 100U);
    check_one_shot(mixer, *segment, segment_voice.parameters, "tracked segment 362 reaches the mixer at byte 153");

    // Flag 421: unpositioned, queued at master 50 (byte 127, table index 63).
    const auto flag_voice = audio::race_one_shot_voice(static_cast<audio::SoundId>(421),
                                                       audio::original_queued_level(50U), 50U);
    check(!flag_voice.positional &&
              std::abs(flag_voice.parameters.gain - static_cast<float>(table_gain_reference(63U))) < 1e-6F,
          "flag gain is the queued level at master 50 without attenuation");
    check_one_shot(mixer, *flag, flag_voice.parameters, "flag 421 reaches the mixer at master 50");

    // Terrain impacts at the queued level (unpositioned, unit gain at master 100).
    const auto terrain_voice_382 = audio::race_one_shot_voice(static_cast<audio::SoundId>(382), 255U, 100U);
    const auto terrain_voice_397 = audio::race_one_shot_voice(static_cast<audio::SoundId>(397), 255U, 100U);
    check_one_shot(mixer, *terrain_382, terrain_voice_382.parameters, "terrain 382 reaches the mixer");
    check_one_shot(mixer, *terrain_397, terrain_voice_397.parameters, "terrain 397 reaches the mixer");

    // Hazard loop 417: the decoded clip repeats exactly and stops when its slot is stopped.
    const auto loop = audio::race_hazard_loop(100U);
    const int slot = mixer.play(*hazard, loop);
    check(slot >= 0 && loop.loop, "hazard loop 417 reaches the mixer as a looping voice");
    if (slot >= 0) {
        const auto length = hazard->samples.size();
        const auto out = render(mixer, 3U * length);
        bool wraps = true;
        for (std::size_t k = 0; k < 2U * length; ++k) wraps = wraps && out[2U * length + k] == out[k];
        check(wraps, "hazard loop 417 repeats the decoded clip on each wrap");
        check(out[0] == hazard->samples[0] && out[2U * (length - 1U)] == hazard->samples[length - 1U],
              "hazard loop 417 plays the decoded clip at unit gain");
        mixer.stop(static_cast<std::size_t>(slot));
        const auto after = render(mixer, 8U);
        bool silent = true;
        for (const auto v : after) silent = silent && v == 0.0F;
        check(silent, "hazard loop 417 is silent once stopped");
    }

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "combat audio asset: " << pins.size() << " canonical resources decoded and mixed\n";
    return 0;
}
