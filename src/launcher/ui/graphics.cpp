#include "app.hpp"
#include "theme.hpp"

#include "mcr/app/asset_package.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/platform/files.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::launcher::ui {
namespace {
namespace fs = std::filesystem;
using app::Feature;

constexpr std::array picture_features{Feature::native_rendering, Feature::widescreen,
                                      Feature::enhanced_textures, Feature::texture_filtering};
struct Preset {
    const char *name;
    std::array<bool, picture_features.size()> on;
    const char *text;
};
constexpr std::array presets{
    Preset{"Original look", {false, false, false, false},
           "The 640x480 picture and artwork of the original, with your other Enhanced features."},
    Preset{"Sharp", {true, true, false, true},
           "Every pixel of your screen, wide where the screen is wide, with the original artwork."},
    Preset{"Full", {true, true, true, true},
           "Sharp and wide, with enhanced artwork that this computer makes from your own game."},
};

// The original look is the category switched off. A game without the category
// has the four features only.
int current_preset(app::FeatureSet features, bool category) {
    if (category && !features[Feature::graphics])
        for (const auto id : picture_features) features[id] = false;
    for (std::size_t i = 0; i < presets.size(); ++i) {
        bool same = true;
        for (std::size_t f = 0; f < picture_features.size(); ++f)
            same = same && features[picture_features[f]] == presets[i].on[f];
        if (same) return static_cast<int>(i);
    }
    return -1;
}

std::string time_text(std::chrono::seconds left) {
    const auto minutes = (left.count() + 59) / 60;
    if (minutes < 60) return "about " + std::to_string(std::max<long>(1, minutes)) + " min left";
    return "about " + std::to_string(minutes / 60) + " h " + std::to_string(minutes % 60) +
           " min left";
}

// The binary pictures that the game writes, 8 bits per channel.
SDL_Texture *load_ppm(SDL_Renderer *renderer, const fs::path &path) {
    const auto text = platform::read_text(path, 64U << 20U);
    if (!renderer || !text || !text->starts_with("P6")) return nullptr;
    std::array<int, 3> head{}; // width, height, largest value
    const char *at = text->data() + 2, *end = text->data() + text->size();
    for (auto &value : head) {
        while (at != end && (*at == ' ' || *at == '\n')) ++at;
        at = std::from_chars(at, end, value).ptr;
    }
    const auto [width, height, most] = head;
    if (width < 1 || height < 1 || width > 4096 || height > 4096 || most != 255 ||
        end - at != 1 + 3L * width * height)
        return nullptr;
    auto *texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STATIC,
                                      width, height);
    if (texture && !SDL_UpdateTexture(texture, nullptr, at + 1, 3 * width)) {
        SDL_DestroyTexture(texture);
        return nullptr;
    }
    return texture;
}

ImTextureID id_of(SDL_Texture *texture) { return reinterpret_cast<ImTextureID>(texture); }

} // namespace

void Pages::release_samples() noexcept {
    for (auto &sample : samples_)
        for (auto *texture : {sample.before, sample.after})
            if (texture) SDL_DestroyTexture(texture);
    samples_.clear();
}

