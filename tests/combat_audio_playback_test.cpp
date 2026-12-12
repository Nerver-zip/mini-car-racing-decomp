// Offline playback of the MCR-13 combat cues through the race voice policy and the portable
// mixer (MCR-13 round 17). No assets, no SDL, no display: clips are synthetic, one per key,
// with a distinct waveform so a wrong key or a wrong clip cannot pass.
//
// Chain checked for each cue: the emitter (simulation::emit_*) -> the routing the viewer uses
// (route_cue_events / route_cue_events_with_volume) -> audio::race_one_shot_voice or
// audio::race_hazard_loop (the mixer parameters the viewer passes) -> AudioMixer::play -> an
// offline AudioMixer::mix render.
//
// The output rate is 22050 Hz, the clip rate, so one clip frame is one output frame and the
// expected samples are exact (interpolation at a whole position is the sample itself). The
// 48000 Hz device path resamples and is not compared here.
//
// Not covered: the viewer's own play_sound (SDL-bound), the SDL device callback, audible output,
// and any Original playback of keys 362, 368, 421, 382, 397, 400 or 409 (no Original audio log in
// the checkout carries them). Key 417 is checked against the Original's loop log in
// test_hazard_loop_matches_original_windows; the windows are constants transcribed from that log.

#include "mcr/audio/audio_clip.hpp"
#include "mcr/audio/audio_mixer.hpp"
#include "mcr/audio/combat_cues.hpp"
#include "mcr/audio/original_volume.hpp"
#include "mcr/audio/race_voice.hpp"
#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <map>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace audio = mcr::audio;
namespace sim = mcr::simulation;

