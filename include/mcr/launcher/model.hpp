#pragma once

// Everything the launcher does, without a window. The interface draws the
// public state and calls the commands; one thread uses this class, and long
// work runs in workers that hand their result back in update().

#include "mcr/app/display_settings.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/launcher/artwork.hpp"
#include "mcr/launcher/profiles.hpp"
#include "mcr/launcher/session.hpp"
#include "mcr/launcher/settings.hpp"
#include "mcr/launcher/setup.hpp"
#include "mcr/launcher/updater.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace mcr::launcher {

// What the process and the build supply. Tests replace every part.
struct Environment {
    std::filesystem::path user_dir;
    // The installation this launcher runs from; empty in a setup program.
    std::filesystem::path root;
    // Packages of a setup program: one launcher, one game, asset packages.
    std::vector<PackageSource> bundle;
    DataRules rules{canonical_rules()};
    Probe probe{probe_program};
    std::function<std::unique_ptr<HttpClient>()> http; // none: no update service
    std::optional<UpdateContext> updates;
    std::string launcher_version;
    std::function<Seconds()> now;
    std::filesystem::path menu; // this user's applications menu; empty: unknown
};

enum class StartState : std::uint8_t {
    no_installation,
    ready,
    missing_location, // remembered, but its drive or folder is not there
    partial,          // a first install that did not finish
    damaged,          // program files or the record
    damaged_data,     // the stored originals are missing or incomplete
};

enum class Work : std::uint8_t {
    none,
    installing,
    verifying,
    repairing,
    updating,
    switching,
};

struct Notice {
    enum class Kind : std::uint8_t { info, success, warning, error };
    Kind kind{};
    std::string text;
    // What the player can do about it; the interface offers it as a button.
    enum class Action : std::uint8_t {
        none,
        retry,
        locate_source,
        choose_folder,
        repair,
        restore_backup,
        reset_display
    };
    Action action{};
};

enum class UpdateState : std::uint8_t {
    unavailable, // this build has no update service
    unknown,     // not checked yet
    checking,
    current,
    available,
    blocked, // newer, but this launcher cannot manage it
    stale,   // authentic metadata that expired
    failed,  // could not be reached or verified
};

class Model {
  public:
    explicit Model(Environment environment);
    ~Model();
    Model(const Model &) = delete;
    Model &operator=(const Model &) = delete;

    // Called every frame: collects finished work and follows the game.
    void update();
    // The first picture is on screen: this launcher version works, so the
    // rest of a combined update may continue.
    void presented();

    // ---- what to show
    [[nodiscard]] StartState start_state() const noexcept { return start_; }
    [[nodiscard]] const std::optional<Installation> &installation() const noexcept {
        return installation_;
    }
    [[nodiscard]] const std::filesystem::path &missing_root() const noexcept { return missing_; }
    [[nodiscard]] Work work() const noexcept { return work_; }
    [[nodiscard]] ProgressSink::Snapshot progress() const;
    [[nodiscard]] bool cancelling() const;
    [[nodiscard]] const std::optional<Notice> &notice() const noexcept { return notice_; }
    void dismiss_notice() { notice_.reset(); }
    void retry(); // the command behind Action::retry
    [[nodiscard]] const std::optional<GameSession> &session() const noexcept { return session_; }
    [[nodiscard]] bool playing() const noexcept;
    [[nodiscard]] bool can_play() const noexcept;
    [[nodiscard]] bool setup_mode() const noexcept { return !env_.bundle.empty(); }
    // The interface should end; `relaunch` starts the entry point first.
    [[nodiscard]] bool should_exit() const noexcept { return exit_; }
    [[nodiscard]] bool relaunch() const noexcept { return relaunch_; }

