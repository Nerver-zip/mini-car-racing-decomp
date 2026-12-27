#include "app.hpp"
#include "theme.hpp"

#include "mcr/app/enhancements.hpp"
#include "mcr/core/semver.hpp"
#include "mcr/core/version.hpp"
#include "mcr/hd/screen.hpp"
#include "mcr/launcher/version.hpp"
#include "mcr/platform/files.hpp"

#include "imgui_stdlib.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <memory>
#include <utility>

namespace mcr::launcher::ui {
namespace fs = std::filesystem;

namespace {

std::string size_text(render::Extent size) {
    return std::to_string(size.width) + " x " + std::to_string(size.height);
}

float content_width() { return std::min(px(720), ImGui::GetContentRegionAvail().x); }

ImU32 tone(Notice::Kind kind) {
    switch (kind) {
    case Notice::Kind::success:
        return colors().good;
    case Notice::Kind::warning:
        return colors().warn;
    case Notice::Kind::error:
        return colors().bad;
    default:
        return colors().text;
    }
}

} // namespace

std::string megabytes(std::uint64_t bytes) {
    char text[32];
    const double value = static_cast<double>(bytes) / (1024.0 * 1024.0);
    if (value >= 1024)
        std::snprintf(text, sizeof text, value < 1024 * 10 ? "%.1f GB" : "%.0f GB", value / 1024);
    else
        std::snprintf(text, sizeof text, value < 10 ? "%.1f MB" : "%.0f MB", value);
    return text;
}

std::string Pages::page_name() const {
    if (model_.playing())
        return model_.session()->state() == GameState::starting ? "starting" : "racing";
    switch (model_.work()) {
    case Work::installing:
        return "installing";
    case Work::verifying:
        return "verifying";
    case Work::repairing:
        return "repairing";
    case Work::updating:
        return "updating";
    default:
        break;
    }
    if (model_.setup_mode() || model_.start_state() == StartState::no_installation)
        return model_.setup().finished ? "installed" : "setup-" + std::to_string(step_ + 1);
    switch (model_.start_state()) {
    case StartState::missing_location:
        return "missing-location";
    case StartState::partial:
        return "partial";
    default:
        break;
    }
    constexpr std::array names{"play",  "experience", "picture", "versions",
                               "saves", "repair",     "settings"};
    if (page_ == Page::experience && controllers_page_)
        return "controllers";
    if (page_ == Page::experience && graphics_page_)
        return "graphics";
    std::string name = names[static_cast<std::size_t>(page_)];
    if (page_ == Page::play && model_.start_state() != StartState::ready)
        name += "-damaged";
    return name;
}

void Pages::refresh_monitors() { monitors_ = platform::monitors(); }

// ---- folders

void Pages::search_discs() {
    if (!searched_ && !search_.valid()) {
        searched_ = true;
        search_ = std::async(std::launch::async, [this] { return model_.suggestions(); });
    }
    if (search_.valid() && search_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        found_ = search_.get();
}

namespace {
bool is_image_name(const fs::path &path) {
    auto extension = platform::utf8(path.extension());
    std::ranges::transform(extension, extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == ".iso";
}
} // namespace

void Pages::browse(Pick pick, fs::path from, Find find) {
    dialog_problem_.clear();
    struct Request {
        std::shared_ptr<Choice> choice;
        Pick pick;
    };
    const auto done = [](void *user, const char *const *files, int) {
        const std::unique_ptr<Request> request(static_cast<Request *>(user));
        const std::lock_guard lock(request->choice->mutex);
        request->choice->pick = request->pick;
        if (!files)
            request->choice->unavailable = true;
        else if (files[0])
            request->choice->path = files[0];
    };
    // Beside an image chosen before. The name decides: asking the drive here
    // could stop the window.
    if (is_image_name(from))
        from = from.parent_path();
    if (find == Find::image && !from.empty())
        from /= ""; // without a separator a file dialog takes it for a file
    const auto start = platform::utf8(from);
    const char *place = start.empty() ? nullptr : start.c_str();
    auto *request = new Request{choice_, pick};
    if (find == Find::folder) {
        SDL_ShowOpenFolderDialog(done, request, window_, place, false);
        return;
    }
    static constexpr std::array filters{SDL_DialogFileFilter{"ISO disc images", "iso"},
                                        SDL_DialogFileFilter{"All files", "*"}};
    SDL_ShowOpenFileDialog(done, request, window_, filters.data(), filters.size(), place, false);
}

void Pages::collect_choice() {
    std::optional<std::string> path;
    Pick pick{};
    {
        const std::lock_guard lock(choice_->mutex);
        if (std::exchange(choice_->unavailable, false))
            dialog_problem_ = "This desktop has no file chooser. Type the path instead.";
        path = std::exchange(choice_->path, std::nullopt);
        pick = choice_->pick;
    }
    if (!path)
        return;
    const auto folder = platform::from_utf8(*path);
    switch (pick) {
    case Pick::source:
        model_.choose_source(folder);
        source_ = *path;
        break;
    case Pick::destination:
        model_.choose_destination(folder);
        destination_.clear();
        break;
    case Pick::locate:
        locate_ = *path;
        model_.locate(folder);
        break;
    case Pick::repair_source:
        repair_source_ = *path;
        model_.repair(folder);
        break;
    case Pick::none:
        break;
    }
}

void Pages::open_folder(const fs::path &path) {
    std::error_code error;
    fs::create_directories(path, error);
    auto text = platform::utf8(path);
    std::ranges::replace(text, '\\', '/');
    std::string url = text.starts_with('/') ? "file://" : "file:///";
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (std::isalnum(byte) || std::string_view("/-_.~:").find(c) != std::string_view::npos) {
            url += c;
        } else {
            char escaped[4];
            std::snprintf(escaped, sizeof escaped, "%%%02X", byte);
            url += escaped;
        }
    }
    if (!open_url(url))
        dialog_problem_ = "No file manager could be opened.";
}

void Pages::open_notes(const std::string &page) {
    if (!open_url(page))
        dialog_problem_ = "No web browser could be opened. The notes are at " + page;
}

// A button for the release page of a listed version, also of the one in use,
// whose offer is gone. False when the feed names no page.
bool Pages::release_notes(Component component, const std::string &version,
                          const std::string &asset) {
    const auto *release = model_.feed() ? find_release(model_.feed()->feed, component, version,
                                                       build_target(), asset)
                                        : nullptr;
    if (!release || release->notes_url.empty())
        return false;
    if (button("Release notes", Kind::secondary))
        open_notes(release->notes_url);
    return true;
}

void Pages::location(const char *label, const fs::path &path) {
    ImGui::PushID(label);
    field_label(label);
    paragraph(platform::utf8(path), colors().muted);
    if (button("Open folder"))
        open_folder(path);
    ImGui::PopID();
}

// Says what else the menu entry opens, before it is taken over.
std::string Pages::menu_owner(bool wanted) {
    const auto &menu = model_.menu_state();
    if (!menu.other)
        return {};
    const auto where = menu.other_root.empty() ? "something else"
                                               : "the game in " + platform::utf8(menu.other_root);
    return wanted ? "It opens " + where + " now and will open this installation instead."
                  : "The entry that is there opens " + where + " and stays.";
}

// ---- frame

// Dear ImGui moves left or right only to controls at the same height. When such
// a press finds nothing, it goes from the tabs into the page or back.
void Pages::move_sideways() {
    const auto focused = focused_control();
    const bool free =
        !ImGui::IsAnyItemActive() && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
    const bool stuck = free && focused && focused == focused_before_;
    enter_page_ = stuck && sideways_ > 0 && (rail_focused_ || focus_gone_);
    enter_rail_ = stuck && sideways_ < 0 && !rail_focused_;
    const auto pressed = [](ImGuiKey keyboard, ImGuiKey pad, ImGuiKey stick) {
        return ImGui::IsKeyPressed(keyboard) ||
               ((ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_NavEnableGamepad) &&
                (ImGui::IsKeyPressed(pad) || ImGui::IsKeyPressed(stick)));
    };
    sideways_ = 0;
    if (free && !capture_binding_)
        sideways_ =
            pressed(ImGuiKey_RightArrow, ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickRight) -
            pressed(ImGuiKey_LeftArrow, ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadLStickLeft);
    focused_before_ = focused;
    rail_focused_ = false;
}

void Pages::draw(ImVec2 size) {
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("launcher", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    const bool compact = size.x < px(860);
    const auto state = model_.start_state();
    const bool wizard = model_.setup_mode() || state == StartState::no_installation ||
                        state == StartState::missing_location || state == StartState::partial;
    move_sideways();
    if (!wizard)
        rail(size, compact);
    if (!compact && !wizard)
        ImGui::SameLine(0, 0);
    if (wizard && !compact) {
        // First use: the scenery fills the side that later holds the menu.
        const float width = std::min(size.x * 0.36F, px(400));
        auto *draw = ImGui::GetWindowDrawList();
        circuit(draw, {0, 0}, {width, size.y}, true);
        draw->AddRectFilled({0, 0}, {width, px(124)}, colors().ground);
        wordmark({px(28), px(20)}, px(84));
        ImGui::SetCursorPos({width, 0});
    }
    const bool full_bleed =
        !wizard && page_ == Page::play && model_.work() == Work::none && !model_.playing();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                        full_bleed ? ImVec2{0, 0} : ImVec2{px(compact ? 20 : 40), px(28)});
    if (reset_scroll_) {
        ImGui::SetNextWindowScroll({0, 0});
        reset_scroll_ = false;
    }
    ImGui::BeginChild("content", {0, 0},
                      ImGuiChildFlags_NavFlattened | ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    if (enter_page_ && !compact)
        ImGui::SetKeyboardFocusHere();
    content();
    ImGui::EndChild();
    focus_gone_ = !focused_control_drawn();
    ImGui::End();
}

void Pages::rail(ImVec2 size, bool compact) {
    const auto &c = colors();
    constexpr std::array names{"PLAY",  "EXPERIENCE", "PICTURE", "VERSIONS",
                               "SAVES", "REPAIR",     "SETTINGS"};
    const bool update = model_.update_state() == UpdateState::available && !model_.deferred();
    const bool busy = model_.work() != Work::none || model_.playing();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, c.rail);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {px(compact ? 12 : 16), px(16)});
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0);
    // At 200% text the tabs can wrap to four rows and consume the entire
    // minimum-size window. Leave room for one full row plus its padding,
    // then scroll the tabs independently of the selected page.
    if (compact)
        ImGui::SetNextWindowSizeConstraints({0, 0}, {size.x, std::max(px(74), size.y * 0.375F)});
    ImGui::BeginChild("rail", {compact ? size.x : px(212), compact ? 0 : size.y},
                      ImGuiChildFlags_NavFlattened | ImGuiChildFlags_AlwaysUseWindowPadding |
                          (compact ? ImGuiChildFlags_AutoResizeY : 0));
    ImGui::PopStyleVar(2);
    if (!compact) {
        wordmark({ImGui::GetCursorScreenPos().x + px(8), ImGui::GetCursorScreenPos().y + px(4)},
                 px(72));
        ImGui::Dummy({0, px(96)});
    }
    ImGui::BeginDisabled(busy);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {px(4), px(4)});
    for (std::size_t i = 0; i < names.size(); ++i) {
        ImVec2 item{ImGui::GetContentRegionAvail().x, px(42)};
        if (compact) {
            const Text font(Font::heading, 21);
            item.x = ImGui::CalcTextSize(names[i]).x + px(48);
            if (i)
                same_row(item.x);
        }
        const auto page = static_cast<Page>(i);
        const bool chosen =
            nav_item(names[i], page_ == page, page == Page::versions && update, item);
        if (enter_rail_ && !compact && page_ == page)
            focus_last_item();
        rail_focused_ |= ImGui::IsItemFocused();
        if (chosen) {
            if (controllers_page_)
                close_controllers();
            graphics_page_ = false;
            reset_scroll_ = true;
            focus_controller_link_ = false;
            page_ = page;
            focus_ = false;
            confirm_.clear();
            dialog_problem_.clear();
            backups_.reset();
            model_.recheck_menu();
            refresh_monitors();
        }
    }
    ImGui::PopStyleVar();
    ImGui::EndDisabled();
    if (!compact) {
        const Text font(Font::body, 14);
        const auto text = "Launcher " + std::string(launcher_version());
        ImGui::SetCursorPos({px(24), size.y - px(36)});
        ImGui::PushStyleColor(ImGuiCol_Text, c.muted);
        ImGui::TextUnformatted(text.c_str());
        ImGui::PopStyleColor();
        if (update_service().fixture) {
            ImGui::SetCursorPos({px(24), size.y - px(60)});
            ImGui::PushStyleColor(ImGuiCol_Text, c.warn);
            ImGui::TextUnformatted("TEST BUILD");
            ImGui::PopStyleColor();
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void Pages::content() {
    if (model_.playing()) {
        starting();
        return;
    }
    switch (model_.work()) {
    case Work::installing:
        working("INSTALLING");
        return;
    case Work::verifying:
        working("CHECKING");
        return;
    case Work::repairing:
        working("REPAIRING");
        return;
    case Work::updating:
        working("UPDATING");
        return;
    default:
        break;
    }
    const auto state = model_.start_state();
    if (state == StartState::no_installation || model_.setup_mode())
        setup();
    else if (state == StartState::missing_location || state == StartState::partial)
        problem();
    else
        switch (page_) {
        case Page::play:
            home();
            break;
        case Page::picture:
            picture();
            break;
        case Page::experience:
            experience();
            break;
        case Page::versions:
            versions();
            break;
        case Page::saves:
            saves();
            break;
        case Page::repair:
            repair_page();
            break;
        case Page::settings:
            settings_page();
            break;
        }
    // Trailing room, so that the last control is never against the edge.
    if (page_ != Page::play)
        ImGui::Dummy({0, px(24)});
}

void Pages::notice() {
    if (!dialog_problem_.empty())
        paragraph(dialog_problem_, colors().warn);
    const auto &notice = model_.notice();
    if (!notice)
        return;
    const auto &c = colors();
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, c.panel);
    ImGui::PushStyleColor(ImGuiCol_Border, tone(notice->kind));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {px(18), px(14)});
    ImGui::BeginChild("notice", {width, 0},
                      ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Borders |
                          ImGuiChildFlags_NavFlattened);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    const auto copy = *notice; // a button below may replace it
    paragraph(copy.text, tone(copy.kind));
    using Action = Notice::Action;
    bool first = true;
    const auto action = [&](const char *label) {
        if (!first)
            same_row(button_width(label));
        first = false;
        return button(label, Kind::secondary);
    };
    switch (copy.action) {
    case Action::retry:
        if (action("Try again"))
            model_.retry();
        break;
    case Action::repair:
        if (action("Repair now"))
            model_.repair();
        break;
    case Action::reset_display:
        if (action("Reset picture settings"))
            model_.reset_display();
        if (action("Try again"))
            model_.retry();
        break;
    case Action::restore_backup:
        if (action("Show backups")) {
            page_ = Page::saves;
            backups_.reset();
        }
        break;
    case Action::locate_source:
        if (!model_.setup_mode()) {
            search_discs();
            for (const auto &source : found_)
                if (action(("Use " + platform::utf8(source)).c_str()))
                    model_.repair(source);
            if (action("Choose disc or folder..."))
                browse(Pick::repair_source, {});
            if (action("Choose ISO image..."))
                browse(Pick::repair_source, {}, Find::image);
            if (action("Look for the disc again"))
                searched_ = false;
            ImGui::PushID("repair source");
            if (path_field("##path", &repair_source_,
                           std::min(px(420), ImGui::GetContentRegionAvail().x)) &&
                !repair_source_.empty())
                model_.repair(platform::from_utf8(repair_source_));
            ImGui::PopID();
        }
        break;
    default:
        break;
    }
    if (action("Dismiss"))
        model_.dismiss_notice();
    ImGui::EndChild();
    ImGui::Dummy({0, px(6)});
}

