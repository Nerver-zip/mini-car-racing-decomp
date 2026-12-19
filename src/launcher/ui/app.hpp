#pragma once

#include "mcr/launcher/model.hpp"
#include "mcr/platform/sdl_monitors.hpp"

#include "imgui.h"

#include <SDL3/SDL.h>

#include <future>
#include <mutex>
#include <optional>
#include <string>

namespace mcr::launcher::ui {

enum class Page { play, picture, versions, saves, repair, settings };

// What a system dialog was opened for.
enum class Pick { none, source, destination, locate, repair_source };

// Draws the model. It decides nothing: every button is one model command.
class Pages {
  public:
    Pages(Model &model, SDL_Window *window) : model_(model), window_(window) {}
    void draw(ImVec2 size);
    [[nodiscard]] std::string page_name() const;
    // Handles a folder or image chosen in the system's dialog, on the main thread.
    void collect_choice();
    void refresh_monitors();

  private:
    void move_sideways();
    void rail(ImVec2 size, bool compact);
    void content();
    void home();
    void picture();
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
    void location(const char *label, const std::filesystem::path &path);
    void menu_entry(bool wanted);

    Model &model_;
    SDL_Window *window_;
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
    std::optional<bool> in_menu_;
    platform::Monitors monitors_;

    struct Choice {
        std::mutex mutex;
        Pick pick{};
        std::optional<std::string> path;
        bool unavailable{};
    };
    std::shared_ptr<Choice> choice_{std::make_shared<Choice>()};
    std::string dialog_problem_;
};

} // namespace mcr::launcher::ui
