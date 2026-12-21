#include "app.hpp"
#include "theme.hpp"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <string>

namespace mcr::launcher::ui {
namespace {
std::string decimal(float value, bool signed_value = true) {
    char text[24];
    std::snprintf(text, sizeof text, signed_value ? "%+.2f" : "%.2f", value);
    return text;
}

// Raw SDL axes, including the calibrated center and the region where both
// axes are at rest. Draw in the scrolling page so diagrams never scroll alone.
void stick(const char *label, const app::GamepadDeviceSnapshot &pad, app::GamepadAxis first,
           const app::GamepadCalibration &calibration, float width) {
    const auto x = static_cast<std::size_t>(first);
    const auto y = x + 1;
    const bool has_x = (pad.available_axes & (1U << x)) != 0;
    const bool has_y = (pad.available_axes & (1U << y)) != 0;
    const auto &c = colors();
    const auto origin = ImGui::GetCursorScreenPos();
    auto *draw = ImGui::GetWindowDrawList();
    const float radius = std::min(px(44), width * 0.28F);
    const float height = 2 * radius + px(74);
    const ImVec2 center{origin.x + width / 2, origin.y + height / 2};
    const auto centered = [&](float top, const char *text, ImU32 color) {
        draw->AddText({center.x - ImGui::CalcTextSize(text).x / 2, top}, color, text);
    };
    draw->AddRectFilled(origin, {origin.x + width, origin.y + height}, c.panel, px(4));
    centered(origin.y + px(8), label, c.text);
    draw->AddCircleFilled(center, radius, c.ground, 48);
    draw->AddCircle(center, radius, c.line, 48, px(1.5F));
    draw->AddLine({center.x - radius, center.y}, {center.x + radius, center.y}, c.line);
    draw->AddLine({center.x, center.y - radius}, {center.x, center.y + radius}, c.line);
    if (has_x || has_y) {
        const auto deadzone_edge = [&](std::size_t index, float side) {
            const float trim = calibration.stick_center[index];
            return radius * (trim + (side - trim) * calibration.stick_deadzone);
        };
        draw->AddRect({center.x + deadzone_edge(x, -1), center.y + deadzone_edge(y, -1)},
                      {center.x + deadzone_edge(x, 1), center.y + deadzone_edge(y, 1)}, c.muted,
                      px(1), px(1.5F));
        draw->AddCircleFilled({center.x + pad.axes[x] * radius, center.y + pad.axes[y] * radius},
                              px(5), c.accent, 20);
        const auto values = "X " + (has_x ? decimal(pad.axes[x]) : "-") + "   Y " +
                            (has_y ? decimal(pad.axes[y]) : "-");
        centered(origin.y + height - px(26), values.c_str(), c.muted);
    } else {
        centered(origin.y + height - px(26), "Unavailable", c.muted);
    }
    ImGui::Dummy({width, height});
}

void meter(const char *label, float value, bool centered, float width, bool available = true,
           float deadzone = 0.0F) {
    const auto &c = colors();
    const auto origin = ImGui::GetCursorScreenPos();
    const auto text = available ? decimal(value, centered) : "-";
    auto *draw = ImGui::GetWindowDrawList();
    draw->AddText(origin, c.text, label);
    draw->AddText({origin.x + width - ImGui::CalcTextSize(text.c_str()).x, origin.y}, c.muted,
                  text.c_str());
    const float start = origin.x + (centered ? width / 2 : 0);
    const float end = start + value * (centered ? width / 2 : width);
    const float top = origin.y + px(22), bottom = top + px(10);
    draw->AddRectFilled({origin.x, top}, {origin.x + width, bottom}, c.raised, px(2));
    if (available) {
        draw->AddRectFilled({std::min(start, end), top}, {std::max(start, end), bottom}, c.accent,
                            px(2));
        const float mark = start + width * deadzone;
        if (centered || deadzone > 0)
            draw->AddLine({mark, top - px(2)}, {mark, bottom + px(2)}, c.text, px(1.5F));
    }
    ImGui::Dummy({width, bottom - origin.y});
}
} // namespace

void Pages::driving_preview(const char *title, const app::GamepadCommands &commands) {
    const float width = ImGui::GetContentRegionAvail().x;
    {
        const Text heading(Font::heading, 23);
        ImGui::TextUnformatted(title);
    }
    meter("Steering", commands.steering, true, width);
    trace("fact", "Steering preview: " + decimal(commands.steering), ImGui::GetItemRectMin(),
          ImGui::GetItemRectMax(), true);
    meter("Throttle", commands.throttle, false, width);
    meter("Brake", commands.brake, false, width);
}

void Pages::controller_live(const app::GamepadDeviceSnapshot *device,
                            const app::GamepadSettings &settings,
                            const app::RuntimeEnhancements &runtime) {
    if (!device) {
        preview_instance_ = -1;
        return;
    }
    const auto &pad = *device;
    const auto commands =
        app::interpret_gamepad(pad, settings, runtime.effective[app::Feature::steering],
                               runtime.effective[app::Feature::pedals],
                               preview_instance_ == pad.instance_id ? preview_actions_ : 0U);
    preview_instance_ = pad.instance_id;
    preview_actions_ = commands.active_actions;

    const float width = ImGui::GetContentRegionAvail().x;
    const bool wide = width >= px(620);
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float left_width = wide ? width * 0.49F : width;
    const bool pair = left_width >= px(300);
    const float stick_width = pair ? (left_width - gap) / 2 : left_width;
    ImGui::BeginGroup();
    stick("Left stick", pad, app::GamepadAxis::left_x, settings.calibration, stick_width);
    if (pair)
        ImGui::SameLine();
    stick("Right stick", pad, app::GamepadAxis::right_x, settings.calibration, stick_width);
    for (const auto axis : {app::GamepadAxis::left_trigger, app::GamepadAxis::right_trigger}) {
        const auto index = static_cast<std::size_t>(axis);
        meter(app::gamepad_axis_label(axis).data(), pad.axes[index], false, left_width,
              (pad.available_axes & (1U << index)) != 0U, settings.calibration.trigger_deadzone);
    }
    ImGui::EndGroup();
    if (wide)
        ImGui::SameLine(0, 2 * gap);
    ImGui::BeginGroup();
    const bool enabled = runtime.effective[app::Feature::gamepad];
    driving_preview("Driving preview", enabled ? commands : app::GamepadCommands{});
    if (enabled) {
        const std::string steering =
            runtime.effective[app::Feature::steering] ? "Analog" : "Digital";
        paragraph(steering + " steering  ·  " +
                      (runtime.effective[app::Feature::pedals] ? "Analog" : "Digital") + " pedals",
                  colors().muted);
        paragraph("White marks show the deadzones.", colors().muted);
    } else {
        paragraph("Select Enhanced and turn on Gamepad support to use these controls in the game.",
                  colors().warn);
    }
    if (button("Calibrate this controller", Kind::quiet)) {
        controller_section_ = 2;
        reset_scroll_ = true;
        focus_ = true;
    }
    ImGui::EndGroup();
    std::string buttons, active;
    for (std::size_t i = 0; i < app::gamepad_button_count; ++i) {
        if ((pad.buttons & (1U << i)) == 0U)
            continue;
        if (!buttons.empty())
            buttons += ", ";
        buttons += app::gamepad_binding_label({app::GamepadBindingType::button,
                                               static_cast<std::uint8_t>(i),
                                               app::GamepadAxisMode::signed_axis});
    }
    for (std::size_t i = 0; enabled && i < app::gamepad_action_count; ++i) {
        if ((commands.active_actions & (1U << i)) == 0U)
            continue;
        if (!active.empty())
            active += ", ";
        active += app::gamepad_action_label(static_cast<app::GamepadAction>(i));
    }
    fact("Pressed buttons", buttons.empty() ? "None" : buttons);
    fact("Pressed actions", active.empty() ? "None" : active);
    std::string axes;
    for (std::size_t i = 0; i < app::gamepad_axis_count; ++i) {
        if ((pad.available_axes & (1U << i)) == 0U)
            continue;
        if (!axes.empty())
            axes += ", ";
        axes += app::gamepad_axis_label(static_cast<app::GamepadAxis>(i));
    }
    fact("Available axes", axes.empty() ? "None" : axes);
    fact("Available buttons", std::to_string(std::popcount(pad.available_buttons)));
}

} // namespace mcr::launcher::ui
