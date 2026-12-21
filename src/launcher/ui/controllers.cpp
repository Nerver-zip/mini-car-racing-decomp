#include "app.hpp"
#include "theme.hpp"

#include "mcr/app/enhancements.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <ranges>
#include <string>
#include <vector>

namespace mcr::launcher::ui {
namespace {
bool same_control_context(app::GamepadAction a, app::GamepadAction b) {
    const auto is_menu = [](app::GamepadAction action) {
        return action == app::GamepadAction::confirm || action == app::GamepadAction::cancel ||
               action == app::GamepadAction::menu_up || action == app::GamepadAction::menu_down ||
               action == app::GamepadAction::menu_left || action == app::GamepadAction::menu_right;
    };
    return is_menu(a) == is_menu(b);
}
bool bindings_overlap(const app::GamepadBinding &a, const app::GamepadBinding &b) {
    if (a.type == app::GamepadBindingType::none || a.type != b.type || a.index != b.index)
        return false;
    if (a.type == app::GamepadBindingType::button)
        return true;
    return a.mode == b.mode || a.mode == app::GamepadAxisMode::signed_axis ||
           b.mode == app::GamepadAxisMode::signed_axis;
}

// Keep the number visible even with a long SDL name or very large text.
// The paragraph above the choices still shows the full selected name.
std::string device_label(const app::GamepadDeviceSnapshot &pad) {
    const Text font(Font::label, 17);
    const auto suffix = " · device " + std::to_string(pad.instance_id);
    const auto width =
        ImGui::GetContentRegionAvail().x - px(36) - ImGui::CalcTextSize(suffix.c_str()).x;
    std::string name = pad.name.empty() ? "Gamepad" : pad.name;
    if (ImGui::CalcTextSize(name.c_str()).x > width) {
        const auto available = width - ImGui::CalcTextSize("...").x;
        const char *end = nullptr;
        ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), std::max(0.0F, available), 0,
                                        name.c_str(), nullptr, &end);
        name.resize(static_cast<std::size_t>(end - name.c_str()));
        name += "...";
    }
    return name + suffix;
}
} // namespace

void Pages::stop_controller_preview() noexcept {
    if (gamepads_ && !rumble_preview_id_.empty())
        (void)gamepads_->stop_rumble(rumble_preview_id_);
    rumble_preview_id_.clear();
    rumble_preview_instance_id_ = -1;
}

void Pages::reset_controller_interaction() {
    capture_binding_ = false;
    pending_binding_.reset();
    pending_conflicts_.clear();
    previous_pad_.reset();
    preview_instance_ = -1;
    dialog_problem_.clear();
    confirm_.clear();
    stop_controller_preview();
}