namespace {

constexpr std::uint32_t output_rate = 22050U;
constexpr unsigned full_master = 100U;

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

// Deterministic, non-constant waveform per key, in [-0.5, 0.5).
audio::AudioClip synthetic_clip(std::uint16_t key, std::size_t frames) {
    audio::AudioClip clip{output_rate, 1U, {}};
    clip.samples.reserve(frames);
    for (std::size_t i = 0; i < frames; ++i) {
        const auto v = static_cast<std::uint32_t>((i * 7U + key * 13U) % 31U);
        clip.samples.push_back(static_cast<float>(v) / 31.0F - 0.5F);
    }
    return clip;
}

// Clip storage keyed by resource key; map nodes keep the addresses stable for the mixer.
std::map<std::uint16_t, audio::AudioClip>& clips() {
    static std::map<std::uint16_t, audio::AudioClip> table;
    return table;
}

const audio::AudioClip& clip_for(audio::SoundId id) {
    const auto key = static_cast<std::uint16_t>(id);
    auto found = clips().find(key);
    if (found == clips().end()) {
        found = clips().emplace(key, synthetic_clip(key, 40U + key % 17U)).first;
    }
    return found->second;
}

// Independent evaluation of the FUN_004429e0 table (trunc(1000*log2(i/255)) hundredths of dB),
// so the gain under test is checked against more than its own formula.
double table_gain_reference(unsigned index) {
    const double hundredths = std::trunc(1000.0 * std::log2(static_cast<double>(index) / 255.0));
    return std::pow(10.0, hundredths / 2000.0);
}

std::vector<float> render(audio::AudioMixer& mixer, std::size_t frames) {
    std::vector<float> out(frames * 2U);
    mixer.mix(out);
    return out;
}

// Plays one clip through the mixer and renders it. Each frame must equal sample * gain on both
// channels (pan 0), and the voice must end exactly at the clip length when it does not loop.
void check_one_shot(audio::AudioMixer& mixer, const audio::AudioClip& clip,
                    const audio::AudioMixer::Parameters& parameters, float expected_gain,
                    const char* label) {
    const int slot = mixer.play(clip, parameters);
    check(slot >= 0, label);
    if (slot < 0) return;
    const auto frames = clip.samples.size();
    const auto out = render(mixer, frames + 8U);
    bool exact = true;
    for (std::size_t i = 0; i < frames; ++i) {
        exact = exact && out[2U * i] == clip.samples[i] * expected_gain &&
                out[2U * i + 1U] == clip.samples[i] * expected_gain;
    }
    check(exact, label);
    bool silent_after = true;
    for (std::size_t i = frames; i < frames + 8U; ++i)
        silent_after = silent_after && out[2U * i] == 0.0F && out[2U * i + 1U] == 0.0F;
    check(silent_after, "one-shot is silent after its clip ends");
}

// Sink that mirrors the viewer's play_sound up to the mixer: the volume byte is the event's
// SetVolume byte when it has one, otherwise the queued level of the master volume.
struct Routed {
    audio::SoundId id{};
    std::uint64_t tick{};
    bool positional{};
    audio::AudioMixer::Parameters parameters{};
};

std::vector<Routed> route_to_one_shots(std::span<const sim::CombatCueEvent> events, unsigned master) {
    std::vector<Routed> routed;
    sim::route_cue_events_with_volume(events, [&](audio::SoundId id, std::uint64_t tick,
                                                  std::optional<std::array<float, 2U>> source,
                                                  std::optional<std::uint8_t> volume) {
        const unsigned level = volume ? *volume : audio::original_queued_level(master);
        const auto voice = audio::race_one_shot_voice(
            id, level, master, source, source.value_or(std::array<float, 2>{}));
        routed.push_back({id, tick, voice.positional, voice.parameters});
    });
    return routed;
}

void test_spark_reaches_mixer() {
    // FUN_0040d9b0 0x40e40f..0x40e46c: key 368 with SetVolume byte 113 from intensity 369.
    sim::CombatCueLog log;
    sim::emit_collision_spark_cue(&log, 468U, {1.5F, -2.0F}, 369);
    check(log.events().size() == 1U, "spark emits one event");
    const auto routed = route_to_one_shots(log.events(), full_master);
    check(routed.size() == 1U && routed[0].id == audio::SoundId::barrier && routed[0].tick == 468U,
          "spark routes to key 368 at its tick");
    if (routed.size() != 1U) return;
    check(routed[0].positional, "spark is a positional voice");
    check(!routed[0].parameters.loop && routed[0].parameters.priority == 0,
          "spark is a one-shot at priority 0");
    const float expected = static_cast<float>(table_gain_reference(113U));
    check(std::abs(routed[0].parameters.gain - expected) < 1e-6F,
          "spark gain is the table value of byte 113 at master 100");
    const auto event_gain = sim::collision_spark_gain(log.events()[0], full_master);
    check(event_gain && std::abs(*event_gain - routed[0].parameters.gain) < 1e-9F,
          "the viewer gain equals collision_spark_gain for the same byte");

    audio::AudioMixer mixer(output_rate);
    check_one_shot(mixer, clip_for(audio::SoundId::barrier), routed[0].parameters,
                   routed[0].parameters.gain, "spark sample reaches the mixer at gain 113");

    // Master 0 scales the same byte down to the table floor (-100 dB), not to a loud value.
    const auto muted = audio::race_one_shot_voice(audio::SoundId::barrier, 113U, 0U);
    check(muted.parameters.gain < 1e-4F, "master volume 0 silences the spark");
}

void test_tracked_segment_362_reaches_mixer() {
    // FUN_0040c9f0 0x40cc54..0x40ccf5: key 362 at the finish if rank < count - 1; SetVolume
    // trunc(255 / (1 + 2 * index / count)): 255 for index 0 and 153 for index 1 of 3 drivers.
    sim::CombatCueLog log;
    sim::emit_segment_tracked_cue(&log, 10U, {2.0F, 3.0F}, 0, 3);
    sim::emit_segment_tracked_cue(&log, 11U, {2.0F, 3.0F}, 1, 3);
    sim::emit_segment_tracked_cue(&log, 12U, {2.0F, 3.0F}, 2, 3);  // finish key 363, not an event
    check(log.events().size() == 2U, "tracked segment emits two records (the last index is finish)");
    if (log.events().size() != 2U) return;
    check(log.events()[0].volume && *log.events()[0].volume == 255U, "index 0 of 3 stores byte 255");
    check(log.events()[1].volume && *log.events()[1].volume == 153U, "index 1 of 3 stores byte 153");
    const auto routed = route_to_one_shots(log.events(), full_master);
    check(routed.size() == 2U && routed[0].id == audio::SoundId::segment_tracked &&
              routed[1].id == audio::SoundId::segment_tracked,
          "tracked segment routes to key 362 on each record");
    if (routed.size() != 2U) return;
    check(routed[0].positional && routed[1].positional, "tracked segment is positional");
    audio::AudioMixer mixer(output_rate);
    check_one_shot(mixer, clip_for(audio::SoundId::segment_tracked), routed[0].parameters,
                   static_cast<float>(table_gain_reference(255U)), "key 362 at byte 255 reaches the mixer");
    check_one_shot(mixer, clip_for(audio::SoundId::segment_tracked), routed[1].parameters,
                   static_cast<float>(table_gain_reference(153U)), "key 362 at byte 153 reaches the mixer");
}

// Start and stop ticks of the presenter for a list of type-2 hits. A hit arms the cooldown at 24
// after its step; otherwise it counts down by one per step. Returns the first start and the
// first stop tick over [0, end).
std::pair<std::optional<std::uint64_t>, std::optional<std::uint64_t>> hazard_window(
    const std::vector<std::uint64_t>& hits, std::uint64_t end) {
    sim::HazardLoopPresenter presenter;
    std::int32_t cooldown = 0;
    std::optional<std::uint64_t> start;
    std::optional<std::uint64_t> stop;
    for (std::uint64_t t = 0; t < end; ++t) {
        if (std::find(hits.begin(), hits.end(), t) != hits.end()) cooldown = 24;
        else if (cooldown > 0) --cooldown;
        const auto action = presenter.observe(true, cooldown);
        if (action == sim::HazardLoopPresenter::Action::start && !start) start = t;
        if (action == sim::HazardLoopPresenter::Action::stop && !stop) stop = t;
    }
    return {start, stop};
}

void test_hazard_loop_matches_original_windows() {
    // Original loop log of the type-2 pass-over run (analysis/raw/qa-harness/mcr13-r13-haz46-audio-a/
    // qa-io/audio_loops.txt, key 417 slot 4): flags 0x1 at every tick except 540..563 (0x20), so the
    // loop plays for 24 ticks after the hit at 539 and is stopped from 564 on.
    const auto pass_over = hazard_window({539U}, 710U);
    check(pass_over.first && *pass_over.first == 540U, "pass-over: loop starts at 540 (Original)");
    check(pass_over.second && *pass_over.second == 564U, "pass-over: loop stops at 564 (Original)");
    // Original log of the parked run (mcr13-r13-haz46-parked-a): 0x1 through 499, 0x20 from 500 to
    // the end of the log at 569. Hits at 499, 523 and 547 re-arm the cooldown before it expires.
    const auto parked = hazard_window({499U, 523U, 547U}, 570U);
    check(parked.first && *parked.first == 500U, "parked: loop starts at 500 (Original)");
    check(!parked.second, "parked: loop keeps playing to the end of the Original log (569)");
}

void test_hazard_loop_plays_and_wraps() {
    // Key 417 is a looping record at the car: the mixer must repeat the clip without a gap, and
    // stop only when the caller stops its slot.
    const auto& clip = clip_for(audio::SoundId::hazard_loop);
    const auto parameters = audio::race_hazard_loop(full_master);
    check(parameters.loop && parameters.priority == 1 && std::abs(parameters.gain - 1.0F) < 1e-7F,
          "hazard loop parameters: loop, priority 1, byte 255 at master 100");
    audio::AudioMixer mixer(output_rate);
    const int slot = mixer.play(clip, parameters);
    check(slot >= 0, "hazard loop reaches the mixer");
    if (slot < 0) return;
    const auto length = clip.samples.size();
    const auto out = render(mixer, 3U * length);
    bool wraps = true;
    for (std::size_t k = 0; k < 2U * length; ++k) wraps = wraps && out[2U * length + k] == out[k];
    check(wraps, "hazard loop repeats the clip exactly on each wrap");
    check(out[0] == clip.samples[0] && out[2U * (length - 1U)] == clip.samples[length - 1U],
          "hazard loop plays the clip at unit gain");
    mixer.stop(static_cast<std::size_t>(slot));
    const auto after = render(mixer, 16U);
    bool silent = true;
    for (const auto v : after) silent = silent && v == 0.0F;
    check(silent, "hazard loop is silent once its slot is stopped");
}

void test_terrain_impacts_reach_mixer() {
    // Ground expiry of weapon 1 plays 382; a weapon-0 ground expiry is a multi-variant row and
    // stays silent; a weapon-6 lifetime removal plays 397 (FUN_004125c0).
    using Expiry = sim::FunProjectileExpiry;
    const std::vector<sim::FunProjectileExpiryEvent> expired{
        {0U, 1, {1.0F, 2.0F, 0.0F}, Expiry::ground},
        {1U, 0, {3.0F, 4.0F, 0.0F}, Expiry::ground},
        {2U, 6, {5.0F, 6.0F, 0.0F}, Expiry::other},
    };
    sim::CombatCueLog log;
    sim::emit_terrain_expiry_cues(&log, expired, 77U);
    const auto routed = route_to_one_shots(log.events(), full_master);
    check(routed.size() == 2U, "two terrain impacts are audible (weapon 0 is silent)");
    if (routed.size() != 2U) return;
    check(routed[0].id == static_cast<audio::SoundId>(382) && routed[1].id == static_cast<audio::SoundId>(397),
          "terrain impacts route to 382 then 397 (lifetime)");
    check(routed[0].positional && routed[1].positional, "terrain impacts carry their source");
    const auto distant = audio::race_one_shot_voice(
        routed[0].id, 255, full_master, std::array{10.F, 0.F}, {0.F, 0.F});
    check(distant.positional && distant.parameters.gain == audio::original_table_gain(0),
          "distant shots start attenuated before the next mixer update");
    const auto finish = audio::race_one_shot_voice(audio::SoundId::finish, 255, full_master);
    const auto last = audio::race_one_shot_voice(
        audio::SoundId::finish, 255, full_master, std::array{2.F, 1.F});
    check(!finish.positional && last.positional && last.parameters.gain < finish.parameters.gain,
          "key 363 distinguishes unpositioned Time Trial from a Versus finisher");
    audio::AudioMixer mixer(output_rate);
    const float unit = static_cast<float>(table_gain_reference(audio::original_queued_level(full_master)));
    check_one_shot(mixer, clip_for(static_cast<audio::SoundId>(382)), routed[0].parameters, unit,
                   "terrain key 382 reaches the mixer at the queued level");
    check_one_shot(mixer, clip_for(static_cast<audio::SoundId>(397)), routed[1].parameters, unit,
                   "terrain key 397 reaches the mixer at the queued level");
}

void test_flag_pickup_421_reaches_mixer() {
    // FUN_0040fcd0 kind 23: key 421, unpositioned, queued at the master level (127 at master 50).
    sim::CombatCueLog log;
    sim::emit_single_cue(&log, audio::CombatCue::flag_pickup, 500U, std::nullopt);
    const unsigned master = 50U;
    const auto routed = route_to_one_shots(log.events(), master);
    check(routed.size() == 1U && routed[0].id == static_cast<audio::SoundId>(421),
          "flag pickup routes to key 421");
    if (routed.size() != 1U) return;
    check(!routed[0].positional, "flag pickup is unpositioned");
    const float expected = static_cast<float>(table_gain_reference(127U * master / 100U));
    check(std::abs(routed[0].parameters.gain - expected) < 1e-6F,
          "flag pickup gain is the queued level 127 through master 50");
    audio::AudioMixer mixer(output_rate);
    check_one_shot(mixer, clip_for(static_cast<audio::SoundId>(421)), routed[0].parameters,
                   routed[0].parameters.gain, "key 421 reaches the mixer at master 50");
}

} // namespace

int main() {
    test_spark_reaches_mixer();
    test_tracked_segment_362_reaches_mixer();
    test_hazard_loop_matches_original_windows();
    test_hazard_loop_plays_and_wraps();
    test_terrain_impacts_reach_mixer();
    test_flag_pickup_421_reaches_mixer();
    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "combat audio playback: all checks passed\n";
    return 0;
}
