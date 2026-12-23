#include "mcr/app/art_command.hpp"

#include "frontend/assets.hpp"

#include "mcr/hd/art_library.hpp"
#include "mcr/hd/course_art.hpp"
#include "mcr/hd/gpu_network.hpp"
#include "mcr/platform/file_lock.hpp"
#include "mcr/platform/files.hpp"
#include "mcr/render/native_gl_config.hpp"
#include "nlohmann/json.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <future>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <stop_token>
#include <thread>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN 1
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace mcr::app {
namespace {

using Json = nlohmann::ordered_json;
using Clock = std::chrono::steady_clock;
constexpr std::uint64_t spare_room = 256U << 20U; // left free on the disk

void say(const Json &line) {
    std::cout << line.dump(-1, ' ', false, Json::error_handler_t::replace) << std::endl;
}

double seconds(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

volatile std::sig_atomic_t stopped = 0;
void on_signal(int) { stopped = 1; }

// The launcher ends this process when it closes. It cannot when it crashes.
class Parent {
  public:
    explicit Parent(unsigned long id) : id_(id) {
#ifdef _WIN32
        if (id_) process_ = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(id_));
    }
    ~Parent() {
        if (process_) CloseHandle(process_);
    }
    [[nodiscard]] bool gone() const {
        return id_ && (!process_ || WaitForSingleObject(process_, 0) == WAIT_OBJECT_0);
    }
#else
    }
    [[nodiscard]] bool gone() const { return id_ && static_cast<unsigned long>(getppid()) != id_; }
#endif
    Parent(const Parent &) = delete;
    Parent &operator=(const Parent &) = delete;

  private:
    unsigned long id_;
#ifdef _WIN32
    HANDLE process_{};
#endif
};

// Playing and working come first.
void step_back() {
#ifdef _WIN32
    (void)SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
#else
    (void)!nice(10);
#endif
}

// The graphics card through a window that is never shown.
class Graphics {
  public:
    Graphics() {
        try {
            if (!SDL_Init(SDL_INIT_VIDEO)) fail("no display");
            if (!render::configure_native_gl()) fail("OpenGL");
            window_ = SDL_CreateWindow("Mini Car Racing", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
            if (!window_) fail("OpenGL window");
            context_ = SDL_GL_CreateContext(window_);
            if (!context_) fail("OpenGL 3.3");
            if (std::string missing; !render::gl::load(&missing))
                throw std::runtime_error("the graphics driver has no " + missing);
            name_ = reinterpret_cast<const char *>(glGetString(GL_RENDERER));
            network_ = std::make_unique<hd::GpuNetwork>();
        } catch (...) {
            close();
            throw;
        }
    }
    ~Graphics() { close(); }
    Graphics(const Graphics &) = delete;
    Graphics &operator=(const Graphics &) = delete;

    [[nodiscard]] const std::string &name() const noexcept { return name_; }
    // A driver that draws with the processor is slower than using that directly.
    [[nodiscard]] bool software() const {
        for (const auto *known : {"llvmpipe", "softpipe", "SwiftShader", "GDI Generic"})
            if (name_.find(known) != std::string::npos) return true;
        return false;
    }
    [[nodiscard]] hd::GpuNetwork &network() noexcept { return *network_; }

  private:
    [[noreturn]] static void fail(const char *what) {
        throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
    }
    void close() noexcept {
        network_.reset();
        if (context_) SDL_GL_DestroyContext(context_);
        if (window_) SDL_DestroyWindow(window_);
        SDL_Quit();
    }
    SDL_Window *window_{};
    SDL_GLContext context_{};
    std::string name_;
    std::unique_ptr<hd::GpuNetwork> network_;
};

std::string processor_name(unsigned threads) {
    return "Processor, " + std::to_string(threads) + (threads == 1U ? " thread" : " threads");
}

struct Device {
    std::unique_ptr<Graphics> graphics;
    hd::Workers workers;
    std::string note; // why the graphics card is not used

    [[nodiscard]] Json description() const {
        Json line{{"event", "device"},
                  {"backend", graphics ? "graphics" : "processor"},
                  {"name", graphics ? graphics->name() : processor_name(workers.threads())}};
        if (!note.empty()) line["note"] = note;
        return line;
    }
    [[nodiscard]] hd::Raster run(hd::NetworkUse use, const hd::Raster &rgb) {
        if (stopped) return {};
        const auto &network = hd::network_for(use);
        if (graphics) try {
                return graphics->network().run(network, rgb);
            } catch (const std::exception &error) {
                note = error.what();
                graphics.reset();
                say(description());
            }
        return hd::run_network(network, rgb, workers);
    }
};

Device open_device(const ArtCommand &command) {
    const auto all = std::max(1U, std::thread::hardware_concurrency());
    // One thread stays free for the desktop.
    Device device{nullptr, hd::Workers(command.threads ? command.threads : std::max(1U, all - 1U)), {}};
    if (command.backend == ArtBackend::processor) return device;
    try {
        device.graphics = std::make_unique<Graphics>();
        if (command.backend == ArtBackend::automatic && device.graphics->software()) {
            device.note = device.graphics->name() + " has no graphics hardware";
            device.graphics.reset();
        }
    } catch (const std::exception &error) {
        if (command.backend == ArtBackend::graphics) throw;
        device.note = error.what();
    }
    return device;
}

std::vector<hd::ArtGroupInfo> chosen_groups(const ArtCommand &command) {
    std::vector<hd::ArtGroupInfo> result;
    for (const auto &group : hd::art_groups())
        if (command.groups.empty() || std::ranges::find(command.groups, group.key) != command.groups.end())
            result.push_back(group);
    if (result.size() != (command.groups.empty() ? hd::art_groups().size() : command.groups.size()))
        throw std::invalid_argument("unknown art group");
    return result;
}

int make(const ArtCommand &command, const hd::ArtLibrary &library) {
    std::filesystem::create_directories(command.cache);
    const auto lock = platform::FileLock::try_lock(command.cache / "lock",
                                                   platform::FileLock::Mode::exclusive);
    if (!lock) {
        say({{"event", "problem"}, {"code", "busy"},
             {"reason", "Enhanced art is already being made by another program."}});
        return 3;
    }
    const auto start = Clock::now();
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    step_back();
    library.clean();
    auto device = open_device(command);
    say(device.description());

    struct Item {
        std::size_t entry;
        std::string_view group;
        hd::ArtLibrary::Work work;
    };
    std::vector<Item> items;
    std::uint64_t total = 0, pictures = 0;
    for (const auto &group : chosen_groups(command))
        for (const auto entry : hd::art_entries(group.group))
            if (library.state(entry) != hd::ArtLibrary::State::current) {
                const auto work = library.work(entry);
                items.push_back({entry, group.key, work});
                total += work.pixels, pictures += work.pictures;
            }
    say({{"event", "plan"}, {"entries", items.size()}, {"pictures", pictures}, {"pixels", total},
         {"free", platform::free_space(command.cache)}});

    const Parent parent(command.parent);
    const hd::ArtMaker maker(
        [&](hd::NetworkUse use, const hd::Raster &rgb) {
            if (parent.gone()) stopped = 1;
            return device.run(use, rgb);
        },
        command.scale);
    std::uint64_t finished = 0;
    std::size_t problems = 0;
    auto told = Clock::now();
    for (const auto &item : items) {
        try {
            if (platform::free_space(command.cache) < spare_room) {
                say({{"event", "problem"}, {"code", "no-space"},
                     {"reason", "There is not enough free space for more enhanced art."}});
                return 4;
            }
            library.make(item.entry, maker, device.workers.threads(), [&](std::uint64_t pixels) {
                finished += pixels;
                if (seconds(told) < 0.25) return;
                told = Clock::now();
                say({{"event", "progress"}, {"entry", item.entry}, {"group", item.group},
                     {"pixels", finished}, {"seconds", seconds(start)}});
            });
            say({{"event", "done"}, {"entry", item.entry}, {"group", item.group},
                 {"bytes", library.bytes(item.entry)}});
        } catch (const hd::Cancelled &) {
            break;
        } catch (const std::exception &error) {
            ++problems;
            say({{"event", "problem"}, {"entry", item.entry}, {"group", item.group},
                 {"code", platform::free_space(command.cache) < spare_room ? "no-space" : "failed"},
                 {"reason", error.what()}});
        }
    }
    say({{"event", "end"},
         {"result", stopped ? "stopped" : problems ? "incomplete" : "complete"},
         {"seconds", seconds(start)}});
    return stopped || problems ? 1 : 0;
}

// Small pieces of the game before and after, so that a player can judge the
// result without waiting for all of it.
struct Sample {
    std::string_view name, title;
    std::size_t resource, frame;
    hd::Rect area;
};
constexpr std::array samples{
    Sample{"course", "Courses", 0U, 0U, {5480, 2010, 192, 108}}, // starting line
    Sample{"car", "Cars", 268U, 2U, {0, 0, 64, 32}},              // number on a bonnet
    Sample{"menu", "Menus", 140U, 0U, {400, 30, 192, 108}},       // title
};

hd::Raster unpacked(const hd::ArtPicture &picture) {
    const int width = static_cast<int>(picture.width), height = static_cast<int>(picture.height);
    if (picture.format == hd::PixelFormat::bc7) {
        const auto size = static_cast<std::size_t>((width + 3) / 4 * ((height + 3) / 4)) * 16U;
        return hd::decompress_bc7(std::span(picture.bytes).first(size), width, height);
    }
    hd::Raster result(width, height, 3);
    for (std::size_t i = 0; i < result.data.size(); ++i)
        result.data[i] = std::to_integer<int>(picture.bytes[i / 3U * 4U + i % 3U]) / 255.0F;
    return result;
}

hd::Raster cut(const hd::Raster &from, int x, int y, int width, int height) {
    hd::Raster result(width, height, 3);
    for (int row = 0; row < height; ++row)
        std::copy_n(from.at(x, y + row), static_cast<std::size_t>(width) * 3U, result.at(0, row));
    return result;
}

void write_ppm(const std::filesystem::path &path, const hd::Raster &picture) {
    std::string text = "P6\n" + std::to_string(picture.width) + ' ' +
                       std::to_string(picture.height) + "\n255\n";
    for (const auto value : picture.data)
        text.push_back(static_cast<char>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F)));
    platform::write_durable(path, std::string_view(text));
}