void Pages::status_line() {
    const auto &record = model_.installation()->record();
    const auto state = model_.start_state();
    fact("Version", record.game.active);
    fact("Experience",
         model_.enhancements.experience == app::Experience::classic ? "Classic" : "Enhanced");
    // Name the save that Play opens before every launch (MCRE-01 follow-up).
    fact("Progress", !model_.save_choice_problem().empty() ? "Choose under Experience"
                     : model_.enhancements.experience == app::Experience::classic
                         ? "Classic"
                         : (model_.shares_classic_progress() ? "Classic (shared with Enhanced)"
                                                             : "Enhanced (separate)"));
    const auto &display = model_.display;
    std::string shown = display.mode == app::WindowMode::borderless ? "Whole monitor"
                        : display.resolution.empty() ? "Window, standard size"
                                                     : "Window, " + size_text(display.resolution);
    if (!display.monitor.empty())
        shown += " on " + display.monitor;
    fact("Picture", shown);
    if (auto &artwork = model_.artwork(); artwork.task() == Artwork::Task::making) {
        const auto &progress = artwork.progress();
        fact("Artwork", progress.total ? "Making, " +
                                             std::to_string(progress.done * 100U / progress.total) +
                                             "% done"
                                       : "Making");
    }
    fact("Game data", state == StartState::damaged_data ? "Needs repair" : "Your copy is in place",
         state == StartState::damaged_data ? colors().bad : 0);
    std::string updates;
    ImU32 color = 0;
    switch (model_.update_state()) {
    case UpdateState::unavailable:
        updates = "This build has no update service";
        break;
    case UpdateState::unknown:
        updates = "Not checked yet";
        break;
    case UpdateState::checking:
        updates = "Checking...";
        break;
    case UpdateState::current:
        updates = "Up to date";
        break;
    case UpdateState::available:
        updates = (model_.plan().game       ? "Version " + model_.plan().game->version
                   : model_.plan().launcher ? "Launcher " + model_.plan().launcher->version
                                            : model_.plan().assets.front().title) +
                  " is available";
        if (!model_.deferred())
            color = colors().accent;
        break;
    case UpdateState::blocked:
    case UpdateState::stale:
    case UpdateState::failed:
        updates = model_.update_detail();
        break;
    }
    fact("Updates", updates, color);
}

