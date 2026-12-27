#include "app.hpp"
#include "theme.hpp"

#include "mcr/app/enhancements.hpp"

#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace mcr::launcher::ui {
namespace {
using app::Feature;
using app::FeatureDefinition;

const FeatureDefinition &definition(Feature id) {
    return app::feature_definitions[static_cast<std::size_t>(id)];
}

// In the order of the page: what to play, how it looks, how to drive it.
constexpr std::array categories{Feature::custom_modes, Feature::graphics, Feature::gamepad};
static_assert(std::ranges::all_of(app::feature_definitions, [](const FeatureDefinition &feature) {
    return !feature.dependency ||
           std::ranges::find(categories, *feature.dependency) != categories.end();
}));

struct FeatureList {
    app::EnhancementSettings &settings;
    app::FeatureSet supported;
    bool writable;
    std::function<void(const std::string &)> missing; // what a feature needs besides the game

    // The options of one category, or the features that belong to none.
    void options(std::optional<Feature> category) const {
        // Let cells grow with translated descriptions and text size.
        const int columns = ImGui::GetContentRegionAvail().x >= px(580) ? 2 : 1;
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, {px(16), px(12)});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {px(10), px(5)});
        ImGui::PushStyleColor(ImGuiCol_TableBorderLight, colors().ground);
        if (ImGui::BeginTable("options", columns,
                              ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX |
                                  ImGuiTableFlags_BordersInner)) {
            for (const auto &feature : app::feature_definitions) {
                if (feature.dependency != category ||
                    std::ranges::find(categories, feature.id) != categories.end())
                    continue;
                ImGui::TableNextColumn();
                ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, colors().panel);
                ImGui::BeginDisabled(!writable || !supported[feature.id]);
                (void)toggle(feature.name.data(), &settings.requested[feature.id]);
                ImGui::EndDisabled();
                paragraph(feature.description, colors().muted);
                if (!supported[feature.id])
                    paragraph("Unavailable in this game version.", colors().warn);
                else if (settings.requested[feature.id])
                    missing(std::string(feature.key));
            }
            ImGui::EndTable();
        }
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
    }

    // The main switch of a category and, while it is on, what belongs to it.
    // `head` comes before the options and `foot` after them. Returning from
    // the category's own page puts the focus back on the category.
    void category(Feature id, bool &focus, const std::function<void()> &head = {},
                  const std::function<void()> &foot = {}) const {
        const auto &feature = definition(id);
        // A game from before the category can still have some of its options.
        const bool usable =
            supported[id] || std::ranges::any_of(app::feature_definitions, [&](const auto &option) {
                return option.dependency == id && supported[option.id];
            });
        // A table and not a child window, which would drop its controls from the
        // keyboard order and the trace while it is scrolled out of view.
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, {px(16), px(12)});
        const bool drawn = ImGui::BeginTable(
            feature.key.data(), 1, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX);
        if (drawn)
            ImGui::TableNextColumn(); // takes the padding of the row
        ImGui::PopStyleVar();
        if (!drawn)
            return;
        ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, colors().panel);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {px(10), px(5)});
        const bool switched = supported[id] || !usable;
        if (switched) {
            ImGui::BeginDisabled(!writable || !supported[id]);
            (void)toggle(feature.name.data(), &settings.requested[id]);
            ImGui::EndDisabled();
        } else {
            field_label(feature.name.data());
        }
        const bool open = usable && (settings.requested[id] || !supported[id]);
        if (focus && !open) {
            if (switched)
                focus_last_item();
            focus = false;
        }
        paragraph(feature.description, colors().muted);
        if (!usable)
            paragraph("Unavailable in this game version.", colors().warn);
        ImGui::PopStyleVar();
        if (open && head) {
            ImGui::Dummy({0, px(2)});
            head();
        }
        if (open)
            options(id);
        if (open && foot)
            foot();
        ImGui::EndTable();
        ImGui::Dummy({0, px(6)});
    }
};

