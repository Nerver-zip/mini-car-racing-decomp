#pragma once

// The launcher's own look: asphalt, road paint and one signal yellow.
// Every control the pages use is here, so that focus, contrast, text size
// and the automation trace are handled once.

#include "mcr/launcher/progress.hpp"

#include "imgui.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace mcr::launcher::ui {

struct Palette {
    ImU32 ground, rail, panel, raised, line, text, muted, accent, on_accent, good, warn, bad;
};
[[nodiscard]] const Palette &colors();

struct Look {
    float scale{1}; // desktop scale times the player's text size
    bool high_contrast{};
    bool reduced_motion{};
    bool operator==(const Look &) const = default;
};
void load_fonts();
void apply(const Look &look); // rebuilds the style when something changed
[[nodiscard]] const Look &look();
[[nodiscard]] inline float px(float value) { return value * look().scale; }
// Seconds for animation; stands still with reduced motion.
[[nodiscard]] float animation_time();

enum class Font { body, label, heading, display };
struct Text {
    Text(Font font, float size);
    ~Text();
    Text(const Text &) = delete;
    Text &operator=(const Text &) = delete;
};
void title(const char *text);                           // one per page
void subtitle(const char *text);                        // section heading
void paragraph(std::string_view text, ImU32 color = 0); // wrapped to a readable width
void fact(const char *label, const std::string &value, ImU32 color = 0);

enum class Kind { secondary, primary, quiet, danger };
bool button(const char *label, Kind kind = Kind::secondary, bool enabled = true, float width = 0);
// The starting-grid button: the one thing a returning player needs.
bool play_button(const char *label, const char *detail, bool enabled, ImVec2 size);
// The control that the keyboard or a controller is on, or 0.
unsigned focused_control();
// Whether this frame drew it.
bool focused_control_drawn();
// Focus the control just drawn, at once. A request for the next frame is lost
// when the focused control is drawn later in the same frame.
void focus_last_item();
bool nav_item(const char *label, bool selected, bool marked, ImVec2 size);
bool toggle(const char *label, bool *value, const char *help = nullptr);
// A row of exclusive choices; returns true when `selected` changed.
bool choices(const char *label, const char *const *names, int count, int *selected);
// Sliders use the same focus ring, text scaling and automation trace as buttons.
bool slider(const char *label, float *value, float low, float high);
bool percentage(const char *label, int *value);
bool path_field(const char *label, std::string *path, float width);
void field_label(const char *text, const char *help = nullptr);
void separator();
// Places the next control on the same row when it fits.
void same_row(float next_width);
[[nodiscard]] float button_width(const char *label);

// A lane with a car at the measured position, or road markings passing by
// when the amount of work is unknown.
void progress_lane(const ProgressSink::Snapshot &progress, float width);

// ---- scenery
void circuit(ImDrawList *draw, ImVec2 min, ImVec2 max, bool racing);
void wordmark(ImVec2 at, float height);
void monitor_sketch(ImVec2 size, ImVec2 monitor, ImVec2 window, ImVec4 picture);

// ---- automation: the visible controls and their rectangles, rewritten when
// they change, so a test can press what a player sees.
void trace_to(const std::filesystem::path &file);
void trace(std::string_view kind, std::string_view label, ImVec2 min, ImVec2 max, bool enabled);
void trace_frame(std::string_view page, float pixels_per_point);
// SDL_OpenURL, except under MCR_UI_TRACE, where the address is only traced.
[[nodiscard]] bool open_url(const std::string &url);

} // namespace mcr::launcher::ui