// ---- pages

void Pages::home() {
    const auto &c = colors();
    const auto state = model_.start_state();
    const auto area = ImGui::GetContentRegionAvail();
    const auto origin = ImGui::GetCursorScreenPos();
    const float hero = std::clamp(area.y * 0.56F, px(230), px(460));
    auto *draw = ImGui::GetWindowDrawList();
    circuit(draw, origin, {origin.x + area.x, origin.y + hero}, true);
    const float left = px(40), button_height = px(104);
    const float button_width_ = std::min(px(340), area.x - 2 * left);
    ImGui::SetCursorPos({left, hero - button_height * 0.62F});
    const bool ready = state == StartState::ready;
    const bool enhanced_unavailable = ready &&
                                      model_.enhancements.experience == app::Experience::enhanced &&
                                      !model_.supports_enhanced();
    const bool can_play = model_.can_play();
    // Only a reason why Play is off. The list below names version, experience and save.
    const char *blocked = nullptr;
    if (!ready)
        blocked = "Repair it first";
    else if (!model_.launcher_problem().empty())
        blocked = "A newer launcher is needed";
    else if (enhanced_unavailable)
        blocked = "Needs a newer game version";
    else if (!model_.save_choice_problem().empty())
        blocked = "Choose an experience first";
    else if (model_.shares_classic_progress() && !model_.supports_shared_progress())
        blocked = "Needs a newer game version";
    if (focus_ && ready) {
        ImGui::SetKeyboardFocusHere();
        focus_ = false;
    }
    if (play_button("PLAY", blocked, can_play, {button_width_, button_height}))
        model_.play();
    ImGui::SetCursorPos({left, hero + button_height * 0.38F + px(22)});
    ImGui::BeginChild("below", {area.x - 2 * left, 0},
                      ImGuiChildFlags_NavFlattened | ImGuiChildFlags_AutoResizeY);
    if (ready && !model_.launcher_problem().empty()) {
        paragraph(model_.launcher_problem() + " Choose a compatible game in Versions or run a "
                                              "newer setup program.",
                  colors().warn);
    } else if (enhanced_unavailable) {
        paragraph(model_.capability_problem(), colors().warn);
        if (button("Use Classic", Kind::primary))
            (void)model_.select_experience(app::Experience::classic);
    } else if (ready && !can_play && !model_.notice()) {
        paragraph("This save needs a newer game version. Select a compatible version or restore a "
                  "compatible backup.",
                  colors().warn);
    } else if (!ready && !model_.notice()) {
        paragraph(state == StartState::damaged_data
                      ? "The game's copy of your Asphalt Duell files is missing or incomplete. "
                        "Repair will ask for the disc or a folder with both files."
                      : "Some program files are missing or changed. Repair restores them and "
                        "leaves your drivers and saves alone.",
                  c.warn);
        if (button("Repair now", Kind::primary))
            model_.repair();
        ImGui::Dummy({0, px(6)});
    }
    if (!model_.display_problem.empty())
        paragraph(model_.display_problem, c.warn);
    notice();
    if (model_.installation())
        status_line();
    if (model_.update_state() == UpdateState::available && !model_.deferred()) {
        const auto label = "Update now (" + megabytes(model_.plan().download_size()) + ")";
        if (button(label.c_str()))
            model_.update_now();
        same_row(button_width("Later"));
        if (button("Later", Kind::quiet))
            model_.defer_update();
    }
    ImGui::Dummy({0, px(20)});
    ImGui::EndChild();
}