// What a player who chose Classic gets, beside what Enhanced would change.
void classic_and_enhanced() {
    struct Difference {
        const char *what, *classic, *enhanced;
    };
    constexpr std::array differences{
        Difference{"Picture",
                   "640x480, the size of the original, enlarged to your window or monitor. A wide "
                   "screen has bars at the sides.",
                   "Drawn with every pixel of your screen, and wide where the screen is wide."},
        Difference{"Artwork", "The original artwork.",
                   "The original artwork, or a sharper version that this computer makes from it."},
        Difference{"To play", "The original's modes and its 35 courses.",
                   "The same, and new modes such as the World Tour."},
        Difference{"Controls", "Keyboard and mouse, as in the original.",
                   "Keyboard, mouse and game controllers."},
        Difference{"Progress", "Your Classic drivers, records and Championships.",
                   "Drivers and records of its own, or those of Classic if you share them."},
    };
    if (ImGui::GetContentRegionAvail().x < px(580)) {
        for (const auto &[what, classic, enhanced] : differences) {
            field_label(what);
            paragraph(classic);
            paragraph(std::string("Enhanced: ") + enhanced, colors().muted);
        }
        return;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, {px(16), px(12)});
    ImGui::PushStyleColor(ImGuiCol_TableBorderLight, colors().ground);
    if (ImGui::BeginTable("differences", 3,
                          ImGuiTableFlags_PadOuterX | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("what", ImGuiTableColumnFlags_WidthFixed, px(84));
        ImGui::TableSetupColumn("classic", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("enhanced", ImGuiTableColumnFlags_WidthStretch);
        const auto cell = [](const char *text, ImU32 color) {
            ImGui::TableNextColumn();
            ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, colors().panel);
            paragraph(text, color);
        };
        cell("", 0);
        cell("Classic", colors().accent);
        cell("Enhanced", colors().text);
        for (const auto &[what, classic, enhanced] : differences) {
            cell(what, colors().muted);
            cell(classic, colors().text);
            cell(enhanced, colors().muted);
        }
        ImGui::EndTable();
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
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
        // The options belong to Enhanced, so Classic shows the difference instead.
        if (settings.experience == Experience::classic) {
            paragraph("The game as it was made. Choose Enhanced to see its options; you can come "
                      "back at any time and keep the progress of both.",
                      colors().muted);
            ImGui::Dummy({0, px(6)});
            classic_and_enhanced();
            return;
        }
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
        return;
    }

    const auto supported =
        app::compatible_features(app::supported_features(), model_.supported_features());
    // What a feature needs besides the game. A package has the feature's name.
    const auto missing = [&](const std::string &name) {
        if (std::ranges::find(model_.missing_assets(), name) != model_.missing_assets().end()) {
            paragraph("Not downloaded yet. Look for updates under Versions.", colors().warn);
        } else if (const auto *package = model_.optional_package(name);
                   package && package->installed.empty()) {
            paragraph("A download of its own, not on this computer yet.", colors().warn);
            package_offer("Download", {name});
        }
    };
    subtitle("Enhanced features");
    const FeatureList list{settings, supported, writable, missing};
    bool none = false;
    list.category(Feature::custom_modes, none);
    list.category(Feature::graphics, focus_graphics_link_, [&] {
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
        // Below the button: it appears late and must not move it.
        if (artwork.task() == Artwork::Task::making)
            paragraph("Enhanced artwork is being made.", colors().muted);
        else if (settings.requested[Feature::enhanced_textures] && artwork.known() &&
                 std::ranges::any_of(artwork.groups(),
                                     [](const auto &group) { return !group.complete(); }))
            paragraph("Not all enhanced artwork is made yet. The original is shown where it is "
                      "missing.",
                      colors().warn);
    });
    list.category(
        Feature::gamepad, focus_controller_link_,
        [&] {
            if (button("Configure controllers", Kind::primary, writable)) {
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
        },
        [&] {
            // The player can test rumble at this strength with race vibration off.
            if (!supported[Feature::vibration])
                return;
            ImGui::BeginDisabled(!writable);
            (void)percentage("Vibration strength", &settings.vibration_strength);
            ImGui::EndDisabled();
        });
    list.options(std::nullopt);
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
