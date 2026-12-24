#include "mcr/app/shortcut_warning.hpp"

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

// Every cut from one line to another on all 40 race courses, against what the
// race's own line rules make of it.
namespace {
using namespace mcr;
using app::ShortcutRoute;
using app::ShortcutWatch;

struct Course {
    std::size_t id{};
    ShortcutRoute route;
    std::vector<int> kind, index;            // of each line
    std::vector<std::vector<std::size_t>> next; // both ways at a fork
    std::size_t finish{};
    int required{};
};

void check(bool ok, const Course &course, const char *what, std::size_t a = 0, std::size_t b = 0) {
    if (!ok)
        throw std::runtime_error("course " + std::to_string(course.id) + ": " + what + " (" +
                                 std::to_string(a) + ", " + std::to_string(b) + ")");
}

// Counts laps and checkpoints as the original does (0x40cbd7..0x40cde3).
struct Driver {
    const Course &course;
    ShortcutWatch::Frame now;
    ShortcutWatch watch;
    explicit Driver(const Course &on) : course(on) {
        now.checkpoints = on.required;
        watch.step(course.route, now); // on the grid
    }
    void count(std::size_t line) {
        now.line = static_cast<int>(line);
        if (course.kind[line] == 2) {
            if (now.checkpoints == course.required) ++now.laps, now.checkpoints = 0;
        } else if (course.kind[line] == 1 && course.index[line] == now.checkpoints + 1) {
            ++now.checkpoints;
        }
    }
    bool cross(std::size_t line) {
        count(line);
        watch.step(course.route, now);
        return watch.visible();
    }
};

Course load(std::span<const std::byte> bytes, std::size_t id) {
    const auto parsed = formats::decode_asphalt_duell_course_payload(bytes);
    const auto *payload = std::get_if<formats::AsphaltDuellCoursePayloadView>(&parsed);
    if (!payload) throw std::runtime_error("damaged course " + std::to_string(id));
    Course course;
    course.id = id;
    const auto config = simulation::make_time_trial_config(*payload, 0.15F, 3, 80);
    course.route = ShortcutRoute(config);
    course.required = config.required_checkpoints;
    for (std::size_t i = 0; i < config.segments.size(); ++i) {
        const auto &line = config.segments[i];
        course.kind.push_back(line.kind), course.index.push_back(line.checkpoint_index);
        if (line.kind == 2) course.finish = i;
        const auto *raw = payload->encoded.data() + payload->checkpoint_segments_offset + 60 * i;
        const auto link = [&](std::size_t at) {
            return std::to_integer<std::size_t>(raw[at]) | std::to_integer<std::size_t>(raw[at + 1]) << 8U;
        };
        course.next.push_back({link(0x2c)});
        if (std::to_integer<int>(raw[0x29]) > 1) course.next.back().push_back(link(0x2e));
    }
    check(course.route.lap > 0 && course.route.gates.size() == std::size_t(course.required) + 1U, course,
          "no route");
    return course;
}

// The way of a lap from the finish, always by the first or the second branch.
std::vector<std::size_t> lap_of(const Course &course, bool second) {
    std::vector<std::size_t> way{course.finish};
    for (auto line = course.finish;;) {
        const auto &next = course.next[line];
        line = second ? next.back() : next.front();
        if (line == course.finish) return way;
        way.push_back(line);
        check(way.size() <= course.kind.size(), course, "the way never returns to the finish");
    }
}

struct Counts {
    std::size_t allowed{}, back{}, told{}, far{};
};

// One way round a course, with what a driver should be told on it.
class Lap {
  public:
    Lap(const Course &course, bool second)
        : course_(course), way_(lap_of(course, second)), count_(way_.size()), lap_(course.route.lap) {}

    void good() const {
        Driver driver(course_);
        for (std::size_t i = 0; i < 3 * count_; ++i) check(!driver.cross(line(i)), course_, "shown on a good lap");
        check(driver.now.laps == 2, course_, "a good lap did not count");
        // The same with every gate and the line after it in one tick.
        Driver fast(course_);
        for (std::size_t i = 0; i < 3 * count_; ++i) {
            if (course_.kind[line(i)]) fast.count(line(i));
            else check(!fast.cross(line(i)), course_, "shown after two lines in one tick");
        }
    }

    // Backwards over the start for any distance and forwards again, but not
    // round to the first gate from behind.
    void reversing() const {
        const auto first = course_.route.gates.front();
        for (std::size_t far = 1; far < count_; ++far) {
            if (ahead(place(count_ + 3 - far), place(2)) >= ahead(first, place(2))) break;
            Driver driver(course_);
            bool shown = false;
            for (std::size_t i = 0; i < 3; ++i) shown |= driver.cross(line(i));
            for (std::size_t i = 0; i < far; ++i) shown |= driver.cross(line(count_ + 2 - i));
            for (std::size_t i = 0; i < far; ++i) shown |= driver.cross(line(count_ + 3 - far + i));
            check(!shown, course_, "shown to a driver who reversed", far);
        }
    }

