#include "mcr/audio/audio_mixer.hpp"
#include <algorithm>
#include <cmath>

namespace mcr::audio {
int AudioMixer::play(const AudioClip& clip, Parameters p) noexcept {
    if (!output_rate_ || !clip.sample_rate || (clip.channels != 1 && clip.channels != 2) ||
        clip.samples.empty() || clip.samples.size() % clip.channels ||
        !std::isfinite(p.gain) || p.gain < 0 || !std::isfinite(p.pan) ||
        !std::isfinite(p.pitch) || p.pitch <= 0) return -1;
    p.pan = std::clamp(p.pan, -1.0F, 1.0F);
    std::size_t selected = voice_count;
    for (std::size_t i = 0; i < voice_count; ++i) {
        if (!voices_[i].clip) { selected = i; break; }
        // Preserve the cursor of an equally loud persistent loop under load.
        if (voices_[i].params.loop && voices_[i].params.priority == p.priority) continue;
        if (voices_[i].params.priority <= p.priority &&
            (selected == voice_count || voices_[i].params.priority < voices_[selected].params.priority ||
             (voices_[i].params.priority == voices_[selected].params.priority &&
              voices_[i].sequence < voices_[selected].sequence))) selected = i;
    }
    if (selected == voice_count) return -1;
    voices_[selected] = Voice{&clip, p, 0.0, sequence_++};
    return static_cast<int>(selected);
}
void AudioMixer::stop(std::size_t slot) noexcept {
    if (slot < voice_count) voices_[slot] = {};
}
bool AudioMixer::update(std::size_t slot, Parameters p) noexcept {
    if (slot >= voice_count || !voices_[slot].clip || !std::isfinite(p.gain) || p.gain < 0 ||
        !std::isfinite(p.pan) || !std::isfinite(p.pitch) || p.pitch <= 0) return false;
    p.pan = std::clamp(p.pan, -1.0F, 1.0F);
    voices_[slot].params = p;
    return true;
}
void AudioMixer::clear() noexcept { voices_.fill({}); }
void AudioMixer::mix(std::span<float> output) noexcept {
    std::fill(output.begin(), output.end(), 0.0F);
    for (auto& voice : voices_) {
        if (!voice.clip) continue;
        const auto& clip = *voice.clip;
        const auto frames = clip.samples.size() / clip.channels;
        const double step = static_cast<double>(clip.sample_rate) * voice.params.pitch / output_rate_;
        const float left = voice.params.gain * (1.0F - std::max(0.0F, voice.params.pan));
        const float right = voice.params.gain * (1.0F + std::min(0.0F, voice.params.pan));
        for (std::size_t out = 0; out + 1U < output.size(); out += 2U) {
            if (voice.position >= frames) {
                if (!voice.params.loop) { voice = {}; break; }
                voice.position = std::fmod(voice.position, static_cast<double>(frames));
            }
            const auto i = static_cast<std::size_t>(voice.position);
            const auto next = i + 1U < frames ? i + 1U : (voice.params.loop ? 0U : i);
            const auto frac = static_cast<float>(voice.position - i);
            const auto sample = [&](std::size_t channel) {
                const auto c = clip.channels == 1U ? 0U : channel;
                const float a = clip.samples[i * clip.channels + c];
                const float b = clip.samples[next * clip.channels + c];
                return a + (b - a) * frac;
            };
            output[out] += sample(0) * left;
            output[out + 1U] += sample(1) * right;
            voice.position += step;
        }
    }
    for (auto& sample : output) sample = std::clamp(sample, -1.0F, 1.0F);
}
} // namespace mcr::audio