int show_samples(const ArtCommand &command, const hd::ArtLibrary::ReadEntry &read) {
    const auto folder = command.cache / std::string(hd::art_recipe) / "samples";
    std::filesystem::create_directories(folder);
    std::optional<Device> device;
    const hd::ArtMaker maker(
        [&](hd::NetworkUse use, const hd::Raster &rgb) {
            if (!device) device = open_device(command);
            return device->run(use, rgb);
        },
        command.scale);
    for (const auto &sample : samples) {
        const std::string name(sample.name);
        const auto before = folder / (name + ".ppm");
        const auto after = folder / (name + '-' + std::to_string(command.scale) + "x.ppm");
        if (!std::filesystem::exists(before) || !std::filesystem::exists(after)) {
            const auto bytes = read(sample.resource);
            const auto [x, y, width, height] = sample.area;
            const int shown = 768 / width; // sample pixels per game pixel
            hd::Raster small(width, height, 3), big;
            int room = 0; // game pixels around the sample in `big`
            if (hd::art_range(sample.resource)->kind == hd::ArtClass::course) {
                const auto parsed = formats::decode_asphalt_duell_course_payload(bytes);
                hd::CourseArt art(std::get<formats::AsphaltDuellCoursePayloadView>(parsed), bytes);
                const auto original = art.decode(sample.area, hd::CourseColors::game);
                std::ranges::transform(original.rgb, small.data.begin(),
                                       [](auto value) { return static_cast<float>(value) / 255.0F; });
                big = unpacked(maker.page(art, sample.area)());
                room = hd::CourseArt::page_margin;
            } else {
                const auto whole = hd::decode_pictures(sample.resource, bytes).at(sample.frame);
                room = whole.width > width ? 16 : 0;
                auto piece = whole;
                piece.width = width + 2 * room, piece.height = height + 2 * room;
                piece.rgba.clear();
                for (int row = -room; row < height + room; ++row) {
                    const auto from = whole.rgba.begin() + ((y + row) * whole.width + x - room) * 4;
                    piece.rgba.insert(piece.rgba.end(), from, from + piece.width * 4);
                }
                for (std::size_t i = 0; i < small.data.size(); ++i) {
                    const auto pixel = static_cast<int>(i / 3U);
                    small.data[i] = static_cast<float>(whole.rgba[static_cast<std::size_t>(
                                        ((y + pixel / width) * whole.width + x + pixel % width) * 4 +
                                        static_cast<int>(i % 3U))]) / 255.0F;
                }
                big = unpacked(maker.picture(piece)());
            }
            big = cut(big, room * command.scale, room * command.scale, width * command.scale,
                      height * command.scale);
            hd::Raster pixels(width * shown, height * shown, 3);
            for (int row = 0; row < pixels.height; ++row)
                for (int column = 0; column < pixels.width; ++column)
                    std::copy_n(small.at(column / shown, row / shown), 3, pixels.at(column, row));
            write_ppm(before, pixels);
            write_ppm(after, hd::resample(big, pixels.width, pixels.height, hd::Resample::lanczos));
        }
        say({{"event", "sample"}, {"name", sample.name}, {"title", sample.title},
             {"before", platform::utf8(before)}, {"after", platform::utf8(after)}});
    }
    say({{"event", "end"}, {"result", "complete"}});
    return 0;
}