    // On the verge, with a line of any other part of the course after every own
    // one, in both directions.
    void verge() const {
        for (std::size_t other = 1; other < count_; ++other)
            for (const bool same : {true, false}) {
                Driver driver(course_);
                bool shown = false;
                for (std::size_t i = 0; i < count_; ++i) {
                    shown |= driver.cross(line(i));
                    const auto stray = line(same ? i + other : count_ + other - i);
                    // A gate would count.
                    if (course_.kind[stray] == 0) shown |= driver.cross(stray);
                }
                check(!shown, course_, "shown by a neighbouring road", other, same);
                check(driver.now.laps == 0 && driver.now.checkpoints == course_.required, course_,
                      "the lap on the verge did not count", other, same);
            }
    }

    // Leave the lap at any line and join it again at any other.
    void cuts(Counts &counts) const {
        Driver driver(course_);
        for (std::size_t from = 0; from < count_; ++from) {
            driver.cross(line(from));
            for (std::size_t to = 0; to < count_; ++to)
                if (to != from) cut(driver, from, to, counts);
        }
    }

  private:
    [[nodiscard]] std::size_t line(std::size_t i) const { return way_[i % count_]; }
    [[nodiscard]] int place(std::size_t i) const { return course_.route.lines[line(i)].place; }
    [[nodiscard]] int ahead(int a, int b) const { return ((b - a) % lap_ + lap_) % lap_; }

    void cut(Driver driver, std::size_t from, std::size_t to, Counts &counts) const {
        const auto before = driver.now;
        const auto counted = [&] {
            return driver.now.checkpoints != before.checkpoints || driver.now.laps != before.laps;
        };
        const auto fine = [&](bool ok, const char *what) { check(ok, course_, what, line(from), line(to)); };
        const auto gate = course_.route.gates[static_cast<std::size_t>(before.checkpoints)];
        const auto on = ahead(place(from), place(to)), left = ahead(place(from), gate);
        const bool between = course_.index[line(to)] == before.checkpoints;
        // The car took the shorter way round the lap. But the lines beyond the
        // gate are not behind it, except just before the start.
        const int back = lap_ - on;
        const bool cut = on >= lap_ / 10 && back >= lap_ / 10;
        const bool beyond_gate = course_.index[line(to)] > before.checkpoints && back >= lap_ / 10;
        const bool past = left > 0 && on > left && (on <= back || beyond_gate);
        auto at = to;
        fine(!driver.cross(line(at)), "shown after one line");
        // Back behind the last gate, for example by falling from a bridge.
        if (!past && !between) {
            bool shown = false;
            for (std::size_t i = 0; i < count_ && course_.index[line(at)] != before.checkpoints; ++i)
                shown |= driver.cross(line(++at));
            fine(!shown, "shown to a driver who fell back");
            ++counts.back;
            return;
        }
        if (!past) {
            // The game accepts it, up to the gate and over it.
            bool shown = false;
            for (std::size_t i = 0; i < count_ && !counted(); ++i) shown |= driver.cross(line(++at));
            fine(!shown, "shown on an allowed cut");
            fine(counted(), "the gate did not count after an allowed cut");
            ++counts.allowed;
            return;
        }
        // Shown from the third line in a row until the way on is shorter than
        // the ways back, along the road and through the cut. Behind a fork the distance may jump back once: then three lines
        // more are needed, or on allowed ground none is enough.
        bool ever = false, unsure = false;
        for (int row = 1; at <= to + count_;) {
            const auto last = place(at);
            const bool shown = driver.cross(line(++at));
            if (counted()) {
                fine(!shown, "shown after the gate");
                break;
            }
            if (row < 3) {
                const bool follows = ahead(last, place(at)) < lap_ / 10;
                row = follows ? row + 1 : 1;
                unsure |= between && !follows;
            }
            const int beyond = ahead(gate, place(at));
            const int through = left + std::abs(beyond - ahead(gate, place(to)));
            const bool advice = std::min(beyond, cut ? through : beyond) <= lap_ - beyond;
            fine(shown == (row >= 3 && !unsure && advice),
                 shown ? "shown too early or too long" : "not shown");
            ever |= shown;
        }
        fine(counted(), "the gate did not count after a cut");
        ++(ever ? counts.told : counts.far);
    }

    const Course &course_;
    std::vector<std::size_t> way_;
    std::size_t count_;
    int lap_;
};

void test(const Course &course, Counts &counts) {
    const bool forks = std::ranges::any_of(course.next, [](const auto &next) { return next.size() > 1U; });
    for (const bool second : {false, true}) {
        if (second && !forks) break;
        const Lap lap(course, second);
        lap.good();
        lap.reversing();
        lap.verge();
        lap.cuts(counts);
    }
}

} // namespace

int main(int argc, char **argv) try {
    if (argc != 2) return 2;
    std::ifstream file(argv[1], std::ios::binary | std::ios::ate);
    if (!file) return 77;
    std::vector<std::byte> dat(static_cast<std::size_t>(file.tellg()));
    file.seekg(0);
    file.read(reinterpret_cast<char *>(dat.data()), static_cast<std::streamsize>(dat.size()));
    const auto index = std::get<formats::DatfileIndex>(formats::parse_datfile_index(
        std::span<const std::byte>(dat).first(formats::datfile_index_size), dat.size()));
    Counts counts;
    for (std::size_t id = 0; id < 40; ++id) {
        const auto entry = index.entry(id).value();
        test(load(std::span<const std::byte>(dat).subspan(entry.offset, entry.length), id), counts);
    }
    std::cout << "40 courses: " << counts.allowed << " allowed cuts and " << counts.back
              << " ways back without a message, " << counts.told
              << " told to go back, " << counts.far << " with the shorter way ahead\n";
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}
