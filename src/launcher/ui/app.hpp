#pragma once

#include "mcr/app/gamepad.hpp"
#include "mcr/launcher/model.hpp"
#include "mcr/platform/sdl_gamepads.hpp"
#include "mcr/platform/sdl_monitors.hpp"

#include "imgui.h"

#include <SDL3/SDL.h>

#include <chrono>
#include <future>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace mcr::launcher::ui {

[[nodiscard]] std::string megabytes(std::uint64_t bytes);

enum class Page { play, experience, picture, versions, saves, repair, settings };

// What a system dialog was opened for.
enum class Pick { none, source, destination, locate, repair_source };

// Draws the model. It decides nothing: every button is one model command.
class Pages {
  public:
    Pages(Model &model, SDL_Window *window) : model_(model), window_(window) {}
    ~Pages();
    void draw(ImVec2 size);
    [[nodiscard]] std::string page_name() const;
    [[nodiscard]] bool capturing_binding() const noexcept { return capture_binding_; }
    // Handles a folder or image chosen in the system's dialog, on the main thread.
    void collect_choice();
    void refresh_monitors();
    void release_controllers();

  private:
    void move_sideways();
    void rail(ImVec2 size, bool compact);
    void content();
    void home();
    void picture();
    void experience();
    void controllers();
    void graphics();
    void compare_samples(Artwork &artwork);
    void artwork_groups(Artwork &artwork, bool enabled);
    void release_samples() noexcept;
    void track_pictures(bool enabled);
    // A button that downloads the named optional packages, or why there is none.
    void package_offer(const char *label, const std::vector<std::string> &names);
    // Asks once more in place before it returns true.
    bool confirmed_button(const char *label, const std::string &key, bool enabled);
    void stop_controller_preview() noexcept;
    void reset_controller_interaction();
    void close_controllers();
    static void driving_preview(const char *title, const mcr::app::GamepadCommands &commands);
    void controller_live(const mcr::app::GamepadDeviceSnapshot *device,
                         const mcr::app::GamepadSettings &settings,
                         const mcr::app::RuntimeEnhancements &runtime);
    void controller_bindings(const mcr::app::GamepadDeviceSnapshot *device,
                             mcr::app::GamepadSettings &settings);
    void controller_calibration(const mcr::app::GamepadDeviceSnapshot *device,
                                mcr::app::GamepadSettings &settings);
    void versions();
    void saves();
    void repair_page();
    void settings_page();
    void setup();
    void problem();
    void working(const char *heading);
    void starting();
    void notice();
    void status_line();
    enum class Find { folder, image };
    void browse(Pick pick, std::filesystem::path from, Find find = Find::folder);
    void open_folder(const std::filesystem::path &path);
    void open_notes(const std::string &page);
    bool release_notes(Component component, const std::string &version,
                       const std::string &asset = {});
    void location(const char *label, const std::filesystem::path &path);
    [[nodiscard]] std::string menu_owner(bool wanted);

    Model &model_;
    SDL_Window *window_;
    std::unique_ptr<mcr::platform::SdlGamepads> gamepads_;
    Page page_{Page::play};
    bool focus_{true}; // give the main control of a new page the focus
    // Moving between the tabs and the page with left and right.
    int sideways_{};
    unsigned focused_before_{};
    bool rail_focused_{}, enter_rail_{}, enter_page_{};
    bool focus_gone_{}; // the focused control is no longer on the page
    int step_{0};
    bool step_chosen_{}; // an installation with its own copy skips the disc page
    bool destination_typed_{};
    bool add_to_menu_{true};
    std::string source_, destination_, locate_, repair_source_;
    std::string selected_version_;
    std::string confirm_; // the action waiting for a second press
    // A drive may take seconds to spin up, so it is searched elsewhere.
    void search_discs();
    std::vector<std::filesystem::path> found_;
    std::future<std::vector<std::filesystem::path>> search_;
    bool searched_{};
    std::optional<std::vector<ProfileBackup>> backups_;
    platform::Monitors monitors_;

    struct Choice {
        std::mutex mutex;
        Pick pick{};
        std::optional<std::string> path;
        bool unavailable{};
    };
    std::shared_ptr<Choice> choice_{std::make_shared<Choice>()};
    std::string dialog_problem_;
    bool reset_scroll_{};
    bool controllers_page_{};
    bool graphics_page_{};
    bool focus_graphics_link_{};
    struct SampleImages {
        std::string title;
        SDL_Texture *before{}, *after{};
    };
    std::vector<SampleImages> samples_;
    unsigned sample_version_{};
    int sample_{};
    float compare_{0.5F}; // where the divider is
    bool focus_controller_link_{};
    std::uint32_t preview_actions_{};
    std::int32_t preview_instance_{-1};
    int controller_player_{};
    int controller_section_{};
    bool capture_binding_{};
    std::chrono::steady_clock::time_point capture_end_{};
    std::size_t capture_action_{};
    unsigned capture_slot_{};
    std::optional<mcr::app::GamepadDeviceSnapshot> previous_pad_;
    std::optional<mcr::app::GamepadBinding> pending_binding_;
    std::vector<std::pair<std::size_t, unsigned>> pending_conflicts_;
    std::string rumble_preview_id_;
    std::int32_t rumble_preview_instance_id_{-1};
    std::chrono::steady_clock::time_point rumble_preview_end_{};
};

} // namespace mcr::launcher::ui
