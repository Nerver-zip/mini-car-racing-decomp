// Two installations on one computer share one entry in the applications menu.
#include "fixtures.hpp"

#include "mcr/launcher/model.hpp"
#include "mcr/platform/desktop.hpp"

#include <thread>

using namespace fixture;
using namespace std::chrono_literals;

namespace {

constexpr const char *entry_key = "mini-car-racing-launcher";
constexpr const char *entry_name = "Mini Car Racing";

std::optional<platform::MenuTarget> entry(const fs::path &menu) {
    return platform::read_menu_entry(menu, entry_key, entry_name);
}
bool opens(const fs::path &menu, const fs::path &root) {
    const auto found = entry(menu);
    std::error_code error;
    return found && fs::equivalent(found->program, entry_point(root), error);
}

void check_format() {
    using platform::desktop_entry, platform::parse_desktop_entry;
    for (const std::string folder :
         {"/games/plain", "/Jogos \u00e9/a b", "/odd/100%/\"q\"/$x/`y`", "/back\\slash/two\\\\"}) {
        const auto program = platform::from_utf8(folder + "/MiniCarRacing");
        const auto icon = platform::from_utf8(folder + "/launcher/1.0.0/icon.png");
        const auto read =
            parse_desktop_entry(desktop_entry({entry_key, entry_name, "comment", program, icon}));
        check(read.program == program && read.icon == icon,
              "an entry reads back as written: " + folder + " -> " + platform::utf8(read.program));
    }
    const auto edited = parse_desktop_entry(
        "[Desktop Entry]\nName=x\nExec=gamemoderun \"/games/a/MiniCarRacing\"\nIcon=car\n"
        "[Desktop Action other]\nExec=/bin/false\n");
    check(edited.program == "gamemoderun" && edited.icon == "car", "an entry the player edited");
    check(parse_desktop_entry("").program.empty() &&
              parse_desktop_entry("Exec=/x\n").program.empty(),
          "no entry in the text");
}

} // namespace