void Pages::picture() {
    title("PICTURE");
    const auto runtime = app::resolve_enhancements(
        model_.enhancements,
        app::compatible_features(app::supported_features(), model_.supported_features()));
    const bool wide = runtime.graphics.wide, native = runtime.graphics.native;
    paragraph(wide ? "Enhanced fills wide windows and screens. Choose where the picture goes and "
                     "how large it is."
                   : "The game draws a 4:3 picture. Choose where it goes and how large it is.",
              colors().muted);
    auto &display = model_.display;
    const auto before = display;
    if (monitors_.info.empty())
        refresh_monitors();
    if (monitors_.info.empty()) {
        paragraph("No monitor was found.", colors().bad);
        return;
    }
    const auto chosen = app::choose_monitor(display, monitors_.info);
    const auto &monitor = monitors_.info[chosen.index];

    // Beside the choices when there is room, so that it answers each one.
    const float room = ImGui::GetContentRegionAvail().x, sketch = px(236);
    const bool beside = room > px(740);
    const auto top_left = ImGui::GetCursorPos();
    ImGui::BeginChild("choices", {beside ? room - sketch - px(28) : 0, 0},
                      ImGuiChildFlags_NavFlattened | ImGuiChildFlags_AutoResizeY);
    if (monitors_.info.size() > 1 || chosen.substituted) {
        field_label("Monitor",
                    chosen.substituted
                        ? ("\"" + display.monitor +
                           "\" is not connected. The picture goes to another monitor until it is "
                           "back.")
                              .c_str()
                        : nullptr);
        std::vector<std::string> names;
        for (std::size_t i = 0; i < monitors_.info.size(); ++i)
            names.push_back(std::to_string(i + 1) + ": " + monitors_.info[i].name + " (" +
                            size_text(monitors_.info[i].pixels) + ")" +
                            (monitors_.info[i].primary ? ", main" : ""));
        std::vector<const char *> labels;
        for (const auto &name : names)
            labels.push_back(name.c_str());
        int index = static_cast<int>(chosen.index);
        if (choices("monitor", labels.data(), static_cast<int>(labels.size()), &index)) {
            display.monitor = monitors_.info[static_cast<std::size_t>(index)].name;
            display.monitor_index = index;
        }
    }
    field_label("Show the game");
    constexpr std::array modes{"In a window", "On the whole monitor"};
    int mode = display.mode == app::WindowMode::borderless ? 1 : 0;
    if (choices("mode", modes.data(), 2, &mode))
        display.mode = mode ? app::WindowMode::borderless : app::WindowMode::windowed;

    int top = 0, side = 0, bottom = 0, right = 0;
    (void)SDL_GetWindowBordersSize(window_, &top, &side, &bottom, &right);
    const float density = std::max(1.0F, SDL_GetWindowPixelDensity(window_));
    const auto pixels = [density](int points) {
        return static_cast<int>(static_cast<float>(points) * density);
    };
    const render::Extent frame{pixels(side + right), pixels(top + bottom)};
    if (!mode) {
        field_label("Window size");
        std::vector<std::string> names{"Standard"};
        std::vector<render::Extent> sizes{{}};
        std::string hidden;
        std::vector<render::Extent> offered(app::window_sizes.begin(), app::window_sizes.end());
        // Also when a wide one is stored and Classic shows bars beside its picture.
        if (wide || std::ranges::find(app::wide_window_sizes, display.resolution) !=
                        app::wide_window_sizes.end())
            offered.insert(offered.end(), app::wide_window_sizes.begin(),
                           app::wide_window_sizes.end());
        std::ranges::stable_sort(offered, {}, [](auto size) { return size.width * size.height; });
        for (const auto size : offered) {
            if (!app::window_fits(size, monitor, frame)) {
                hidden = hidden.empty() ? size_text(size) : hidden;
                continue;
            }
            names.push_back(size_text(size));
            sizes.push_back(size);
        }
        // A stored size that no longer fits stays visible, with the reason.
        if (!display.resolution.empty() &&
            std::ranges::find(sizes, display.resolution) == sizes.end()) {
            names.push_back(size_text(display.resolution) + " (too large)");
            sizes.push_back(display.resolution);
        }
        std::vector<const char *> labels;
        for (const auto &name : names)
            labels.push_back(name.c_str());
        int index = static_cast<int>(std::ranges::find(sizes, display.resolution) - sizes.begin());
        if (choices("size", labels.data(), static_cast<int>(labels.size()), &index))
            display.resolution = sizes[static_cast<std::size_t>(index)];
        if (!hidden.empty())
            paragraph("Sizes from " + hidden + " do not fit on this monitor, which has room for " +
                          size_text(monitor.usable) + ".",
                      colors().muted);
    }
    if (native)
        paragraph("High resolution rendering uses every pixel of the picture, so the two choices "
                  "below only apply without it.",
                  colors().muted);
    ImGui::BeginDisabled(native);
    field_label("Fit");
    constexpr std::array fits{"As large as possible", "Whole steps only"};
    int fit = display.output.scale == render::ScalePolicy::integer ? 1 : 0;
    if (choices("fit", fits.data(), 2, &fit))
        display.output.scale = fit ? render::ScalePolicy::integer : render::ScalePolicy::fit;
    paragraph(fit ? "Every pixel of the original becomes the same number of screen pixels. The "
                    "picture may be smaller."
                  : "The picture fills the height or the width. Some original pixels are one "
                    "screen pixel wider than others.",
              colors().muted);
    field_label("Pixels");
    constexpr std::array filters{"Sharp", "Smooth"};
    int filter = display.output.sampling == render::Sampling::linear ? 1 : 0;
    if (choices("filter", filters.data(), 2, &filter))
        display.output.sampling = filter ? render::Sampling::linear : render::Sampling::nearest;
    ImGui::EndDisabled();

    auto window = display.mode == app::WindowMode::borderless ? monitor.pixels
                  : display.resolution.empty() ? render::Extent{pixels(app::logical_frame.width),
                                                                pixels(app::logical_frame.height)}
                  : app::window_fits(display.resolution, monitor, {})
                      ? display.resolution
                      : app::largest_fitting_window(monitor, {}, display.resolution);
    const auto view = hd::place_screen(window, wide, !native, display.output.scale).at;
    if (display != app::DisplaySettings{}) {
        ImGui::Dummy({0, px(6)});
        if (button("Use the standard picture"))
            display = {};
    }
    ImGui::EndChild();
    const auto below = ImGui::GetCursorPos();
    if (beside)
        ImGui::SetCursorPos({top_left.x + room - sketch, top_left.y + px(34)});
    ImGui::BeginChild("sketch", {beside ? sketch : 0, 0}, ImGuiChildFlags_AutoResizeY);
    const auto f = [](int value) { return static_cast<float>(value); };
    monitor_sketch({beside ? sketch : std::min(px(360), room), px(210)},
                   {f(monitor.pixels.width), f(monitor.pixels.height)},
                   {f(window.width), f(window.height)},
                   {f(view.x), f(view.y), f(view.width), f(view.height)});
    paragraph("Picture " + std::to_string(view.width) + " x " + std::to_string(view.height) +
              " on a " + size_text(monitor.pixels) + " monitor.");
    ImGui::EndChild();
    if (beside) {
        ImGui::SetCursorPos(below);
        ImGui::Dummy({0, 0});
    }
    if (display != before)
        model_.save_display();
}