void Pages::compare_samples(Artwork &artwork) {
    if (sample_version_ != artwork.samples_version()) {
        sample_version_ = artwork.samples_version();
        release_samples();
        for (const auto &sample : artwork.samples()) {
            auto *renderer = SDL_GetRenderer(window_);
            samples_.push_back({sample.title, load_ppm(renderer, sample.before),
                                load_ppm(renderer, sample.after)});
        }
        sample_ = std::min(sample_, std::max(0, static_cast<int>(samples_.size()) - 1));
    }
    if (samples_.empty()) {
        const bool busy = artwork.task() != Artwork::Task::none;
        if (button(artwork.task() == Artwork::Task::sampling ? "Making samples..."
                                                              : "Show before and after",
                   Kind::secondary, !busy))
            artwork.show_samples();
        return;
    }
    std::vector<const char *> names;
    for (const auto &sample : samples_) names.push_back(sample.title.c_str());
    (void)choices("samples", names.data(), static_cast<int>(names.size()), &sample_);
    const auto &shown = samples_[static_cast<std::size_t>(sample_)];
    if (!shown.before || !shown.after) {
        paragraph("The samples could not be opened.", colors().warn);
        return;
    }
    float w = 1, h = 1;
    (void)SDL_GetTextureSize(shown.before, &w, &h);
    const float width = std::min(px(640), ImGui::GetContentRegionAvail().x);
    const ImVec2 size{width, width * h / w};
    const auto min = ImGui::GetCursorScreenPos();
    const ImVec2 max{min.x + size.x, min.y + size.y};
    // Dragging works anywhere on the picture; the slider below does the same
    // for the keyboard and a controller.
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
    (void)ImGui::InvisibleButton("compare", size);
    ImGui::PopItemFlag();
    if (ImGui::IsItemActive())
        compare_ = std::clamp((ImGui::GetIO().MousePos.x - min.x) / size.x, 0.0F, 1.0F);
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    auto *draw = ImGui::GetWindowDrawList();
    const float middle = std::round(min.x + size.x * compare_);
    draw->AddImage(id_of(shown.after), min, max);
    draw->AddImage(id_of(shown.before), min, {middle, max.y}, {0, 0}, {compare_, 1});
    draw->AddRectFilled({middle - px(1.5F), min.y}, {middle + px(1.5F), max.y}, colors().accent);
    const Text font(Font::label, 15);
    const auto mark = [&](const char *text, bool right) {
        const auto extent = ImGui::CalcTextSize(text);
        const float x = right ? max.x - extent.x - px(12) : min.x + px(12);
        const float y = max.y - extent.y - px(10);
        draw->AddRectFilled({x - px(6), y - px(3)}, {x + extent.x + px(6), y + extent.y + px(3)},
                            colors().ground, px(3));
        draw->AddText({x, y}, colors().text, text);
    };
    if (compare_ > 0.2F) mark("Original", false);
    if (compare_ < 0.8F) mark("Enhanced", true);
    int percent = static_cast<int>(std::lround(compare_ * 100));
    if (percentage("Move the divider", &percent)) compare_ = static_cast<float>(percent) / 100.0F;
}

bool Pages::confirmed_button(const char *label, const std::string &key, bool enabled) {
    if (confirm_ != key) {
        if (button(label, Kind::quiet, enabled)) confirm_ = key;
        return false;
    }
    const auto sure = std::string(label) + " now";
    const bool pressed = button(sure.c_str(), Kind::danger, enabled);
    same_row(button_width("Keep it"));
    if (button("Keep it", Kind::quiet) || pressed) confirm_.clear();
    return pressed;
}

void Pages::artwork_groups(Artwork &artwork, bool enabled) {
    const auto device = static_cast<Artwork::Device>(
        std::clamp(model_.settings.artwork_device, 0, 2));
    const bool idle = artwork.task() != Artwork::Task::making && !artwork.paused();
    std::uint64_t used = 0, wanted = 0;
    std::vector<std::string> missing, present;
    for (const auto &group : artwork.groups()) {
        used += group.bytes, wanted += group.bytes_left;
        if (!group.complete()) missing.push_back(group.key);
        if (group.bytes) present.push_back(group.key);
    }
    const bool room = artwork.free_space() > wanted + (256U << 20U);
    if (artwork.paused()) {
        paragraph("Paused while the game or this window needs the computer.", colors().muted);
        if (button("Stop making artwork")) artwork.stop();
    } else if (!idle) {
        const auto &progress = artwork.progress();
        const auto label =
            progress.group.empty() ? std::string("Getting ready") : "Making: " + progress.group;
        progress_lane({label, progress.done, progress.total, true},
                      std::min(px(640), ImGui::GetContentRegionAvail().x));
        auto text = label;
        if (progress.total)
            text += ", " + std::to_string(progress.done * 100U / progress.total) + "%";
        if (progress.left) text += ", " + time_text(*progress.left);
        paragraph(text);
        paragraph("You can play meanwhile: making waits until you are back. Closing this window "
                  "stops it. What is finished is always kept.",
                  colors().muted);
        if (button("Stop making artwork")) artwork.stop();
    } else if (!missing.empty()) {
        const auto label = "Make all artwork (" + megabytes(wanted) + ")";
        if (button(label.c_str(), Kind::primary, enabled && room)) artwork.make(missing, device);
        if (!room)
            paragraph("That needs more free space. Make fewer groups, or choose the standard size.",
                      colors().warn);
    } else {
        paragraph("All artwork is ready.", colors().good);
    }

    for (const auto &group : artwork.groups()) {
        ImGui::PushID(group.key.c_str());
        ImGui::Dummy({0, px(2)});
        std::string state;
        if (group.complete()) state = "Ready, " + megabytes(group.bytes);
        else {
            if (group.current)
                state = std::to_string(group.current) + " of " + std::to_string(group.entries) +
                        " ready, " + megabytes(group.bytes) + ". ";
            else if (group.outdated)
                state = "Has to be made again. ";
            state += "Needs " + megabytes(group.bytes_left) + ".";
        }
        fact(group.title.c_str(), state, group.complete() ? colors().good : 0);
        if (idle) {
            auto name = group.title;
            name[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[0])));
            const auto make = "Make " + name, remove = "Remove " + name;
            if (!group.complete()) {
                if (button(make.c_str(), Kind::secondary,
                           enabled && artwork.free_space() > group.bytes_left + (256U << 20U)))
                    artwork.make({group.key}, device);
                if (group.bytes) same_row(button_width(remove.c_str()));
            }
            if (group.bytes && confirmed_button(remove.c_str(), "remove-" + group.key, enabled))
                artwork.remove({group.key});
        }
        ImGui::PopID();
    }
    separator();
    fact("On this disk", (used ? megabytes(used) + " used, " : std::string()) +
                             megabytes(artwork.free_space()) + " free");
    if (!artwork.device().empty()) fact("Made with", artwork.device());
    if (!artwork.device_note().empty())
        paragraph("The processor is used instead of the graphics card: " + artwork.device_note() +
                      ". That takes several times longer.",
                  colors().muted);
    if (idle && !present.empty() &&
        confirmed_button("Remove all artwork", "remove-artwork", enabled))
        artwork.remove(present);
}