int main() {
    check_format();

    const Folder folder("mcr-menu");
    const auto user = folder.path / "user";
    const auto menu = folder.path / "menu é" / "applications";
    const auto media = make_originals(folder.path / "disc");
    const auto packages = folder.path / "packages";
    const auto first = folder.path / "first é", second = folder.path / "second";
    MemoryServer server;
    Publisher publisher;
    const auto environment = [&](const std::string &version) {
        Environment result;
        result.user_dir = user;
        result.rules = rules();
        result.launcher_version = version;
        result.now = [] { return at("2026-12-24T00:00:00Z"); };
        result.menu = menu;
        return result;
    };
    // Runs the setup program up to its last page.
    const auto with_setup = [&](const fs::path &root, auto last_page) {
        auto env = environment("0.1.0");
        env.bundle = {{make_package(packages, fake_game(), {Component::launcher, "0.1.0"})},
                      {make_package(packages, fake_game(), {})}};
        Model setup(env);
        const auto idle = [&] {
            for (int i = 0; i < 4000; ++i) {
                setup.update();
                if (setup.work() == Work::none && !setup.checking_folders())
                    return true;
                std::this_thread::sleep_for(5ms);
            }
            return false;
        };
        setup.choose_source(media);
        setup.choose_destination(root);
        check(idle(), "setup looked at the folders");
        setup.install();
        check(idle() && setup.setup().finished,
              "installed: " + (setup.notice() ? setup.notice()->text : "nothing"));
        put(entry_point(root), "the start program, which test packages lack");
        last_page(setup);
    };
    const auto with_launcher = [&](const fs::path &root, auto use) {
        auto env = environment("0.1.0");
        env.root = root;
        Model model(env);
        model.settings.check_on_start = false;
        model.presented();
        use(model);
    };

    with_setup(first, [&](Model &setup) {
        check(!setup.menu_state().ours && !setup.menu_state().other, "no entry yet");
        setup.show_in_menu(false);
        check(!entry(menu), "declined: none is added");
        setup.show_in_menu(true);
        check(setup.menu_state().ours && opens(menu, first), "the first installation is listed");
    });

    // Issue 53: declining the entry of a second installation keeps the first.
    with_setup(second, [&](Model &setup) {
        const auto &state = setup.menu_state();
        check(!state.ours && state.other, "the entry belongs to the other installation");
        std::error_code error;
        check(fs::equivalent(state.other_root, first, error), "and setup can say which one");
        setup.show_in_menu(false);
        check(opens(menu, first), "declined: the first installation keeps its entry");
    });
    with_launcher(second, [&](Model &model) {
        check(!model.menu_state().ours && model.menu_state().other, "Settings: not listed here");
        model.show_in_menu(false);
        check(opens(menu, first), "Settings removes only its own entry");
        model.show_in_menu(true);
        check(model.menu_state().ours && opens(menu, second), "Settings takes the entry over");
    });
    with_launcher(first, [&](Model &model) {
        check(!model.menu_state().ours && model.menu_state().other, "the first one lost it");
        model.show_in_menu(true);
        model.show_in_menu(false);
        check(!entry(menu) && !model.menu_state().other, "its own entry can be removed");
        model.show_in_menu(true);
    });
    with_setup(second, [&](Model &setup) {
        setup.show_in_menu(true);
        check(opens(menu, second), "accepted: the entry opens the new installation");
    });

    // The installation it opened is gone: nobody has to be asked.
    fs::rename(second, folder.path / "gone");
    with_launcher(first, [&](Model &model) {
        check(!model.menu_state().ours && !model.menu_state().other, "a dead entry has no owner");
        model.show_in_menu(true);
        check(model.menu_state().ours && opens(menu, first), "and is replaced");
    });

    // An entry that another program wrote is not touched unless asked.
    platform::remove_menu_entry(menu, entry_key, entry_name);
#ifdef _WIN32
    put(menu / "Mini Car Racing.lnk", "not a shortcut");
#else
    put(menu / "mini-car-racing-launcher.desktop",
        "[Desktop Entry]\nName=Mine\nExec=gamemoderun /x\nIcon=car\n");
#endif
    with_launcher(first, [&](Model &model) {
        check(model.menu_state().other && model.menu_state().other_root.empty(),
              "an unknown entry belongs to somebody else");
        model.show_in_menu(false);
        check(entry(menu).has_value(), "and stays");
        model.show_in_menu(true);
        check(opens(menu, first), "until the player asks for it");
    });

#ifndef _WIN32
    // The icon was in the folder of a launcher version that an update removed.
    const auto desktop_file = menu / "mini-car-racing-launcher.desktop";
    const auto icon = first / "launcher" / "0.1.0" / "mini-car-racing.png";
    std::error_code error;
    check(fs::equivalent(entry(menu)->icon.parent_path(), icon.parent_path(), error),
          "the icon is the installed launcher's");
    const auto with_icon = [&](const fs::path &path) {
        platform::add_menu_entry(menu, {entry_key, entry_name, "x", entry_point(first), path});
    };
    with_icon(first / "launcher" / "0.0.9" / "mini-car-racing.png");
    with_launcher(second, [](Model &) {});
    with_launcher(first, [&](Model &model) {
        check(entry(menu)->icon == icon && model.menu_state().ours, "a lost icon is renewed");
    });
    // An icon that the player chose is kept, and an unchanged entry not written.
    with_icon(folder.path / "my icon.png");
    const auto before = platform::read_text(desktop_file, 1U << 20U);
    with_launcher(first, [&](Model &) {
        check(platform::read_text(desktop_file, 1U << 20U) == before, "the player's icon stays");
    });
#endif

    // Without a known menu there is nothing to show and nothing to break.
    auto env = environment("0.1.0");
    env.root = first;
    env.menu.clear();
    Model without(env);
    without.show_in_menu(true);
    without.show_in_menu(false);
    check(!without.menu_state().ours && !without.menu_state().other, "no applications menu");
    return failures ? 1 : 0;
}
