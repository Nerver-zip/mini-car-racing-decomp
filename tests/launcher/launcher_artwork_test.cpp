// Making enhanced artwork from the launcher: progress, stop, pause while the
// game runs, and what the player hears when it goes wrong.
#include "fixtures.hpp"

#include "mcr/launcher/artwork.hpp"

#include <thread>

using namespace fixture;
using namespace std::chrono_literals;

namespace {

using Task = Artwork::Task;

template <typename F> bool wait(Artwork &artwork, F until) {
    for (int i = 0; i < 4000; ++i) {
        artwork.update();
        if (until()) return true;
        std::this_thread::sleep_for(5ms);
    }
    return false;
}

} // namespace

int main() {
    const Folder folder("mcr-artwork");
    const auto logs = folder.path / "logs";
    const auto program = folder.path / "gäme" / fake_game().filename();
    fs::create_directories(program.parent_path());
    fs::copy_file(fake_game(), program);
    const auto mode = [&](const std::string &name) {
        put(program.parent_path() / "behavior.txt", "game 1.0.0 " + name);
    };
    const auto made = [&] {
        const auto file = program.parent_path() / "made.txt";
        const auto text = fs::exists(file) ? get(file) : std::string();
        return static_cast<std::size_t>(std::ranges::count(text, '\n'));
    };
    mode("good");

    Artwork artwork;
    const auto idle = [&] {
        return wait(artwork, [&] { return artwork.task() == Task::none && artwork.known(); });
    };
    artwork.look();
    artwork.make({"cars"}, Artwork::Device::automatic);
    check(!artwork.available() && artwork.task() == Task::none, "no game, no artwork");

    artwork.use(program, logs, 2);
    artwork.look();
    check(artwork.task() == Task::looking && idle(), "looks");
    check(artwork.groups().size() == 2 && artwork.groups()[1].title == "The cars" &&
              artwork.groups()[1].entries == 40 && !artwork.groups()[1].complete() &&
              artwork.groups()[1].bytes_left == 400 && artwork.free_space() == 5000,
          "what is missing");

    const auto version = artwork.samples_version();
    artwork.show_samples();
    check(idle() && artwork.samples().size() == 1 && artwork.samples_version() == version + 1,
          "samples");

    // Stopped half way: what is finished stays.
    artwork.make({"cars"}, Artwork::Device::graphics);
    check(wait(artwork, [&] { return artwork.progress().done >= 300; }), "progress");
    check(artwork.progress().total == 4000 && artwork.progress().group == "The cars" &&
              artwork.progress().left && artwork.device() == "Test card",
          "progress says what is made");
    artwork.stop();
    check(idle(), "stops");
    const auto kept = made();
    check(kept >= 3 && kept < 40 && artwork.groups()[1].current == kept && !artwork.paused(),
          "finished pictures are kept");
    std::this_thread::sleep_for(100ms);
    check(made() == kept, "nothing goes on after a stop");

    // A game pauses it, and it goes on by itself.
    artwork.make({"cars"}, Artwork::Device::automatic);
    check(wait(artwork, [&] { return artwork.progress().done >= 200; }), "goes on");
    artwork.hold(true);
    check(artwork.paused() && artwork.task() == Task::none, "paused");
    const auto during = made();
    std::this_thread::sleep_for(100ms);
    artwork.update();
    check(made() == during && artwork.paused(), "quiet during a race");
    artwork.hold(false);
    check(artwork.task() == Task::making && idle() && artwork.groups()[1].complete() &&
              made() == 40 && artwork.problem().empty(),
          "finishes after the race");

    // Stopped while it waits: it does not start again.
    artwork.make({"race"}, Artwork::Device::processor);
    artwork.hold(true);
    artwork.stop();
    artwork.hold(false);
    check(artwork.task() == Task::none || artwork.task() == Task::looking, "stopped for good");

    artwork.remove({"race", "cars"});
    check(idle() && made() == 0 && artwork.groups()[1].current == 0, "removed");

    mode("art-full");
    artwork.make({"race"}, Artwork::Device::automatic);
    check(idle() && artwork.problem().starts_with("The disk is full"), artwork.problem());
    mode("art-crash");
    artwork.make({"race"}, Artwork::Device::automatic);
    check(idle() && made() == 2 && artwork.problem().find("unexpectedly") != std::string::npos,
          "crash: " + artwork.problem());
    mode("good");
    artwork.make({"race"}, Artwork::Device::automatic);
    check(idle() && made() == 3 && artwork.problem().empty(), "goes on after a crash");

    // Another size is other work.
    artwork.make({"cars"}, Artwork::Device::automatic);
    artwork.use(program, logs, 4);
    check(artwork.task() == Task::none && !artwork.known(), "size changed");
    return failures ? 1 : 0;
}