    // ---- first installation. Paths and versions are taken by value, since the
    // interface passes back fields of the state that these commands replace.
    struct Setup {
        std::optional<Originals> originals;
        std::filesystem::path source;
        std::string source_problem;
        std::optional<Destination> destination;
        std::string destination_problem;
        bool has_copy{}; // the destination already holds both originals
        [[nodiscard]] bool ready() const { return destination && (originals || has_copy); }
        std::uint64_t needed{};
        bool finished{};
    };
    [[nodiscard]] const Setup &setup() const noexcept { return setup_; }
    // Looking at a folder can take seconds when a disc spins up or a drive is
    // busy, so it runs in a worker. install() waits for it.
    void choose_source(std::filesystem::path path);
    void choose_destination(std::filesystem::path path);
    [[nodiscard]] bool checking_folders() const noexcept { return look_ != nullptr; }
    void install();
    [[nodiscard]] std::vector<std::filesystem::path> suggestions() const;
    // End the setup program and start the installed launcher.
    void leave_for_installed() { exit_ = relaunch_ = true; }
    [[nodiscard]] const std::filesystem::path &root() const noexcept { return root_; }
    // Use an installation that moved or whose drive is back.
    void locate(std::filesystem::path root);
    void retry_location();
    // Leave a missing or damaged installation alone and make a new one.
    void start_over();

    // ---- the applications menu. All installations share one entry there.
    struct MenuState {
        bool ours{};                      // the entry opens this installation
        bool other{};                     // it opens another one that is still there
        std::filesystem::path other_root; // empty when that cannot be told
    };
    [[nodiscard]] const MenuState &menu_state();
    void recheck_menu() { menu_.reset(); } // it may have changed outside
    // True makes the entry open this installation, whatever it opened before.
    // False removes it only when it does.
    void show_in_menu(bool wanted);

    // ---- playing
    app::DisplaySettings display;
    std::string display_problem; // why display.cfg was reset
    void save_display();
    void reset_display();
    void play();
    void cancel(); // the running work, or a game that is still starting

    // ---- keeping it healthy
    void verify();
    void repair(const std::optional<std::filesystem::path> &source = std::nullopt);
    [[nodiscard]] const std::optional<CheckReport> &report() const noexcept { return report_; }
    [[nodiscard]] std::vector<ProfileBackup> backups() const;
    void restore(const ProfileBackup &backup);
    // The save the next Play opens and Saves manages: Classic's for Classic
    // and for Enhanced sharing Classic progress, else the Enhanced save.
    [[nodiscard]] std::filesystem::path profile() const {
        return app::session_profile(env_.user_dir, enhancements.experience,
                                    enhancements.progress);
    }
    [[nodiscard]] bool shares_classic_progress() const noexcept {
        return app::shares_classic_progress(enhancements.experience, enhancements.progress);
    }
    // The active game accepts --progress classic (its "classic-progress"
    // capability). Without it, sharing is refused instead of redirected.
    [[nodiscard]] bool supports_shared_progress() const noexcept {
        return supports_shared_progress_;
    }
    // Set when enhancements.json exists but its save choice is unreadable.
    [[nodiscard]] const std::string &save_choice_problem() const noexcept {
        return save_choice_problem_;
    }
    [[nodiscard]] const std::filesystem::path &user_dir() const noexcept { return env_.user_dir; }
    [[nodiscard]] app::FeatureSet supported_features() const noexcept {
        return supported_features_;
    }
    [[nodiscard]] bool supports_enhanced() const noexcept { return supports_enhanced_; }
    // Asset packages that the active game reads and does not have. A package
    // is named like the feature that it belongs to.
    [[nodiscard]] const std::vector<std::string> &missing_assets() const noexcept {
        return missing_assets_;
    }
    // Large packages that the active game reads if the player gets them.
    [[nodiscard]] const std::vector<OptionalPackage> &optional_packages() const noexcept {
        return optional_;
    }
    [[nodiscard]] const OptionalPackage *optional_package(std::string_view name) const noexcept;
    // Downloads those of the named packages that the feed offers.
    void get_packages(std::vector<std::string> names);
    void remove_package(std::string name);
    [[nodiscard]] const std::string &launcher_problem() const noexcept { return launcher_problem_; }
    [[nodiscard]] bool enhancements_read_only() const noexcept { return enhancements_read_only_; }
    [[nodiscard]] std::string capability_problem() const;
    [[nodiscard]] std::string shared_progress_problem() const;
    bool select_experience(app::Experience experience);
    // Never copies, merges or migrates either save; switching back to
    // separate progress reopens the existing Enhanced save.
    bool select_progress(app::EnhancedProgress progress);
    void clear_caches();

