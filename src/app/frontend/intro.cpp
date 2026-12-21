#include "intro.hpp"

#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/gamepad_navigation.hpp"

#include "mcr/audio/audio_clip.hpp"
#include "mcr/audio/audio_mixer.hpp"
#include "mcr/audio/original_volume.hpp"
#include "mcr/formats/asphalt_duell_msd_decoder.hpp"
#include "mcr/platform/sdl_gamepads.hpp"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace mcr::app::frontend {

namespace {

// Classify an SDL event as the Win32 message the original would receive.
// SDL reports no system-key distinction, so Alt/F10 follow the Win32 rule.
[[nodiscard]] std::optional<IntroInput> intro_input(const SDL_Event &event) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN: {
        const bool alt =
            event.key.scancode == SDL_SCANCODE_LALT || event.key.scancode == SDL_SCANCODE_RALT ||
            ((event.key.mod & SDL_KMOD_ALT) != 0 && (event.key.mod & SDL_KMOD_CTRL) == 0);
        return alt || event.key.scancode == SDL_SCANCODE_F10 ? IntroInput::system_key_down
                                                             : IntroInput::key_down;
    }
    case SDL_EVENT_KEY_UP: return IntroInput::key_up;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        return event.button.button == SDL_BUTTON_LEFT ? IntroInput::left_button_up
                                                      : IntroInput::other_pointer;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: return IntroInput::other_pointer;
    default: return std::nullopt;
    }
}

} // namespace