void Pages::controllers() {
    if (!gamepads_)
        gamepads_ = std::make_unique<platform::SdlGamepads>();
    auto &enhancements = model_.enhancements;
    const bool writable = !model_.enhancements_read_only();
    const auto assignments = gamepads_->poll(enhancements.players);
    const auto &devices = gamepads_->devices();
    auto &settings = enhancements.players[static_cast<std::size_t>(controller_player_)];

    constexpr std::array players{"PLAYER 1", "PLAYER 2", "PLAYER 3", "PLAYER 4"};
    int player = controller_player_;
    if (focus_) {
        ImGui::SetKeyboardFocusHere();
        focus_ = false;
    }
    if (choices("controller-player", players.data(), static_cast<int>(players.size()), &player) &&
        player != controller_player_) {
        reset_controller_interaction();
        controller_player_ = player;
        return;
    }

    const auto *device = assignments[static_cast<std::size_t>(controller_player_)];
    std::vector<std::string> labels{"No controller", "Automatic assignment"};
    std::vector<std::string> ids{std::string{}, std::string(app::automatic_gamepad_device_id)};
    for (const auto &available : devices) {
        labels.push_back(device_label(available));
        ids.push_back(available.device_id);
    }
    int selected = settings.device_id == app::automatic_gamepad_device_id ? 1 : 0;
    if (!settings.device_id.empty() && settings.device_id != app::automatic_gamepad_device_id) {
        const auto found = std::ranges::find(ids, settings.device_id);
        if (found != ids.end()) {
            selected = static_cast<int>(found - ids.begin());
        } else {
            labels.push_back("Disconnected controller · saved mapping");
            ids.push_back(settings.device_id);
            selected = static_cast<int>(ids.size() - 1U);
        }
    }
    std::vector<const char *> device_labels;
    device_labels.reserve(labels.size());
    for (const auto &label : labels)
        device_labels.push_back(label.c_str());
    if (device) {
        const auto id = std::to_string(device->instance_id);
        paragraph(
            "Player " + std::to_string(player + 1) + "  ·  " + device->name + "  ·  device " + id +
                (device->has_rumble ? "  ·  Vibration supported" : "  ·  No vibration reported"),
            colors().muted);
    }
    if (devices.size() > 1 && controller_section_ == 0) {
        // This is useful before assigning a pad, especially when two units
        // share the same name. Do not require working vibration to identify it.
        std::string active;
        for (const auto &pad : devices) {
            if (!pad.buttons &&
                !std::ranges::any_of(pad.axes, [](float axis) { return std::abs(axis) > 0.55F; }))
                continue;
            const auto owner = std::ranges::find(assignments, &pad);
            if (!active.empty())
                active += "  ·  ";
            active += "device " + std::to_string(pad.instance_id);
            active += owner == assignments.end()
                          ? " (unassigned)"
                          : " (Player " + std::to_string(1 + (owner - assignments.begin())) + ")";
        }
        if (active.empty())
            paragraph("Squeeze a trigger or move a stick to identify a controller.",
                      colors().muted);
        else
            paragraph("Input from " + active, colors().accent);
    }
    if (!writable)
        ImGui::BeginDisabled();
    const bool assignment_changed = choices("assigned-device", device_labels.data(),
                                            static_cast<int>(device_labels.size()), &selected);
    if (!writable)
        ImGui::EndDisabled();
    if (assignment_changed && writable) {
        const auto next = ids[static_cast<std::size_t>(selected)];
        bool used_by_other = false;
        for (std::size_t seat = 0; seat < enhancements.players.size(); ++seat)
            used_by_other |= seat != static_cast<std::size_t>(controller_player_) &&
                             !next.empty() && next != app::automatic_gamepad_device_id &&
                             enhancements.players[seat].device_id == next;
        if (used_by_other) {
            dialog_problem_ = "That controller is already assigned to another player.";
        } else {
            reset_controller_interaction();
            settings.device_id = next;
            model_.save_enhancements();
            return; // Poll the new assignment before displaying its inputs.
        }
    }
    if (!dialog_problem_.empty())
        paragraph(dialog_problem_, colors().warn);

    if ((capture_binding_ || pending_binding_) &&
        (!device || !previous_pad_ || previous_pad_->device_id != device->device_id ||
         previous_pad_->instance_id != device->instance_id)) {
        reset_controller_interaction();
    }
    if (!rumble_preview_id_.empty() && (!device || rumble_preview_id_ != device->device_id ||
                                        rumble_preview_instance_id_ != device->instance_id)) {
        stop_controller_preview();
    }
    if ((SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS) == 0U) {
        if (capture_binding_)
            reset_controller_interaction();
        stop_controller_preview();
    }
    if (!gamepads_->available())
        paragraph("Controller input could not start. Check your device driver and restart the "
                  "launcher. You can still play with the keyboard.",
                  colors().warn);
    else if (!settings.device_id.empty() && !device)
        paragraph(settings.device_id == app::automatic_gamepad_device_id
                      ? "No unassigned controller is connected for automatic assignment."
                      : "This controller is disconnected. Its mapping is saved and will return "
                        "when the device reconnects.",
                  colors().warn);
    else if (!device)
        paragraph(
            "Connect and assign a controller to this player. Keyboard controls remain available.",
            colors().muted);
    if (!device)
        for (const auto &name : gamepads_->unmapped_joysticks())
            paragraph(name + " is connected as a joystick. It needs an SDL gamepad mapping "
                             "before you can assign it.",
                      colors().warn);

    ImGui::Separator();
    constexpr std::array sections{"LIVE INPUT", "BINDINGS", "CALIBRATION"};
    int section = controller_section_;
    if (choices("controller-section", sections.data(), static_cast<int>(sections.size()),
                &section) &&
        section != controller_section_) {
        reset_controller_interaction();
        controller_section_ = section;
        return;
    }
    const auto runtime = app::resolve_enhancements(enhancements, model_.supported_features());
    switch (controller_section_) {
    case 0:
        controller_live(device, settings, runtime);
        break;
    case 1:
        controller_bindings(device, settings);
        break;
    case 2:
        controller_calibration(device, settings);
        break;
    default:
        controller_section_ = 0;
        break;
    }
}

