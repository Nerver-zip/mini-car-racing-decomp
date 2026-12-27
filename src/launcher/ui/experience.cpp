#include "app.hpp"
#include "theme.hpp"

#include "mcr/app/enhancements.hpp"

#include <algorithm>
#include <array>
#include <functional>
#include <string>
#include <vector>

namespace mcr::launcher::ui {
namespace {
void feature_grid(app::EnhancementSettings &settings, app::FeatureSet supported,
                  bool writable, const std::function<void(const std::string &)> &missing) {
    auto enabled = app::compatible_features(settings.requested, supported);
    // Let cells grow with translated descriptions, dependency messages and text size.
    const int columns = ImGui::GetContentRegionAvail().x >= px(620) ? 2 : 1;
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, {px(16), px(12)});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {px(10), px(5)});
    ImGui::PushStyleColor(ImGuiCol_TableBorderLight, colors().ground);
    if (ImGui::BeginTable("features", columns,
                          ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX |
                              ImGuiTableFlags_BordersInner)) {
        for (const auto &feature : app::feature_definitions) {
            ImGui::TableNextColumn();
            ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, colors().panel);
            const bool available = supported[feature.id];
            ImGui::BeginDisabled(!writable || !available);
            if (toggle(feature.name.data(), &settings.requested[feature.id]))
                enabled = app::compatible_features(settings.requested, supported);
            ImGui::EndDisabled();
            paragraph(feature.description, colors().muted);
            if (!available) {
                paragraph("Unavailable in this game version.", colors().warn);
            } else if (feature.dependency && settings.requested[feature.id] &&
                       !enabled[feature.id]) {
                const auto &parent =
                    app::feature_definitions[static_cast<std::size_t>(*feature.dependency)];
                paragraph("Requires " + std::string(parent.name) + ".", colors().warn);
            } else if (settings.requested[feature.id]) {
                missing(std::string(feature.key));
            }
        }
        ImGui::EndTable();
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}
} // namespace

Pages::~Pages() {
    stop_controller_preview();
    release_samples();
}

void Pages::close_controllers() {
    reset_controller_interaction();
    gamepads_.reset();
    controllers_page_ = false;
    reset_scroll_ = true;
}

void Pages::release_controllers() {
    if (controllers_page_ || gamepads_)
        close_controllers();
}