[[nodiscard]] IntroEnd
play_native_intro(Screen &screen, platform::SdlAudioBackend &audio_backend,
                  std::span<const std::byte> media, const formats::MsdContainer &container,
                  std::uint8_t volume, const std::optional<std::filesystem::path> &single_capture,
                  const std::optional<std::filesystem::path> &capture_sequence_directory,
                  std::size_t &capture_sequence_index,
                  const RuntimeEnhancements *runtime,
                  platform::SdlGamepads *gamepads) {
    // The original streams the payloads through one looping buffer, so the
    // audio is a single gapless stream beside the video.
    std::vector<std::byte> pcm;
    std::vector<std::span<const std::byte>> frames;
    for (const auto &chunk : container.chunks) {
        const auto audio = media.subspan(chunk.second_offset, chunk.second_size);
        pcm.insert(pcm.end(), audio.begin(), audio.end());
        const auto video = media.subspan(chunk.first_offset, chunk.first_size);
        const auto parsed = formats::parse_msd_frames(video);
        const auto *records = std::get_if<std::vector<formats::MsdFrame>>(&parsed);
        if (records == nullptr || records->empty()) {
            throw std::runtime_error("intro video record has invalid frame framing");
        }
        for (const auto &record : *records)
            frames.push_back(video.subspan(record.offset, record.size));
    }
    const auto soundtrack = audio::decode_pcm_s16le(pcm, 22'050U, 2U);
    if (!soundtrack) {
        throw std::runtime_error("intro audio payload is not aligned stereo PCM");
    }
    const IntroTiming timing = intro_timing(container.header);
    if (timing.frames_per_second == 0U) {
        throw std::runtime_error("intro header has no frame rate");
    }

    // Optional timing trace: microseconds since the video clock started.
    std::ofstream trace;
    if (const char *path = std::getenv("MCR_FRONTEND_INTRO_LOG")) trace.open(path);
    trace << std::unitbuf; // the check script follows it while it plays

    struct Host {
        Screen &screen;
        std::span<const std::span<const std::byte>> frames;
        const std::optional<std::filesystem::path> &single_capture;
        const std::optional<std::filesystem::path> &sequence_directory;
        std::size_t &sequence_index;
        std::ofstream &trace;
        const RuntimeEnhancements *runtime{};
        platform::SdlGamepads *gamepads{};
        std::chrono::steady_clock::time_point start{};
        bool captured_only{};
        bool activation_armed{};
        IntroActivation activation{};
        GamepadNavigation navigation{};

        std::int64_t elapsed_us() const {
            return std::chrono::duration_cast<std::chrono::microseconds>(
                       std::chrono::steady_clock::now() - start)
                .count();
        }
        std::uint32_t elapsed_ms() const { return static_cast<std::uint32_t>(elapsed_us() / 1000); }
        void idle() const { SDL_Delay(1); }
        IntroPoll poll() {
            if (captured_only) return IntroPoll::skip;
            SDL_Event event;
            // The original pump blocks while deactivated. Do not treat the
            // initial focus-gained event as a reactivation.
            while (activation.inactive() ? SDL_WaitEvent(&event) : SDL_PollEvent(&event)) {
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                    return IntroPoll::quit;
                if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                    if (activation_armed) activation.lost();
                } else if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
                    if (activation_armed && activation.gained()) return IntroPoll::skip;
                } else if (!activation.inactive()) {
                    if (const auto input = intro_input(event); input && intro_input_skips(*input))
                        return IntroPoll::skip;
                }
            }
            if (!activation.inactive() && gamepads && runtime &&
                runtime->effective[Feature::gamepad] &&
                navigation.sample(runtime->players, gamepads->poll(runtime->players),
                                  std::chrono::steady_clock::now()))
                return IntroPoll::skip;
            return IntroPoll::none;
        }
        void drop(std::uint32_t frame) const {
            if (trace) trace << "drop " << frame << ' ' << elapsed_us() << '\n';
        }
        void present(std::uint32_t frame) {
            const auto decoded = formats::decode_msd_intro_frame(frames[frame]);
            const auto *image = std::get_if<formats::MsdDecodedFrame>(&decoded);
            if (image == nullptr) {
                throw std::runtime_error("intro frame decode failed at frame " +
                                         std::to_string(frame));
            }
            // 320x168, doubled into the middle of the same 640x480 picture as
            // the menus.
            constexpr int left = (render::frontend_width - 2 * formats::msd_intro_width) / 2;
            constexpr int top = (render::frontend_height - 2 * formats::msd_intro_height) / 2;
            static_assert(left == 0 && top == 72);
            render::FrontendCanvas canvas;
            for (int y = 0; y < 2 * formats::msd_intro_height; ++y) {
                const auto *row = image->rgb565.data() +
                                  static_cast<std::size_t>(y / 2) * formats::msd_intro_width;
                auto *out = canvas.pixels().data() +
                            static_cast<std::size_t>(top + y) * render::frontend_width;
                for (int x = 0; x < 2 * formats::msd_intro_width; ++x) out[x] = row[x / 2];
            }
            std::optional<std::filesystem::path> capture;
            if (frame == 0U && sequence_directory) {
                capture = *sequence_directory /
                          ("frontend-" + std::to_string(sequence_index++) + ".bmp");
            } else if (frame == 0U && single_capture) {
                capture = single_capture;
                captured_only = true;
            }
            screen.present(canvas, capture);
            if (trace) trace << "present " << frame << ' ' << elapsed_us() << '\n';
            activation_armed = true;
        }
    } host{screen,
           frames,
           single_capture,
           capture_sequence_directory,
           capture_sequence_index,
           trace,
           runtime,
           gamepads};

    struct ClearAudioOnExit {
        platform::SdlAudioBackend &backend;
        ~ClearAudioOnExit() { backend.clear(); }
    } clear_audio{audio_backend};

    // As in the original, the clock is sampled just before playback starts.
    host.start = std::chrono::steady_clock::now();
    if (audio_backend.available()) {
        (void)audio_backend.play(*soundtrack,
                                 audio::AudioMixer::Parameters{
                                     audio::original_stream_gain(frontend_volume_master(volume)),
                                     0.0F, 1.0F, 32, false});
    }
    if (trace) trace << "audio 0 " << host.elapsed_us() << '\n';
    const IntroEnd end = run_intro(timing, static_cast<std::uint32_t>(frames.size()), host);
    if (trace) {
        trace << (end == IntroEnd::completed ? "completed" : "interrupted") << " 0 "
              << host.elapsed_us() << '\n';
    }
    // A single-frame capture ends after the first frame and keeps no skip.
    return host.captured_only ? IntroEnd::completed : end;
}

} // namespace mcr::app::frontend