void Pages::versions() {
    title("VERSIONS");
    const auto &c = colors();
    notice();
    if (!model_.installation())
        return;
    const auto &record = model_.installation()->record();

    subtitle("Updates");
    switch (model_.update_state()) {
    case UpdateState::unavailable:
        paragraph("This build does not know an update service. Newer versions come as a new setup "
                  "program, which updates this installation and keeps your saves.",
                  c.muted);
        break;
    case UpdateState::unknown:
        paragraph("Not checked yet.", c.muted);
        break;
    case UpdateState::checking:
        paragraph("Checking...", c.muted);
        break;
    case UpdateState::current:
        paragraph("You have the newest version.");
        break;
    case UpdateState::blocked:
    case UpdateState::stale:
    case UpdateState::failed:
        paragraph(model_.update_detail(), c.warn);
        break;
    case UpdateState::available: {
        const auto &plan = model_.plan();
        const auto offer = [&](const char *label, const Release &release) {
            fact(label, release.version + ", " + release.date + ", " + megabytes(release.size));
        };
        if (plan.game)
            offer("Game", *plan.game);
        if (plan.launcher)
            offer("Launcher", *plan.launcher);
        for (const auto &package : plan.assets)
            offer(package.title.c_str(), package);
        // The notes are only on the release page; the feed signs its address.
        if (const auto page = notes_page(plan);
            !page.empty() && button("What's new", Kind::secondary))
            open_notes(page);
        if (button("Update now", Kind::primary))
            model_.update_now();
        if (!model_.deferred()) {
            same_row(button_width("Later"));
            if (button("Later", Kind::quiet))
                model_.defer_update();
        }
        break;
    }
    }
    if (model_.update_state() != UpdateState::unavailable) {
        if (button("Check for updates", Kind::secondary,
                   model_.update_state() != UpdateState::checking))
            model_.check_updates();
        same_row(button_width("All release notes"));
    }
    if (button("All release notes", Kind::secondary))
        open_notes(releases_page);
    if (model_.update_state() != UpdateState::unavailable) {
        field_label("Release channel");
        constexpr std::array channels{"Stable", "Experimental"};
        int channel = model_.settings.channel == Channel::experimental ? 1 : 0;
        if (choices("channel", channels.data(), 2, &channel))
            model_.set_channel(channel ? Channel::experimental : Channel::stable);
        if (channel)
            paragraph("Experimental versions are for trying things early. They may have faults "
                      "and may not race against stable versions.",
                      c.warn);
    }

    subtitle("Game versions");
    struct Row {
        std::string version, about;
        bool installed{}, active{}, removable{}, usable{};
        std::string problem;
    };
    std::vector<Row> rows;
    for (const auto &version : record.versions) {
        if (version.component != Component::game)
            continue;
        Row row{version.version,
                megabytes(version.installed_size),
                true,
                version.version == record.game.active,
                version.version != record.game.active,
                true,
                {}};
        if (row.active)
            row.about = "selected";
        else if (version.version == record.game.previous)
            row.about = "used before";
        if (version.health == Health::failed)
            row.problem = "It did not start on this computer.";
        if (!version.revoked.empty())
            row.problem = "Withdrawn: " + version.revoked;
        if (auto requirement =
                launcher_requirement(launcher_version(), version.version, version.min_launcher);
            !requirement.empty()) {
            row.usable = false;
            row.problem = requirement;
        }
        rows.push_back(std::move(row));
    }
    if (model_.feed())
        for (const auto &release :
             releases_for(model_.feed()->feed, Component::game, build_target()))
            if (!record.find(Component::game, release.version))
                rows.push_back({release.version, "download, " + megabytes(release.size), false,
                                false, false, release.revoked.empty() && !model_.feed()->expired,
                                release.revoked.empty() ? "" : "Withdrawn: " + release.revoked});
    std::ranges::sort(rows, [](const Row &a, const Row &b) { return older(b.version, a.version); });
    for (const auto &row : rows) {
        ImGui::PushID(row.version.c_str());
        separator();
        fact(row.version.c_str(), row.about, row.active ? c.accent : c.muted);
        if (!row.problem.empty())
            paragraph(row.problem, c.warn);
        const bool noted = release_notes(Component::game, row.version);
        if (!row.active) {
            const auto use = (row.installed ? "Use " : "Download and use ") + row.version;
            if (noted)
                same_row(button_width(use.c_str()));
            if (button(use.c_str(), Kind::secondary, row.usable))
                model_.use_version(row.version);
            if (row.removable) {
                const auto remove = "Remove " + row.version;
                same_row(button_width(remove.c_str()));
                if (confirm_ == remove) {
                    if (button(("Really remove " + row.version).c_str(), Kind::danger)) {
                        confirm_.clear();
                        model_.remove_version(row.version);
                        ImGui::PopID();
                        break; // the list changed
                    }
                } else if (button(remove.c_str(), Kind::quiet)) {
                    confirm_ = remove;
                }
            }
        }
        ImGui::PopID();
    }

    if (const auto assets = model_.installation()->assets(); !assets.empty()) {
        subtitle("Extra content");
        for (const auto &package : assets) {
            ImGui::PushID(package.archive().c_str());
            fact(package.title.c_str(),
                 package.version + ", " + megabytes(package.installed_size()));
            release_notes(Component::assets, package.version, package.asset.name);
            // Only what the player asked for can go again.
            if (const auto *optional = model_.optional_package(package.asset.name);
                optional && optional->need == package.asset &&
                confirmed_button("Remove", "remove-" + package.asset.name,
                                 model_.work() == Work::none && !model_.playing()))
                model_.remove_package(package.asset.name);
            ImGui::PopID();
        }
    }

    subtitle("Racing against friends");
    if (const auto *active = record.find(Component::game, record.game.active)) {
        paragraph("Both players need matching rules, protocol and arithmetic. Choose the same "
                  "version on both computers first. Arithmetic can still differ between "
                  "processors, and the game then refuses the race instead of letting it drift "
                  "apart.",
                  c.muted);
        fact("Rules", std::to_string(active->lan.rules));
        fact("Protocol", std::to_string(active->lan.protocol));
        fact("Arithmetic", active->lan.arithmetic.empty() ? "unknown" : active->lan.arithmetic);
        const auto summary = "Mini Car Racing " + active->version + " (" + active->revision + ", " +
                             active->target + "), rules " + std::to_string(active->lan.rules) +
                             ", protocol " + std::to_string(active->lan.protocol) +
                             ", arithmetic " + active->lan.arithmetic;
        if (button("Copy for a friend"))
            (void)SDL_SetClipboardText(summary.c_str());
    }
}

