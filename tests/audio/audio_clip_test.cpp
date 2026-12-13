#include "mcr/audio/audio_clip.hpp"
#include "mcr/audio/audio_mixer.hpp"
#include "mcr/audio/race_audio_controls.hpp"
#include "mcr/audio/race_voice.hpp"
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

int main() {
    using namespace mcr::audio;
    RecordSoundSchedule finish;
    assert(!finish.finish(4770, 3230, 3229));
    assert(!finish.due(3229) && finish.due(3230));
    assert(finish.consume(3230, 24886));
    assert(!finish.due(3300) && finish.due(3301));
    assert(finish.consume(3301, 168));
    assert(!finish.due(3341) && finish.due(3342));
    assert(finish.consume(3342, 19706));
    assert(!finish.due(3406) && finish.due(3407));
    assert(finish.consume(3407, 18112));
    assert(finish.finish(3000, 3230, 4000));
    assert(!finish.due(5000));
    assert(!finish.finish(-1, 3230, 4000));
    assert(!finish.consume(4000, 0) && finish.due(4001));
    for (int i = 0; i < 10; ++i) {
        const int tick = 4001 + i * 41;
        assert(finish.due(tick));
        assert(finish.consume(tick, 0));
    }
    assert(!finish.due(5000));
    const std::array raw{std::byte{0}, std::byte{128}, std::byte{255}};
    const auto clip = decode_original_pcm_u8(raw);
    assert(clip.sample_rate == 22050 && clip.channels == 1);
    assert(clip.samples[0] == -1.0F && clip.samples[1] == 0.0F &&
           clip.samples[2] == 127.0F / 128.0F);
    const std::array raw_stereo{std::byte{0x00}, std::byte{0x80},
                                std::byte{0xff}, std::byte{0x7f}};
    const auto stereo = decode_pcm_s16le(raw_stereo, 22050, 2);
    assert(stereo && stereo->sample_rate == 22050 && stereo->channels == 2 &&
           stereo->samples.size() == 2 && stereo->samples[0] == -1.0F &&
           stereo->samples[1] == 32767.0F / 32768.0F);
    assert(!decode_pcm_s16le(std::span(raw_stereo).first(3), 22050, 2));
    assert(!decode_pcm_s16le(raw_stereo, 0, 2));
    assert(!decode_pcm_s16le(raw_stereo, 22050, 3));
    // PCM stereo 16-bit, including an odd-sized ancillary chunk and pad.
    const unsigned char bytes[] = {
        'R','I','F','F', 48,0,0,0, 'W','A','V','E',
        'J','U','N','K', 1,0,0,0, 42,0,
        'f','m','t',' ', 16,0,0,0, 1,0,2,0, 0x22,0x56,0,0,
        0x88,0x58,1,0, 4,0,16,0,
        'd','a','t','a', 2,0,0,0, 0,0,
    };
    std::vector<std::byte> wave;
    for (auto b : bytes) wave.push_back(static_cast<std::byte>(b));
    // Two bytes cannot hold a complete stereo frame.
    assert(!decode_pcm_wave(wave));
    wave[4] = std::byte{50};
    wave[50] = std::byte{4};
    wave.push_back(std::byte{0xff}); wave.push_back(std::byte{0x7f});
    const auto decoded = decode_pcm_wave(wave);
    assert(decoded && decoded->channels == 2 && decoded->sample_rate == 22050);
    assert(decoded->samples.size() == 2 && decoded->samples[0] == 0.0F &&
           decoded->samples[1] == 32767.0F / 32768.0F);
    wave.pop_back();
    assert(!decode_pcm_wave(wave));

    AudioClip tone{2U, 1U, {0.0F, 1.0F}};
    AudioMixer mixer(4U);
    AudioMixer::Parameters params;
    params.loop = true;
    params.pan = -1.0F;
    assert(mixer.play(tone, params) == 0);
    std::array<float, 10> mixed{};
    mixer.mix(mixed);
    assert((mixed == std::array<float, 10>{0, 0, .5F, 0, 1, 0, .5F, 0, 0, 0}));
    params.pan = 1.0F;
    assert(mixer.update(0, params));
    std::array<float, 2> next{};
    mixer.mix(next);
    assert(next[0] == 0.0F && next[1] == 0.5F);
    mixer.stop(0);
    assert(!mixer.update(0, params));
    mixer.clear();
    params.loop = false;
    params.priority = 2;
    for (std::size_t i = 0; i < AudioMixer::voice_count; ++i)
        assert(mixer.play(tone, params) == static_cast<int>(i));
    params.priority = 1;
    assert(mixer.play(tone, params) == -1);
    params.priority = 2;
    assert(mixer.play(tone, params) == 0);
    mixer.clear();
    params.priority = 1;
    params.loop = true;
    for (std::size_t i = 0; i < AudioMixer::voice_count; ++i)
        assert(mixer.play(tone, params) == static_cast<int>(i));
    assert(mixer.play(tone, params) == -1); // Equal voices keep their cursors.
    ++params.priority;
    assert(mixer.play(tone, params) == 0);
    RaceAudioControls controls;
    RaceLoopInputs input;
    input.nominal_speed = 2.0F;
    auto loops = controls.step(input);
    assert(loops.engine_active && loops.engine_frequency == 13913 && !loops.skid_active);
    input.slip = 30.0F;
    loops = controls.step(input);
    assert(loops.skid_active && loops.skid_volume == 107);
    const auto local = race_vehicle_loops(loops, false, 100, {}, {}, true);
    const auto nearby = race_vehicle_loops(loops, false, 100, {}, {1.0F, 0.0F}, false);
    const auto far = race_vehicle_loops(loops, true, 100, {}, {8.0F, 0.0F}, false);
    assert(static_cast<int>(local[0].id) == 370 && local[0].parameters.pitch == 13913 / 22050.0F);
    assert(static_cast<int>(local[1].id) == 365 && local[1].parameters.pitch == 1.0F);
    for (unsigned i = 0; i < 2; ++i) {
        assert(local[i].active && local[i].parameters.loop && nearby[i].active);
        assert(nearby[i].parameters.gain > 0 && nearby[i].parameters.gain < local[i].parameters.gain);
        assert(nearby[i].parameters.priority < local[i].parameters.priority);
    }
    for (const auto& v : far) assert(!v.active);
    assert(!local[2].active && !local[3].active && !local[4].active);
    input.slip = 8.0F;
    loops = controls.step(input);
    assert(loops.skid_active && loops.skid_volume == 107);
    input.slip = 5.0F;
    loops = controls.step(input);
    assert(!loops.skid_active);
    input.slip = 8.0F;
    loops = controls.step(input);
    assert(!loops.skid_active);
    input.grounded = false;
    input.throttle_target = 1.0F;
    loops = controls.step(input);
    assert(!loops.skid_active && loops.engine_frequency == 33478);
    assert(!loops.nitro_active && !loops.emp_active);
    input.boosted = true;
    input.emp_jammed = true;
    loops = controls.step(input);
    assert(loops.nitro_active && loops.emp_active);
    input.active = false;
    loops = controls.step(input);
    assert(!loops.engine_active && !loops.skid_active && !loops.nitro_active && !loops.emp_active);
    mixer.clear();
    params.pitch = 0;
    assert(mixer.play(tone, params) == -1);
    return 0;
}