void Pages::controller_bindings(const app::GamepadDeviceSnapshot *device,
                                app::GamepadSettings &settings) {
    using app::GamepadAction;
    const bool writable = !model_.enhancements_read_only();
    if (capture_binding_ &&
        (ImGui::IsKeyPressed(ImGuiKey_Escape) || std::chrono::steady_clock::now() >= capture_end_))
        reset_controller_interaction();
    if (capture_binding_) {
        if (capture_action_ == static_cast<std::size_t>(GamepadAction::steering))
            paragraph("Move a stick to bind both directions. For buttons or triggers, use Steer "
                      "left and Steer right.",
                      colors().accent);
        else
            paragraph("Press a button, squeeze a trigger or move a stick. Escape cancels.",
                      colors().accent);
    } else if (device) {
        paragraph("Choose a slot, then press a button or move a stick or trigger. Each action "
                  "accepts two controls.",
                  colors().muted);
    } else
        paragraph("Saved bindings stay here while a controller is disconnected. Reconnect one to "
                  "capture new inputs.",
                  colors().muted);

    if (capture_binding_ && device && previous_pad_ &&
        previous_pad_->device_id == device->device_id &&
        previous_pad_->instance_id == device->instance_id) {
        const auto action = static_cast<GamepadAction>(capture_action_);
        if (const auto binding = app::capture_gamepad_binding(*device, *previous_pad_, action)) {
            capture_binding_ = false;
            pending_conflicts_.clear();
            for (std::size_t old_action = 0; old_action < app::gamepad_action_count; ++old_action) {
                const auto old_id = static_cast<GamepadAction>(old_action);
                if (!same_control_context(action, old_id))
                    continue;
                for (unsigned old_slot = 0; old_slot < 2; ++old_slot) {
                    if (old_action == capture_action_ && old_slot == capture_slot_)
                        continue;
                    if (bindings_overlap(settings.bindings[old_action][old_slot], *binding))
                        pending_conflicts_.emplace_back(old_action, old_slot);
                }
            }
            if (!pending_conflicts_.empty()) {
                pending_binding_ = *binding;
            } else {
                settings.bindings[capture_action_][capture_slot_] = *binding;
                pending_conflicts_.clear();
                model_.save_enhancements();
            }
        } else {
            // A pad can open capture itself. Let the player release and use
            // that same button or axis again. Retain the closest position to
            // rest so a slow deliberate squeeze still crosses the threshold.
            previous_pad_->buttons &= device->buttons;
            for (std::size_t i = 0; i < device->axes.size(); ++i)
                if (std::abs(device->axes[i]) < std::abs(previous_pad_->axes[i]))
                    previous_pad_->axes[i] = device->axes[i];
        }
    }

    const bool wide = ImGui::GetContentRegionAvail().x >= px(690);
    for (std::size_t index = 0; index < app::gamepad_action_count; ++index) {
        ImGui::PushID(static_cast<int>(index));
        const auto action = static_cast<GamepadAction>(index);
        if (action == GamepadAction::confirm || action == GamepadAction::front_weapon_1) {
            ImGui::Separator();
            const Text heading(Font::heading, 22);
            ImGui::TextUnformatted(action == GamepadAction::confirm ? "Menus" : "Race actions");
        }
        if (wide)
            ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(app::gamepad_action_label(action).data());
        if (wide)
            ImGui::SameLine(0, px(144) - ImGui::GetItemRectSize().x);
        for (unsigned slot = 0; slot < 2; ++slot) {
            ImGui::PushID(static_cast<int>(slot));
            if (slot)
                same_row(px(258));
            const auto label = app::gamepad_binding_label(settings.bindings[index][slot]);
            const auto shown = (slot == 0 ? "1 · " : "2 · ") + label;
            const bool listening =
                capture_binding_ && capture_action_ == index && capture_slot_ == slot;
            const float width = std::max(button_width(shown.c_str()), px(180));
            if (listening) {
                if (button("Cancel capture", Kind::primary, true, width))
                    reset_controller_interaction();
            } else if (button(shown.c_str(), Kind::secondary,
                              writable && device && !capture_binding_ && !pending_binding_,
                              width)) {
                capture_binding_ = true;
                capture_end_ = std::chrono::steady_clock::now() + std::chrono::seconds(12);
                capture_action_ = index;
                capture_slot_ = slot;
                previous_pad_ = *device;
            }
            if (settings.bindings[index][slot].type != app::GamepadBindingType::none) {
                same_row(button_width("Clear"));
                if (button("Clear", Kind::quiet,
                           writable && !capture_binding_ && !pending_binding_)) {
                    settings.bindings[index][slot] = {};
                    model_.save_enhancements();
                }
            } else if (slot == 0 && wide) {
                ImGui::SameLine();
                ImGui::Dummy({button_width("Clear"), px(1)});
            }
            ImGui::PopID();
        }
        if (pending_binding_ && index == capture_action_) {
            std::string prior = app::gamepad_binding_label(*pending_binding_) + " also controls ";
            for (std::size_t conflict = 0; conflict < pending_conflicts_.size(); ++conflict) {
                if (conflict != 0U)
                    prior += ", ";
                const auto [prior_action, prior_slot] = pending_conflicts_[conflict];
                prior += app::gamepad_action_label(static_cast<GamepadAction>(prior_action));
                prior += prior_slot == 0U ? " (1)" : " (2)";
            }
            paragraph(prior + ". Move the binding here or keep both?", colors().warn);
            if (button("Move and replace all", Kind::primary)) {
                for (const auto &[prior_action, prior_slot] : pending_conflicts_)
                    settings.bindings[prior_action][prior_slot] = {};
                settings.bindings[capture_action_][capture_slot_] = *pending_binding_;
                pending_binding_.reset();
                pending_conflicts_.clear();
                model_.save_enhancements();
            }
            same_row(button_width("Keep both"));
            if (button("Keep both", Kind::quiet)) {
                settings.bindings[capture_action_][capture_slot_] = *pending_binding_;
                pending_binding_.reset();
                pending_conflicts_.clear();
                model_.save_enhancements();
            }
            same_row(button_width("Cancel"));
            if (button("Cancel", Kind::quiet)) {
                pending_binding_.reset();
                pending_conflicts_.clear();
            }
        }
        ImGui::PopID();
    }
}