void Pages::saves() {
    title("SAVES");
    paragraph("Classic always uses Classic progress. Enhanced uses its own progress unless you "
              "choose to share Classic progress under Experience. The backups below belong to "
              "the save that Play opens.",
              colors().muted);
    fact("Selected profile",
         model_.enhancements.experience == app::Experience::classic ? "Classic" : "Enhanced");
    const char *save = model_.enhancements.experience == app::Experience::classic
                           ? "Classic progress"
                           : (model_.shares_classic_progress() ? "Classic progress (shared)"
                                                               : "Enhanced progress");
    fact("Save in use", save);
    fact("Progress file",
         model_.shares_classic_progress() || model_.enhancements.experience ==
                                                 app::Experience::classic
             ? platform::utf8(model_.profile().filename())
             : "enhanced/" + platform::utf8(model_.profile().filename()));
    notice();
    location("Your saves and settings", model_.user_dir());
    subtitle("Backups");
    if (!backups_)
        backups_ = model_.backups();
    if (backups_->empty()) {
        paragraph("No backups yet. The first one is made when you change versions.",
                  colors().muted);
        return;
    }
    for (std::size_t i = 0; i < backups_->size(); ++i) {
        const auto backup = (*backups_)[i];
        ImGui::PushID(static_cast<int>(i));
        separator();
        auto when = backup.taken;
        std::ranges::replace(when, 'T', ' ');
        std::erase(when, 'Z');
        fact(when.substr(0, 10).c_str(), when.substr(11) + " UTC, from version " + backup.version);
        const auto label = "Restore backup " + std::to_string(i + 1);
        if (confirm_ == label) {
            if (button("Replace current saves", Kind::danger)) {
                confirm_.clear();
                model_.restore(backup);
                backups_.reset();
                ImGui::PopID();
                return;
            }
            same_row(button_width("Keep current"));
            if (button("Keep current", Kind::quiet))
                confirm_.clear();
        } else if (button(label.c_str())) {
            confirm_ = label;
        }
        ImGui::PopID();
    }
}