void Pages::experience() {
    using app::Experience;
    using app::Feature;
    if (controllers_page_) {
        title("CONTROLLERS");
        const float width = button_width("Back to experience");
        if (ImGui::GetContentRegionAvail().x > ImGui::GetItemRectSize().x + width + px(16))
            ImGui::SameLine(0,
                            ImGui::GetContentRegionAvail().x - ImGui::GetItemRectSize().x - width);
        if (button("Back to experience", Kind::quiet)) {
            close_controllers();
            focus_controller_link_ = true;
            return;
        }
        controllers();
        return;
    }

    if (graphics_page_) {
        graphics();
        return;
    }

    auto &settings = model_.enhancements;
    const auto before = settings;
    const bool writable = !model_.enhancements_read_only();
    title("YOUR EXPERIENCE");
    if (!model_.launcher_problem().empty()) {
        // A switch to Classic can help with an older game, but cannot
        // satisfy a minimum launcher version shared by both experiences.
        paragraph(model_.launcher_problem(), colors().warn);
        paragraph("Open Mini Car Racing from the installation folder or choose a compatible "
                  "game in Versions.",
                  colors().muted);
        return;
    }
    notice();
    if (!writable)
        paragraph("A newer launcher saved these settings. Open that version to change them.",
                  colors().warn);
    if (!model_.save_choice_problem().empty())
        paragraph(model_.save_choice_problem() + " Choose an experience below before playing.",
                  colors().warn);
    if (model_.supports_enhanced()) {
        constexpr std::array profiles{"Classic", "Enhanced"};
        int profile = settings.experience == Experience::enhanced ? 1 : 0;
        ImGui::BeginDisabled(!writable);
        if (choices("experience-profile", profiles.data(), static_cast<int>(profiles.size()),
                    &profile))
            model_.select_experience(profile == 0 ? Experience::classic : Experience::enhanced);
        ImGui::EndDisabled();
        if (settings.experience == Experience::classic)
            paragraph("Classic uses the original keyboard controls and your existing saves. "
                      "Your Enhanced settings below stay off until you switch.",
                      colors().muted);
        subtitle("Enhanced progress");
        constexpr std::array saves{"Separate", "Share Classic"};
        int save = settings.progress == app::EnhancedProgress::classic ? 1 : 0;
        ImGui::BeginDisabled(!writable);
        if (choices("enhanced-progress", saves.data(), static_cast<int>(saves.size()), &save))
            (void)model_.select_progress(save == 0 ? app::EnhancedProgress::separate
                                                   : app::EnhancedProgress::classic);
        ImGui::EndDisabled();
        if (settings.progress == app::EnhancedProgress::classic)
            paragraph("Enhanced opens your Classic drivers, records and Championships. Progress "
                      "made in either experience appears in the other. Choose Separate to "
                      "return to your own Enhanced save, which stays as you left it.",
                      model_.supports_shared_progress() ? colors().muted : colors().warn);
        else
            paragraph("Enhanced has its own drivers, records and Championship saves. Nothing is "
                      "copied or merged when you switch.",
                      colors().muted);
        if (settings.progress == app::EnhancedProgress::classic &&
            !model_.supports_shared_progress())
            paragraph(model_.shared_progress_problem(), colors().warn);
    } else {
        fact("Available profile", "Classic");
        if (settings.experience == Experience::enhanced &&
            button("Use Classic", Kind::primary, writable))
            (void)model_.select_experience(Experience::classic);
        const auto problem = model_.capability_problem();
        paragraph(problem.empty()
                      ? "This version supports Classic only. Update the game to use Enhanced."
                      : problem,
                  colors().warn);
    }

    const auto supported =
        app::compatible_features(app::supported_features(), model_.supported_features());
    subtitle("Enhanced features");
    if (model_.supports_enhanced()) {
        auto &artwork = model_.artwork();
        if (artwork.available() && !artwork.known() && artwork.task() == Artwork::Task::none &&
            artwork.problem().empty())
            artwork.look();
        if (button("Graphics and artwork", Kind::primary)) {
            graphics_page_ = reset_scroll_ = focus_ = true;
            confirm_.clear();
        }
        if (focus_graphics_link_) {
            focus_last_item();
            focus_graphics_link_ = false;
        }
        same_row(button_width("Configure controllers"));
    }
    if (button("Configure controllers", Kind::primary, writable && supported[Feature::gamepad])) {
        controllers_page_ = true;
        controller_player_ = 0;
        controller_section_ = 0;
        reset_scroll_ = true;
        focus_ = true;
    }
    if (focus_controller_link_) {
        focus_last_item();
        focus_controller_link_ = false;
    }
    // Below the buttons: it appears late and must not move them.
    if (model_.supports_enhanced()) {
        const auto &artwork = model_.artwork();
        if (artwork.task() == Artwork::Task::making)
            paragraph("Enhanced artwork is being made.", colors().muted);
        else if (settings.requested[Feature::enhanced_textures] && artwork.known() &&
                 std::ranges::any_of(artwork.groups(),
                                     [](const auto &group) { return !group.complete(); }))
            paragraph("Not all enhanced artwork is made yet. The original is shown where it is "
                      "missing.",
                      colors().warn);
    }
    // What a feature needs besides the game. A package has the feature's name.
    feature_grid(settings, supported, writable, [&](const std::string &name) {
        if (std::ranges::find(model_.missing_assets(), name) != model_.missing_assets().end()) {
            paragraph("Not downloaded yet. Look for updates under Versions.", colors().warn);
        } else if (const auto *package = model_.optional_package(name);
                   package && package->installed.empty()) {
            paragraph("A download of its own, not on this computer yet.", colors().warn);
            package_offer("Download", {name});
        }
    });
    // The player can test rumble at this strength with race vibration off.
    if (supported[Feature::vibration]) {
        ImGui::BeginDisabled(!writable);
        (void)percentage("Vibration strength", &settings.vibration_strength);
        ImGui::EndDisabled();
    }
    if (supported[Feature::gamepad]) {
        std::string lan = "LAN races use these switches too. Everyone needs the same game version.";
        if (supported[Feature::vibration])
            lan += " Vibration stays local when enabled.";
        paragraph(lan, colors().muted);
    }
    if (settings.requested != before.requested ||
        settings.vibration_strength != before.vibration_strength)
        model_.save_enhancements();
}

} // namespace mcr::launcher::ui