    // ---- enhanced artwork of the active game
    [[nodiscard]] Artwork &artwork() noexcept { return artwork_; }

    // ---- versions
    [[nodiscard]] UpdateState update_state() const noexcept { return update_; }
    [[nodiscard]] const std::string &update_detail() const noexcept { return update_detail_; }
    [[nodiscard]] const std::optional<UpdateCheck> &feed() const noexcept { return feed_; }
    [[nodiscard]] const UpdatePlan &plan() const noexcept { return plan_; }
    [[nodiscard]] bool deferred() const noexcept { return deferred_; }
    void check_updates();
    void update_now();
    void defer_update() { deferred_ = true; }
    void use_version(std::string version); // installed, or downloaded first
    void roll_back();
    void remove_version(std::string version);
    void set_channel(Channel channel);

    // ---- preferences
    Settings settings;
    void save_settings();
    app::EnhancementSettings enhancements;
    bool save_enhancements();

    // Appends to logs/launcher.log with personal paths replaced.
    void log(std::string_view text) const;

  private:
    struct Job;
    struct Look;
    struct Choice {
        std::optional<std::filesystem::path> source, destination;
        bool operator==(const Choice &) const = default;
    };
    void look_at(Choice choice);
    void next_look();
    void finish_look();
    void start_install();
    void find_installation();
    void open_root(const std::filesystem::path &root);
    void assess();
    bool restore_capabilities();
    void begin(Work work, std::function<void(ProgressSink &)> run, std::function<void()> finish);
    void finish_job();
    void finish_check();
    void finish_session();
    [[nodiscard]] std::filesystem::path other_profile() const;
    void fail(const std::exception_ptr &error);
    void tell(Notice::Kind kind, std::string text, Notice::Action action = {});
    void apply_pending();
    void add_to_menu();
    void refresh_menu_icon();
    void replan();
    void list_optional();
    void follow_artwork();
    void install_plan(const UpdatePlan &plan);
    // A short change on this thread, under the installation lock.
    template <typename F> bool change(F action);
    [[nodiscard]] std::filesystem::path good_display_file() const;

    Environment env_;
    Artwork artwork_;
    StartState start_{};
    std::optional<Installation> installation_;
    std::filesystem::path root_; // also while its record is unreadable
    std::filesystem::path missing_;
    Setup setup_;
    Work work_{};
    std::unique_ptr<Job> job_, check_;
    std::unique_ptr<Look> look_;
    std::vector<Choice> choices_; // still to look at
    Choice looked_;               // the last answer is about these
    bool install_wanted_{};
    std::function<void()> retry_;
    std::optional<Notice> notice_;
    std::optional<GameSession> session_;
    std::optional<CheckReport> report_;
    UpdateState update_{};
    std::string update_detail_;
    std::optional<UpdateCheck> feed_;
    UpdatePlan plan_;
    bool deferred_{};
    std::optional<MenuState> menu_; // read when it is shown
    bool exit_{}, relaunch_{};
    app::FeatureSet supported_features_{};
    bool supports_enhanced_{};
    bool supports_shared_progress_{};
    std::vector<std::string> missing_assets_;
    std::vector<OptionalPackage> optional_;
    std::set<std::string> capabilities_checked_; // version@sha256 already compared
    std::string save_choice_problem_;
    std::string launcher_problem_;
    std::string capability_problem_;
    app::EnhancementSettings persisted_enhancements_;
    bool enhancements_read_only_{};
};

// Replaces the home folder, the installation and the user name in text for
// the local log, so that the file can be shared.
[[nodiscard]] std::string redact(std::string text, const std::filesystem::path &user_dir,
                                 const std::filesystem::path &root);

} // namespace mcr::launcher