void Pages::repair_page() {
    title("REPAIR");
    paragraph("Check compares every file with what was installed. Repair restores only what is "
              "damaged. Neither touches your saves.",
              colors().muted);
    notice();
    if (button("Check everything", Kind::primary))
        model_.verify();
    same_row(button_width("Repair"));
    if (button("Repair"))
        model_.repair();
    if (model_.installation()) {
        const auto &paths = model_.installation()->paths();
        location("Installation", paths.root);
        location("The game's copy of your Asphalt Duell files", paths.original());
        paragraph("This copy is what lets you play without the disc. Deleting it means importing "
                  "from the disc again.",
                  colors().muted);
    }
    subtitle("Temporary files");
    paragraph("The game rebuilds these when it needs them.", colors().muted);
    if (button("Remove temporary files"))
        model_.clear_caches();
    subtitle("Diagnostics");
    paragraph("The log stays on this computer. Personal folder names are left out of it.",
              colors().muted);
    if (button("Open log folder"))
        open_folder(model_.user_dir() / "logs");
}

void Pages::settings_page() {
    title("SETTINGS");
    auto &settings = model_.settings;
    const auto before = settings;
    field_label("Text size");
    constexpr std::array sizes{"100%", "125%", "150%", "175%", "200%"};
    int size = std::clamp((settings.text_scale - 100 + 12) / 25, 0, 4);
    if (choices("text", sizes.data(), 5, &size))
        settings.text_scale = 100 + 25 * size;
    ImGui::Dummy({0, px(4)});
    (void)toggle("High contrast", &settings.high_contrast);
    (void)toggle("Reduce motion", &settings.reduced_motion, "Cars and progress lanes stand still.");
    subtitle("Behavior");
    (void)toggle("Come back here after the game", &settings.keep_open,
                 "Otherwise this window closes once the game is on screen.");
    if (model_.update_state() != UpdateState::unavailable)
        (void)toggle("Look for updates when this window opens", &settings.check_on_start,
                     "One request to the update server. Nothing is installed without your choice.");
    bool listed = model_.menu_state().ours;
    const auto owner = menu_owner(true);
    if (toggle("Show in the applications menu", &listed, owner.empty() ? nullptr : owner.c_str()))
        model_.show_in_menu(listed);
    if (!(settings == before))
        model_.save_settings();
    subtitle("About");
    paragraph("An independent reconstruction for owners of Asphalt Duell. It contains no files "
              "from the original game and is not affiliated with its publishers.",
              colors().muted);
    if (model_.installation() && button("Licenses"))
        open_folder(model_.installation()->directory(
            Component::launcher, model_.installation()->record().launcher.active));
}

// ---- first use and recovery