void Pages::controller_calibration(const app::GamepadDeviceSnapshot *device,
                                   app::GamepadSettings &settings) {
    const bool writable = !model_.enhancements_read_only();
    if (device)
        paragraph("Raise deadzones to ignore drift. Higher sensitivity makes small stick movements "
                  "stronger.",
                  colors().muted);
    else
        paragraph("Calibration is saved for this player and applies when their assigned controller "
                  "reconnects.",
                  colors().muted);
    auto &calibration = settings.calibration;
    const bool wide = ImGui::GetContentRegionAvail().x >= px(620);
    const bool preview =
        device && ImGui::BeginTable("calibration", wide ? 2 : 1, ImGuiTableFlags_NoSavedSettings);
    if (preview) {
        ImGui::TableSetupColumn("Settings", ImGuiTableColumnFlags_WidthStretch, 2);
        if (wide)
            ImGui::TableSetupColumn("Preview", ImGuiTableColumnFlags_WidthStretch, 1);
        ImGui::TableNextColumn();
    }
    // Opening the page must never rewrite a valid imported calibration.
    bool changed = false;
    if (!writable)
        ImGui::BeginDisabled();
    changed |= slider("Stick deadzone", &calibration.stick_deadzone, 0.0F, 0.80F);
    changed |= slider("Trigger deadzone", &calibration.trigger_deadzone, 0.0F, 0.80F);
    changed |= slider("Sensitivity", &calibration.sensitivity, 0.25F, 4.00F);
    changed |= slider("Digital press point", &calibration.digital_press_threshold,
                      std::max(0.10F, calibration.digital_release_threshold + 0.01F), 1.00F);
    changed |= slider("Digital release point", &calibration.digital_release_threshold, 0.02F,
                      std::min(0.95F, calibration.digital_press_threshold - 0.01F));
    changed |= toggle("Invert steering", &calibration.invert_steering);
    if (!writable)
        ImGui::EndDisabled();
    if (changed)
        model_.save_enhancements();
    if (preview) {
        ImGui::TableNextColumn();
        driving_preview("Analog preview", app::interpret_gamepad(*device, settings, true, true));
        paragraph("Shows the response with both analog settings on.", colors().muted);
        ImGui::EndTable();
    }

    if (device) {
        if (button("Center sticks at rest", Kind::secondary, writable)) {
            const bool moved =
                std::ranges::any_of(std::span(device->axes).first(calibration.stick_center.size()),
                                    [](float value) { return std::abs(value) > 0.25F; });
            if (moved) {
                dialog_problem_ = "Release both sticks, then center them again.";
            } else {
                for (std::size_t index = 0; index < calibration.stick_center.size(); ++index)
                    calibration.stick_center[index] = std::clamp(device->axes[index], -0.5F, 0.5F);
                dialog_problem_.clear();
                model_.save_enhancements();
            }
        }
    } else {
        (void)button("Center sticks at rest", Kind::secondary, false);
    }
    same_row(button_width("Reset this controller"));
    if (button("Reset this controller", Kind::quiet, writable))
        confirm_ = "controller-defaults";
    if (confirm_ == "controller-defaults") {
        paragraph("Restore all bindings and calibration for this player? The assigned controller "
                  "stays the same.",
                  colors().warn);
        if (button("Restore defaults", Kind::danger, writable)) {
            const auto id = settings.device_id;
            settings = {};
            settings.device_id = id;
            reset_controller_interaction();
            model_.save_enhancements();
        }
        same_row(button_width("Cancel"));
        if (button("Cancel", Kind::quiet))
            confirm_.clear();
    }

    ImGui::Separator();
    if (!device || !device->has_rumble) {
        paragraph(device ? "This controller does not report vibration support."
                         : "Connect a controller with vibration support to test haptics.",
                  colors().muted);
    } else {
        const bool active = rumble_preview_id_ == device->device_id &&
                            rumble_preview_instance_id_ == device->instance_id &&
                            std::chrono::steady_clock::now() < rumble_preview_end_;
        if (!rumble_preview_id_.empty() && !active) {
            stop_controller_preview();
        }
        const auto strength = std::clamp(model_.enhancements.vibration_strength, 0, 100);
        const auto motor = static_cast<std::uint16_t>(strength * 655U);
        if (active) {
            if (button("Stop vibration test", Kind::danger)) {
                stop_controller_preview();
            }
        } else if (button("Test vibration", Kind::primary, strength > 0)) {
            if (gamepads_->rumble(device->device_id, motor, motor / 2U, 650U)) {
                rumble_preview_id_ = device->device_id;
                rumble_preview_instance_id_ = device->instance_id;
                rumble_preview_end_ =
                    std::chrono::steady_clock::now() + std::chrono::milliseconds(650);
            } else {
                dialog_problem_ = "The controller declined the vibration test.";
            }
        }
        if (strength == 0)
            paragraph("Increase vibration strength in Experience to test this controller.",
                      colors().warn);
        else {
            same_row(px(330));
            paragraph("Short pulse at " + std::to_string(strength) +
                          "%, even with gameplay vibration off.",
                      colors().muted);
        }
    }
}

} // namespace mcr::launcher::ui