int status(const ArtCommand &command, const hd::ArtLibrary &library) {
    struct Entry {
        std::size_t resource;
        hd::ArtLibrary::State state{};
        hd::ArtLibrary::Work left;
    };
    std::vector<Entry> entries;
    const auto chosen = chosen_groups(command);
    for (const auto &group : chosen)
        for (const auto resource : hd::art_entries(group.group)) entries.push_back({resource, {}, {}});
    // Finished art is checked against the whole original entry, which takes seconds in one thread.
    std::atomic<std::size_t> next{0U};
    std::vector<std::future<void>> threads(std::clamp(std::thread::hardware_concurrency(), 1U, 8U));
    for (auto &thread : threads)
        thread = std::async(std::launch::async, [&] {
            for (std::size_t i = 0; (i = next++) < entries.size();) {
                auto &entry = entries[i];
                entry.state = library.state(entry.resource);
                if (entry.state != hd::ArtLibrary::State::current)
                    entry.left = library.work(entry.resource);
            }
        });
    for (auto &thread : threads) thread.get();

    Json groups = Json::array();
    auto entry = entries.cbegin();
    for (const auto &group : chosen) {
        std::size_t current = 0, outdated = 0;
        std::uint64_t bytes = 0;
        hd::ArtLibrary::Work left;
        const auto all = hd::art_entries(group.group).size();
        for (std::size_t i = 0; i < all; ++i, ++entry) {
            current += entry->state == hd::ArtLibrary::State::current;
            outdated += entry->state == hd::ArtLibrary::State::outdated;
            bytes += library.bytes(entry->resource);
            left.pictures += entry->left.pictures, left.pixels += entry->left.pixels;
            left.bytes += entry->left.bytes;
        }
        groups.push_back({{"key", group.key}, {"title", group.title}, {"entries", all},
                          {"current", current}, {"outdated", outdated}, {"bytes", bytes},
                          {"pixels_left", left.pixels}, {"bytes_left", left.bytes}});
    }
    say({{"event", "status"}, {"recipe", hd::art_recipe}, {"scale", command.scale},
         {"free", platform::free_space(command.cache)},
         {"folder", platform::utf8(command.cache)}, {"groups", std::move(groups)}});
    return 0;
}

} // namespace

