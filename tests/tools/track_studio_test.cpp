// The Track Studio without any track of the league and without game data: a
// small course with a bridge goes through the writer and the game's decoders,
// and a car stands on both of its roads.
#include "check.hpp"
#include "tracer.hpp"

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <cmath>
#include <iostream>
#include <string>
#include <variant>

using namespace studio;

namespace {

int failures = 0;
void check(bool ok, const std::string &what) {
    if (ok) return;
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
}
bool near(float a, float b, float by = .02F) { return std::abs(a - b) <= by; }

void paths() {
    const auto square =
        Path::corners({{0, 0, 0, 1, 1}, {8, 0, 0, 1, 1}, {8, 8, 1, 1, 1}, {0, 8, 0, 1, 1}}, true);
    // Four sides of 8 lose two radii each and gain a quarter of a circle.
    check(near(square.length(), 32 - 8 + 2 * pi, .1F), "a square with round corners has its length");
    check(near(square.nearest({4, .3F}).side, .3F), "left of the way is positive");
    check(near(square.nearest({4, .3F}).distance, .3F), "the distance to the way");
    Along gap;
    gap.set(30, 34, 1);
    check(gap.at(31, 32) > .5F && gap.at(1, 32) > .5F && gap.at(5, 32) < .5F,
          "a span runs past the end of a closed way");
}

void rays() {
    Mesh mesh;
    mesh.use(0).box(Frame{}, {-1, -1, 0}, {1, 1, 1});
    const Tracer tracer(mesh);
    const auto down = tracer.first({{0, 0, 5}, {0, 0, -1}}, 0, 100);
    check(down.any() && near(down.distance, 4), "a ray meets the top of a box");
    check(!tracer.blocked({{3, 0, 5}, {0, 0, -1}}, 0, 100), "a ray passes beside it");
}

// An eight: one road that crosses itself on a bridge.
void eight() {
    Track track;
    track.extent = 12;
    auto &road = track.road("eight", Path::smooth({{-6, -4, 0, 1.1F, 0},
                                                   {0, 0, 0, 1.1F, 0},
                                                   {6, 4, 0, 1.1F, 0},
                                                   {9, 0, .5F, 1.1F, 0},
                                                   {6, -4, 1, 1.1F, 0},
                                                   {0, 0, 1, 1.1F, 0},
                                                   {-6, 4, 1, 1.1F, 0},
                                                   {-9, 0, .5F, 1.1F, 0}},
                                                  true));
    const float length = road.path.length();
    const float below = road.path.nearest({0, 0}, 3).s, high = 1;
    const float above = road.path.nearest({0, 0}, 3, &high).s;
    road.level.set(above - 2, above + 2, 1);
    track.start = below - 4 + (below < 4 ? length : 0);
    track.checkpoints = {road.path.where({9, 0}), road.path.where({-9, 0})};
    track.fall = [](P2) { return -2.F; };
    track.build();
    check(track.required == 2, "both checkpoints count");
    const auto floors = track.floors({0, 0});
    check(floors.size() == 2, "two roads lie above each other at the crossing");

    // A picture of one colour is enough for the format.
    Camera camera;
    P2 low{1e9F, 1e9F}, far{-1e9F, -1e9F};
    for (const V &v : track.vertices) {
        const P2 p = camera.pixel(v);
        low = {std::min(low.x, p.x), std::min(low.y, p.y)};
        far = {std::max(far.x, p.x), std::max(far.y, p.y)};
    }
    camera.origin = {std::ceil(700 - low.x), std::ceil(400 - low.y)};
    Coverage coverage;
    coverage.width = static_cast<int>((far.x - low.x + 1400) / 16) + 1;
    coverage.height = static_cast<int>((far.y - low.y + 800) / 16) + 1;
    coverage.on.assign(static_cast<std::size_t>(coverage.width * coverage.height), 1);
    const int width = coverage.width * 16, height = coverage.height * 16;
    const auto pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    const Rgb8 picture{width, height, std::vector<std::uint8_t>(pixels * 3, 120)};
    Cover cover;
    cover.width = width, cover.height = height, cover.code.assign(pixels, 0);
    const auto bytes = write_course({track, camera, coverage, picture, cover, {}, 0x404040, 64});
    try {
        check_course(bytes, picture, coverage);
    } catch (const std::exception &error) {
        check(false, std::string("the game reads the course: ") + error.what());
        return;
    }
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(bytes);
    const auto &payload = std::get<mcr::formats::AsphaltDuellCoursePayloadView>(decoded);
    const auto world = mcr::simulation::CourseCollisionWorld::from_course_payload(payload);
    std::vector<std::uint32_t> found;
    world.collect_faces(-.1F, -.1F, .1F, .1F, found);
    check(found.size() >= 2, "the game finds the faces of both roads");
    check(write_course({track, camera, coverage, picture, cover, {}, 0x404040, 64}) == bytes,
          "the same track gives the same bytes");
}

} // namespace

int main() {
    paths();
    rays();
    eight();
    if (!failures) std::cout << "track studio tests passed\n";
    return failures ? 1 : 0;
}