void Pages::package_offer(const char *label, const std::vector<std::string> &names) {
    std::uint64_t size = 0;
    for (const auto &name : names)
        if (const auto *package = model_.optional_package(name); package && package->offer)
            size += package->offer->size;
    const auto name = std::string(label) + " (" + megabytes(size) + ")";
    if (size) {
        if (button(name.c_str(), Kind::secondary,
                   model_.work() == Work::none && !model_.playing()))
            model_.get_packages(names);
        return;
    }
    switch (model_.update_state()) {
    case UpdateState::unavailable:
        paragraph("This build has no download service.", colors().muted);
        break;
    case UpdateState::checking:
        paragraph("Looking for the download...", colors().muted);
        break;
    case UpdateState::current:
    case UpdateState::available:
    case UpdateState::blocked:
        paragraph("There is no download for this game version yet.", colors().muted);
        break;
    case UpdateState::unknown:
    case UpdateState::stale:
    case UpdateState::failed:
        paragraph(model_.update_detail(), colors().warn);
        if (button("Look for the download", Kind::secondary, model_.work() == Work::none))
            model_.check_updates();
        break;
    }
}

// The project's own tracks need no artwork made here: it is drawn already.
void Pages::track_pictures(bool enabled) {
    const std::string name(app::parse_asset_need(app::experimental_league_hd_assets)->name),
        tracks(app::parse_asset_need(app::experimental_league_assets)->name);
    const auto *large = model_.optional_package(name), *base = model_.optional_package(tracks);
    if (!large || !base) return;
    // Nothing to offer to someone who plays the original's courses only.
    const auto on = app::compatible_features(
        model_.enhancements.requested,
        app::compatible_features(app::supported_features(), model_.supported_features()));
    if (!on[app::Feature::experimental_league] && large->installed.empty()) return;
    subtitle("Off the Road in high definition");
    paragraph("The 21 tracks of Off the Road, drawn at twice the size by this project. They are "
              "downloaded instead of made on this computer, and shown with Enhanced textures.",
              colors().muted);
    if (large->installed.empty()) {
        if (base->installed.empty()) package_offer("Download tracks and pictures", {tracks, name});
        else package_offer("Download the pictures", {name});
        return;
    }
    fact("Pictures", "Ready, " + megabytes(large->installed_size), colors().good);
    if (base->installed.empty()) {
        paragraph("The tracks themselves are not here yet.", colors().warn);
        package_offer("Download the tracks", {tracks});
    }
    if (confirmed_button("Remove these pictures", "remove-" + name,
                         enabled && model_.work() == Work::none && !model_.playing()))
        model_.remove_package(name);
}

