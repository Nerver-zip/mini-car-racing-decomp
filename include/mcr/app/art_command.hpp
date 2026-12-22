#pragma once

#include "mcr/app/game_data.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace mcr::app {

// Enhanced art is only ever made on this computer from the player's own game.
// It takes long to make, so it is not in the folder of disposable caches.
[[nodiscard]] std::filesystem::path art_cache(const std::filesystem::path &user_dir);

enum class ArtBackend { automatic, graphics, processor };
struct ArtCommand {
    enum class Task { none, make, status, remove, device, samples } task{Task::none};
    std::vector<std::string> groups; // all when empty
    int scale{2};
    ArtBackend backend{ArtBackend::automatic};
    unsigned threads{}; // of the processor; 0 chooses
    unsigned long parent{}; // stop when this process, which started us, is gone
    std::filesystem::path cache;
};

// Runs the command and prints one JSON object per line:
//   {"event":"device","backend":"graphics","name":"..."}
//   {"event":"plan","entries":N,"pictures":N,"pixels":N,"free":BYTES}
//   {"event":"progress","entry":N,"group":"cars","pixels":DONE,"seconds":S}
//   {"event":"done","entry":N,"group":"cars","bytes":N}
//   {"event":"problem","entry":N,"reason":"...","code":"no-space"}
//   {"event":"status","groups":[{"key":..,"title":..,"entries":N,"current":N,
//     "outdated":N,"bytes":N,"pixels_left":N,"bytes_left":N}],"free":BYTES}
//   {"event":"sample","title":"Cars","before":"FILE","after":"FILE"}, both PPM
//   {"event":"end","result":"complete|incomplete|stopped","seconds":S}
// It can be stopped at any time. The next run goes on with the first entry
// that is not complete.
int run_art_command(const ArtCommand &command, const GameFiles &files);

} // namespace mcr::app