std::filesystem::path art_cache(const std::filesystem::path &user_dir) {
    return user_dir.empty() ? user_dir : user_dir / "enhanced-art";
}

int run_art_command(const ArtCommand &command, const GameFiles &files) {
    if (command.cache.empty()) throw std::runtime_error("There is no folder for enhanced art.");
    if (command.task == ArtCommand::Task::device) {
        say(open_device(command).description());
        return 0;
    }
    if (command.task == ArtCommand::Task::remove) {
        std::uint64_t freed = 0;
        for (const auto &group : chosen_groups(command))
            freed += hd::ArtLibrary::remove(command.cache, group.group);
        if (chosen_groups(command).size() == hd::art_groups().size()) {
            std::error_code ignored;
            std::filesystem::remove_all(command.cache / std::string(hd::art_recipe) / "samples",
                                        ignored);
        }
        say({{"event", "removed"}, {"bytes", freed}});
        return 0;
    }
    std::optional<render::PinnedWheelTexture> wheel;
    if (!files.executable.empty()) {
        const auto loaded = render::load_pinned_wheel_texture(files.executable);
        if (const auto *found = std::get_if<render::PinnedWheelTexture>(&loaded)) wheel = *found;
    }
    const auto read = [&](std::size_t resource) {
        if (resource != hd::program_art)
            return frontend::load_dat_resource(files.dat, resource, 64U << 20U);
        auto program = platform::read_file(files.executable, 64U << 20U);
        if (!program) throw std::runtime_error("AsphaltDuell.exe is missing");
        return std::move(*program);
    };
    if (command.task == ArtCommand::Task::samples) return show_samples(command, read);
    const hd::ArtLibrary library(command.cache, static_cast<std::uint32_t>(command.scale), read,
                                 std::move(wheel));
    return command.task == ArtCommand::Task::status ? status(command, library)
                                                    : make(command, library);
}

} // namespace mcr::app