void Pages::graphics() {
    title("GRAPHICS");
    const char *back = "Back to experience";
    if (const float width = button_width(back);
        ImGui::GetContentRegionAvail().x > ImGui::GetItemRectSize().x + width + px(16))
        ImGui::SameLine(0, ImGui::GetContentRegionAvail().x - ImGui::GetItemRectSize().x - width);
    if (button(back, Kind::quiet)) {
        graphics_page_ = false;
        focus_graphics_link_ = reset_scroll_ = true;
        return;
    }
    notice();
    auto &settings = model_.enhancements;
    const auto before = settings;
    const bool writable = !model_.enhancements_read_only();
    const auto supported =
        app::compatible_features(app::supported_features(), model_.supported_features());

    subtitle("Quality");
    const bool category = supported[Feature::graphics];
    int preset = current_preset(settings.requested, category);
    std::vector<const char *> names;
    for (const auto &entry : presets) names.push_back(entry.name);
    ImGui::BeginDisabled(!writable);
    if (choices("quality", names.data(), static_cast<int>(names.size()), &preset)) {
        const auto &on = presets[static_cast<std::size_t>(preset)].on;
        const bool any = std::ranges::find(on, true) != on.end();
        if (category) settings.requested[Feature::graphics] = any;
        if (any || !category)
            for (std::size_t i = 0; i < picture_features.size(); ++i)
                settings.requested[picture_features[i]] = on[i];
    }
    ImGui::EndDisabled();
    paragraph(preset < 0 ? "Your own choice of features."
                         : presets[static_cast<std::size_t>(preset)].text,
              colors().muted);
    ImGui::Dummy({0, px(4)});
    const bool open = !category || settings.requested[Feature::graphics];
    for (const auto id : picture_features) {
        if (!open) break;
        const auto &feature = app::feature_definitions[static_cast<std::size_t>(id)];
        ImGui::BeginDisabled(!writable || !supported[id]);
        (void)toggle(feature.name.data(), &settings.requested[id], feature.description.data());
        ImGui::EndDisabled();
        if (!supported[id]) paragraph("Unavailable in this game version.", colors().warn);
        const auto window = model_.display.resolution; // empty: the original 640x480
        if (id == Feature::widescreen && supported[id] && settings.requested[id] &&
            model_.display.mode == app::WindowMode::windowed &&
            (window.empty() || window.width * 3 <= window.height * 4)) {
            paragraph("Your window has the original shape, so there is nothing more to show. "
                      "Choose a wide window or the whole monitor.",
                      colors().warn);
            if (button("Choose a window")) {
                graphics_page_ = false;
                reset_scroll_ = true;
                page_ = Page::picture;
                refresh_monitors();
            }
        }
    }

    auto &artwork = model_.artwork();
    subtitle("Enhanced artwork");
    if (!artwork.available()) {
        paragraph("This game version cannot make enhanced artwork. Update the game to use it.",
                  colors().warn);
    } else {
        if (!artwork.known() && artwork.task() == Artwork::Task::none &&
            artwork.problem().empty())
            artwork.look();
        paragraph("Sharper courses, cars and menus, made on this computer from your own copy of "
                  "the game. Nothing is downloaded or sent anywhere, and your game files stay as "
                  "they are. Without it, the original artwork is shown.",
                  colors().muted);
        compare_samples(artwork);
        const bool idle = artwork.task() != Artwork::Task::making && !artwork.paused();
        field_label("Size", "The large size looks a little finer on 4K screens. It takes four "
                            "times the space and more graphics memory.");
        constexpr std::array sizes{"Standard (2x)", "Large (4x)"};
        int size = settings.texture_scale == 4 ? 1 : 0;
        ImGui::BeginDisabled(!writable || !idle);
        if (choices("size", sizes.data(), 2, &size)) settings.texture_scale = size ? 4 : 2;
        field_label("Make it with");
        constexpr std::array devices{"Automatic", "Graphics card", "Processor"};
        if (choices("device", devices.data(), 3, &model_.settings.artwork_device))
            model_.save_settings();
        ImGui::EndDisabled();
        ImGui::Dummy({0, px(6)});
        if (!artwork.problem().empty()) paragraph(artwork.problem(), colors().bad);
        if (artwork.known()) artwork_groups(artwork, writable);
        else if (artwork.task() == Artwork::Task::looking)
            paragraph("Looking at the artwork that exists...", colors().muted);
        else if (button("Try again")) artwork.look();
    }
    track_pictures(writable);
    if (settings != before) model_.save_enhancements();
}

} // namespace mcr::launcher::ui