void Pages::setup() {
    const auto &c = colors();
    const auto &setup = model_.setup();
    const float width = content_width();
    if (setup.finished) {
        title("READY TO RACE");
        paragraph(setup.originals
                      ? "Your Asphalt Duell files were copied and checked. You can eject the disc, "
                        "and move or delete an image or temporary copy of it. The game no longer "
                        "needs them."
                      : "The installed copy of your Asphalt Duell files was checked and is "
                        "complete. Your saves are as they were.");
        field_label("Installed in");
        paragraph(platform::utf8(setup.destination->root), c.muted);
        paragraph("Keep the \"data\" folder in there: it holds the game's own copy.", c.muted);
        notice();
        ImGui::Dummy({0, px(8)});
        const auto owner = menu_owner(add_to_menu_);
        if (toggle("Add to the applications menu", &add_to_menu_,
                   owner.empty() ? nullptr : owner.c_str()))
            focus_ = false;
        ImGui::Dummy({0, px(8)});
        if (std::exchange(focus_, false))
            ImGui::SetKeyboardFocusHere();
        if (button("Start Mini Car Racing", Kind::primary)) {
            model_.show_in_menu(add_to_menu_);
            model_.leave_for_installed();
        }
        return;
    }
    if (!model_.setup_mode()) {
        title("NOT INSTALLED YET");
        paragraph("This is the launcher on its own. Run the Mini Car Racing setup program to "
                  "install the game, or show where it is already installed.");
        notice();
        if (path_field("Folder", &locate_, width * 0.7F) && !locate_.empty())
            model_.locate(platform::from_utf8(locate_));
        if (button("Browse..."))
            browse(Pick::locate, {});
        return;
    }
    const bool checking = model_.checking_folders();
    if (!step_chosen_) {
        if (checking) {
            paragraph("Checking the folder...", c.muted);
            return;
        }
        step_chosen_ = true;
        if (setup.has_copy)
            step_ = 1;
    }
    if (step_ == 0) {
        title("YOUR ASPHALT DUELL DISC");
        paragraph("Insert the disc, choose its ISO image, or choose a folder that holds "
                  "datfile.dat and AsphaltDuell.exe. They are only read, never changed or run.");
        notice();
        search_discs();
        if (!found_.empty() && !setup.originals && source_.empty()) {
            source_ = platform::utf8(found_.front());
            model_.choose_source(found_.front());
        }
        field_label("Disc, ISO image or folder");
        if (path_field("##source", &source_, width) && !source_.empty())
            model_.choose_source(platform::from_utf8(source_));
        if (button("Choose ISO image..."))
            browse(Pick::source, platform::from_utf8(source_), Find::image);
        same_row(button_width("Choose folder..."));
        if (button("Choose folder..."))
            browse(Pick::source, platform::from_utf8(source_));
        same_row(button_width("Look for the disc again"));
        if (button("Look for the disc again"))
            searched_ = false;
        // Offered below the field, so that nothing moves under the pointer.
        for (const auto &source : found_) {
            if (source == setup.source)
                continue;
            const auto label = "Use " + platform::utf8(source);
            if (button(label.c_str())) {
                source_ = platform::utf8(source);
                model_.choose_source(source);
            }
        }
        if (checking)
            paragraph("Looking for both files...", c.muted);
        else if (search_.valid())
            paragraph("Looking for a disc...", c.muted);
        if (!setup.source_problem.empty())
            paragraph(setup.source_problem, c.bad);
        else if (setup.originals)
            paragraph("Both files are here.", c.good);
        else if (setup.has_copy)
            paragraph(
                "The installation already holds its own copy. You can go on without the disc.",
                c.good);
        separator();
        if (button("Next: where to install", Kind::primary,
                   setup.originals || setup.has_copy || checking)) {
            step_ = 1;
            model_.dismiss_notice();
            destination_.clear();
        }
        return;
    }
    title("WHERE TO INSTALL");
    if (setup.has_copy && !setup.originals)
        paragraph("This folder already holds its own copy of the game data, so you do not need the "
                  "disc.");
    else
        paragraph("About " + megabytes(setup.needed) +
                  " are needed. The game data is copied, so "
                  "the disc can leave the drive afterwards.");
    notice();
    if (destination_.empty() && setup.destination)
        destination_ = platform::utf8(setup.destination->root);
    field_label("Folder");
    if (path_field("##destination", &destination_, width) && !destination_.empty()) {
        model_.choose_destination(platform::from_utf8(destination_));
        destination_typed_ = true;
    }
    // A good answer names the exact folder; a bad one leaves what was typed.
    if (destination_typed_ && !model_.checking_folders()) {
        destination_typed_ = false;
        if (setup.destination)
            destination_.clear();
    }
    if (button("Browse..."))
        browse(Pick::destination,
               setup.destination ? setup.destination->root.parent_path() : fs::path());
    same_row(button_width("Suggested folder"));
    if (button("Suggested folder", Kind::quiet)) {
        model_.choose_destination(default_destination());
        destination_.clear();
    }
    if (checking) {
        paragraph("Checking the folder...", c.muted);
    } else if (!setup.destination_problem.empty()) {
        paragraph(setup.destination_problem, c.bad);
    } else if (setup.destination) {
        const auto &to = *setup.destination;
        if (to.existing)
            paragraph("Mini Car Racing is already here. It will be updated or repaired, and your "
                      "saves stay as they are.",
                      c.good);
        else
            paragraph(megabytes(to.free_space) + " free.", c.good);
    }
    separator();
    if (setup.originals)
        fact("From", platform::utf8(setup.source));
    if (setup.destination)
        fact("To", platform::utf8(setup.destination->root));
    if (setup.destination && !setup.ready()) {
        // Another folder than the one that already has the data.
        if (button("Next: your disc", Kind::primary))
            step_ = 0;
    } else if (button("Install", Kind::primary, setup.ready() || checking)) {
        model_.install();
    }
    same_row(button_width("Back"));
    if (button("Back"))
        step_ = 0;
    if (!setup.source_problem.empty() && !setup.has_copy)
        step_ = 0; // the disc went away
}

void Pages::problem() {
    if (model_.start_state() == StartState::missing_location) {
        title("WHERE DID IT GO?");
        paragraph("Mini Car Racing was installed here, but the folder is not available. If it is "
                  "on a USB drive or another disk, connect it and try again.");
        paragraph(platform::utf8(model_.missing_root()), colors().muted);
        notice();
        if (button("Try again", Kind::primary))
            model_.retry_location();
        separator();
        field_label("Moved it?", "Show the folder that holds it now.");
        if (path_field("##locate", &locate_, content_width()) && !locate_.empty())
            model_.locate(platform::from_utf8(locate_));
        if (button("Browse..."))
            browse(Pick::locate, {});
        return;
    }
    title("ALMOST THERE");
    paragraph("The installation was interrupted before it finished. Run the setup program again "
              "and choose the same folder; it continues with what is already there.");
    notice();
    if (button("Try to repair", Kind::primary))
        model_.repair();
}

void Pages::working(const char *heading) {
    const auto progress = model_.progress();
    title(heading);
    const float width = content_width();
    ImGui::Dummy({0, px(12)});
    {
        const Text font(Font::label, 19);
        paragraph(progress.label.empty() ? "Getting ready" : progress.label);
    }
    progress_lane(progress, width);
    if (progress.total) {
        // Tabular enough: both numbers use one unit and one format.
        paragraph(megabytes(progress.done) + " of " + megabytes(progress.total), colors().muted);
    } else {
        paragraph("Working...", colors().muted);
    }
    ImGui::Dummy({0, px(12)});
    const bool cancelling = model_.cancelling();
    if (button(cancelling ? "Stopping at a safe point..." : "Cancel", Kind::secondary,
               progress.can_cancel && !cancelling))
        model_.cancel();
    if (!progress.can_cancel && !cancelling)
        paragraph("This step is short and finishes on its own.", colors().muted);
}

void Pages::starting() {
    const auto &session = *model_.session();
    title(session.state() == GameState::starting ? "STARTING" : "RACING");
    ImGui::Dummy({0, px(12)});
    if (session.state() == GameState::starting) {
        paragraph(session.slow() ? "This takes longer than usual. The first start after an update "
                                   "can be slow. You can keep waiting, or stop and check the "
                                   "picture settings."
                                 : "Loading the game data. The game opens its own window.");
        progress_lane({"Starting the game", 0, 0, true}, content_width());
        ImGui::Dummy({0, px(12)});
        if (button("Cancel"))
            model_.cancel();
    } else {
        paragraph("The game is running. This window comes back when you are done.");
    }
}

} // namespace mcr::launcher::ui
