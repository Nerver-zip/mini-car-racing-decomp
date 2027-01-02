// The Track Studio without any track of the league and without game data: a
// small course with a bridge goes through the writer and the game's decoders,
// and a car stands on both of its roads and is hidden below the bridge.
#include "check.hpp"
#include "large.hpp"
#include "render.hpp"
#include "screen.hpp"
#include "tracer.hpp"

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_minimap.hpp"
#include "mcr/hd/art_catalog.hpp"
#include "mcr/hd/art_file.hpp"
#include "mcr/hd/course_art.hpp"
#include "mcr/hd/jpeg.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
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
    check(near(square.length(), 32 - 8 + 2 * pi, .1F),
          "a square with round corners has its length");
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

// The height map of the headlights looks past a pole, not past a wall.
void thin_things() {
    Scene scene;
    const int ground = scene.add(V{.5F, .5F, .5F}), pole = scene.add(V{.2F, .2F, .2F}),
              wall = scene.add(V{.7F, .7F, .7F});
    scene.material(pole).thin = true;
    scene.mesh.use(ground).box(Frame{}, {-4, -4, -1}, {4, 4, 0});
    scene.mesh.use(pole).box(Frame{}, {-1, -1, 0}, {0, 0, 1});
    scene.mesh.use(wall).box(Frame{}, {1, 1, 0}, {2, 2, 1});
    Tracer tracer(scene.mesh);
    tracer.set_special(std::vector<std::uint8_t>(scene.mesh.triangles.size(), 1));
    const auto down = [&](float x, float y) {
        return behind_thin(scene, tracer, {{x, y, 5}, {0, 0, -1}});
    };
    check(near(tracer.first({{-.5F, -.5F, 5}, {0, 0, -1}}, 0, 100).distance, 4),
          "the picture shows the pole");
    check(near(down(-.5F, -.5F).place.z, 0) && near(down(-.5F, -.5F).depth, 5) &&
              down(-.5F, -.5F).normal.z > .9F,
          "the ground counts behind a pole");
    check(near(down(1.5F, 1.5F).place.z, 1), "a wall still counts");
    check(down(9, 9).depth > 1e8F, "nothing counts beside the scene");
}

// Scenery on a road is found; paint, a low kerb and what stands beside are not.
void clear_roads() {
    Track track;
    track.road("way", Path::corners({{0, 0, 0, 1, 1}, {8, 0, 0, 1, 1}}, false));
    const auto found = [&](V from, V to, bool paint = false) {
        Scene scene;
        const int material = scene.add(V{1, 1, 1});
        scene.material(material).ghost = paint;
        scene.mesh.use(material).box(Frame{}, from, to);
        Tracer tracer(scene.mesh);
        tracer.set_special(std::vector<std::uint8_t>(scene.mesh.triangles.size(), paint));
        return obstacles(track, scene, tracer).size();
    };
    check(found({3, -.2F, 0}, {4, .2F, .3F}) == 1, "a box on the road is found");
    check(found({-1, -2, .02F}, {5, 2, .1F}) == 1, "a deck that covers the road is found");
    check(found({3, .6F, 0}, {4, 1, .3F}) == 0, "a box beside the road is fine");
    check(found({3, -.2F, 0}, {4, .2F, .03F}) == 0, "a thin plate on the road is fine");
    check(found({3, -.2F, 0}, {4, .2F, .3F}, true) == 0, "paint is no obstacle");
    check(found({3, -.2F, .5F}, {4, .2F, .8F}) == 0, "a bridge above the road is fine");
}

void hidden_roads() {
    Track track;
    track.road("way", Path::corners({{0, 0, 0, 1, 1}, {8, 0, 0, 1, 1}}, false));
    // A wall between the road and the viewer, who looks from the lower side of the picture.
    const auto found = [&](float from, float to) {
        Scene scene;
        const int material = scene.add(V{1, 1, 1});
        scene.mesh.use(material).box(Frame{}, {from, -1.2F, 0}, {to, -1.F, 3});
        const Tracer tracer(scene.mesh);
        return hidden_stretches(track, scene, tracer).size();
    };
    check(found(1, 6) == 1, "a long wall that hides the road is found");
    check(found(3, 3.8F) == 0, "a short one may hide it");
}

// How much sharper than a plane a road falls away anywhere: what lifts a car.
float sharpest_crest(const Path &path) {
    float crest = 0;
    for (float s = .2F; s < path.length() - .2F; s += .05F) {
        const auto p = path.at(s);
        crest = std::max(crest,
                         (path.at(s - .1F).climb - path.at(s + .1F).climb) / .2F + p.bend * p.bank);
    }
    return crest;
}

void grades() {
    // A hill road with steps in its heights and a bend at the top.
    const std::vector<Knot> hill{{0, 0, 0, 1, 0},   {4, 0, .1F, 1, 0}, {5, 0, .7F, 1, 0},
                                 {8, 1, .8F, 1, 0}, {9, 4, .3F, 1, 0}, {8, 7, .2F, 1, 0},
                                 {4, 8, 0, 1, 0},   {0, 8, 0, 1, 0}};
    const Path drawn = Path::smooth(hill, false), even = drawn.graded();
    check(sharpest_crest(even) < .5F * sharpest_crest(drawn) && sharpest_crest(even) < .1F,
          "a graded road has no crest that lifts a car");
    check(near(drawn.at(9).p.x, even.at(9).p.x, .05F), "its course over the land stays");
    const Path held = drawn.graded({.keep = {{{5, 0}, .6F}}});
    const float jump = drawn.where({5, 0});
    check(near(held.at(jump).p.z, drawn.at(jump).p.z, .01F), "a place to keep keeps its height");
    const Path floored = drawn.graded({.floor = 0});
    bool above = true;
    for (float s = 0; s < floored.length(); s += .1F) above &= floored.at(s).p.z > -.002F;
    check(above, "a road never sinks below its floor");
}

// A yard with four blocks in it, as one surface.
void yard() {
    const auto box = [](float x, float y, float half) {
        return std::vector<P2>{
            {x - half, y - half}, {x + half, y - half}, {x + half, y + half}, {x - half, y + half}};
    };
    Track track;
    track.extent = 8;
    auto &road = track.road("round", Path::corners({{-3.2F, -3.2F, 0, 1, 1},
                                                    {3.2F, -3.2F, 0, 1, 1},
                                                    {3.2F, 3.2F, 0, 1, 1},
                                                    {-3.2F, 3.2F, 0, 1, 1}},
                                                   true));
    road.no_deck = true;
    Area ground;
    ground.name = "yard", ground.outline = box(0, 0, 4), ground.z = [](P2) { return 0.F; };
    for (const float x : {-1.3F, 1.3F})
        for (const float y : {-1.3F, 1.3F}) ground.holes.push_back(box(x, y, .8F));
    track.areas.push_back(ground);
    track.start = road.path.where({0, -3.2F});
    track.checkpoints = {road.path.where({3.2F, 0}), road.path.where({-3.2F, 0})};
    track.fall = [](P2) { return -2.F; };
    track.build();
    float whole = 0;
    for (const auto &f : track.faces) {
        const auto at = [&](std::size_t i) {
            return flat(track.vertices[static_cast<std::size_t>(f.v[i])]);
        };
        whole += cross(at(1) - at(0), at(2) - at(0)) / 2;
    }
    check(near(std::abs(whole), 64 - 4 * 1.6F * 1.6F, .05F),
          "faces cover the yard and nothing else");
    check(track.floors({-1.3F, 1.3F}).empty() && !track.floors({.03F, .07F}).empty() &&
              !track.floors({.03F, 1.3F}).empty(),
          "blocks are holes, the lanes between them are ground");
    check(track.walls.size() == 5, "a wall around the yard and one around every block");
}

// A loop with a jump. The game puts a lost car on the last line that it passed.
void lines() {
    Track track;
    track.extent = 10;
    auto &road = track.road(
        "loop",
        Path::corners(
            {{-6, -4, 0, 1, 1.5F}, {6, -4, 0, 1, 1.5F}, {6, 4, 0, 1, 1.5F}, {-6, 4, 0, 1, 1.5F}},
            true));
    const float leap = road.path.where({0, 4});
    road.gap.set(leap - .4F, leap + .4F, 1);
    track.start = road.path.where({0, -4});
    track.checkpoints = {road.path.where({6, 0}), road.path.where({-6, 0})};
    track.fall = [](P2) { return -2.F; };
    track.build();
    check(track.floors({0, 4}).empty(), "a gap has no floor");
    bool firm = true;
    for (const auto &line : track.lines)
        for (const float t : {.1F, .5F, .9F})
            firm &= !track.floors(flat(mix(line.a, line.b, t))).empty();
    check(firm && track.lines.size() > 20, "every line lies on road that a car can go on from");
    check(track.flight(road, leap) && !track.flight(road, track.start), "a jump is no fault");
}

// Opponents drive to the next line only if it is no farther away than the distance left tells.
// Beside a shorter main road that distance shrinks, so the lines of a long way stand closer.
void lines_on_a_long_branch() {
    Track track;
    track.extent = 10;
    const auto path = Path::corners(
        {{-6, -4, 0, 1, 1.5F}, {6, -4, 0, 1, 1.5F}, {6, 4, 0, 1, 1.5F}, {-6, 4, 0, 1, 1.5F}}, true);
    track.road("loop", path);
    track.road("way round", Path::corners({{4, 4, 0, 1, 1},
                                           {2.8F, 6.5F, 0, 1, 1},
                                           {-2.8F, 6.5F, 0, 1, 1},
                                           {-4, 4, 0, 1, 1}},
                                          false));
    track.branches.push_back({1, path.where({4, 4}), path.where({-4, 4})});
    track.start = path.where({0, -4});
    track.checkpoints = {path.where({6, 0}), path.where({-6, 0})};
    track.fall = [](P2) { return -2.F; };
    track.build();
    std::vector<std::pair<float, V>> way;
    for (const auto &line : track.lines)
        if (const V middle = (line.a + line.b) * .5F; middle.y > 5) way.push_back({line.left, middle});
    std::sort(way.begin(), way.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    bool reached = way.size() > 8;
    for (std::size_t i = 1; i < way.size(); ++i)
        reached &= length(way[i].second - way[i - 1].second) <=
                   (way[i - 1].first - way[i].first) * 1.05F + .1F;
    check(reached, "opponents find the next line of a long way round");
}

// A car that jumps just before a bridge flies into it. One that jumps early passes below.
void flybys() {
    const auto gap = [](float bridge) {
        Track track;
        track.extent = 20;
        track.road("loop", Path::corners({{-16, -4, 2, 1, 1.5F},
                                          {-6, -4, 2, 1, 2},
                                          {0, -4, 0, 1, 1},
                                          {16, -4, 0, 1, 1.5F},
                                          {16, 8, 0, 1, 1.5F},
                                          {-16, 8, 2, 1, 1.5F}},
                                         true));
        auto &over = track.road("bridge", Path::corners({{bridge, -8, 2, 1, 0}, {bridge, 0, 2, 1, 0}},
                                                        false));
        over.level.set(0, over.path.length(), 1);
        track.start = track.route().path.where({8, -4});
        track.fall = [](P2) { return -2.F; };
        track.build();
        return closest_flyby(track, track.route()).gap;
    };
    check(gap(-4) < .2F, "a jump close to a bridge ends on top of it");
    check(gap(3) > .5F, "a jump far from a bridge passes below it");
}

// The small map as the game blends it: how much of each pixel is white.
void small_map(const Track &track, const mcr::formats::AsphaltDuellCoursePayloadView &payload) {
    const auto mask = mcr::formats::decode_course_minimap_mask(payload.minimap_rle_bytes());
    check(mask && mask->width == 155 && mask->height == 155, "a small map");
    if (!mask) return;
    int edges = 0, wrong = 0;
    for (std::uint32_t y = 0; y < 155; ++y)
        for (std::uint32_t x = 0; x < 155; ++x) {
            const int stored = mask->pixels[std::size_t{y} * 155 + x];
            const int white = stored == 0 || stored == 8 ? stored : 8 - stored;
            if (white == 0 || white == 8) continue;
            const double scale = payload.minimap_world_scale();
            int road = 0;
            for (int s = 0; s < 64; ++s) {
                const double a = (x + (s % 8 + .5) / 8 - 75.5) / scale,
                             b = (y + (s / 8 + .5) / 8 - 75.5) / scale, c = std::sqrt(.5);
                road +=
                    !track
                         .floors({static_cast<float>((a + b) * c), static_cast<float>((a - b) * c)})
                         .empty();
            }
            ++edges, wrong += std::abs(road / 8.0 - white) > 1.6;
        }
    check(edges > 200 && wrong * 20 < edges,
          "the edges of the small map fade out: " + std::to_string(wrong) + " of " +
              std::to_string(edges) + " are wrong");
}

// An eight: one road that crosses itself on a bridge.
// A large picture is drawn in strips. Nobody may see where they meet.
void strips() {
    Scene scene;
    scene.sky.sun = unit({.3F, -.5F, .8F});
    scene.mesh.use(scene.add(V{.7F, .4F, .2F})).box(Frame{}, {-3, -3, -.2F}, {3, 3, 0});
    scene.mesh.use(scene.add(V{.2F, .5F, .8F})).box(Frame{}, {-1, -1, 0}, {1, 1, 1.5F});
    const Tracer tracer(scene.mesh);
    Camera camera;
    camera.origin = {200, 320};
    RenderSettings settings;
    settings.samples = 4, settings.scale = 2;
    settings.wanted = [](int x, int) { return x > 1; };
    const int width = 800, height = 1100;
    const auto whole = render(scene, tracer, camera, width, height, settings);
    const auto parts = render_strips(scene, tracer, camera, width, height, settings);
    std::size_t differ = 0, lit = 0;
    for (std::size_t i = 0; i < whole.color.size(); ++i) {
        const V a = whole.color[i], b = parts.color[i];
        differ += a.x != b.x || a.y != b.y || a.z != b.z;
        lit += a.x > 0;
    }
    check(lit > 100000 && differ == 0,
          "strips differ from the whole picture in " + std::to_string(differ) + " pixels");
}

// The pages at twice the size show the large picture where the course has one,
// and go on with the small one's colours elsewhere.
void large_pages(std::span<const std::byte> course, const Coverage &coverage) {
    Rgb8 picture{coverage.width * 32, coverage.height * 32, {}};
    const auto colour = [](int x, int y, int c) { // of this place in the large picture
        return (c == 0 ? x / 64 * 37 : c == 1 ? y / 64 * 53 : (x + y) / 256 * 29) % 200 + 28;
    };
    for (int y = 0; y < picture.height; ++y)
        for (int x = 0; x < picture.width; ++x)
            for (int c = 0; c < 3; ++c)
                picture.rgb.push_back(static_cast<std::uint8_t>(colour(x, y, c)));
    const auto file = std::filesystem::temp_directory_path() / "mcr-track-studio-large.art";
    write_large(file, course, picture);
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(course);
    const mcr::hd::CourseArt art(std::get<mcr::formats::AsphaltDuellCoursePayloadView>(decoded),
                                 course);
    std::optional<mcr::hd::ArtFile> large(std::in_place, file);
    check(large->stamp() == mcr::hd::ArtStamp{mcr::hd::own_course_art, 2, mcr::sha256(course),
                                             std::string(mcr::hd::own_course_recipe)},
          "the file names the course it was made for");
    check(large->entries().size() == art.pages().size(), "one picture for each page");
    int wrong = 0, outside = 0, seen = 0;
    for (std::size_t i = 0; i < art.pages().size(); ++i) {
        const auto page = large->read(i);
        const auto image = mcr::hd::read_jpeg(page.bytes, 1056, 1056);
        const auto area = art.pages()[i];
        for (int y = 56; y < 1056; y += 64) // inside a tile, whose edges JPEG blurs
            for (int x = 56; x < 1056; x += 64) {
                const int u = (area.x - 8) * 2 + x, v = (area.y - 8) * 2 + y;
                const auto *found = &image.rgb[static_cast<std::size_t>((y * 1056 + x) * 3)];
                const bool drawn = art.covers(static_cast<int>(std::floor(u / 2.0)),
                                              static_cast<int>(std::floor(v / 2.0)));
                // Not beside an edge of the pattern, where JPEG rings.
                const auto calm = [](int at) { return at % 64 > 16 && at % 64 < 48; };
                if (drawn && calm(u) && calm(v) && (u + v) % 256 > 48 && (u + v) % 256 < 208) {
                    ++seen;
                    for (int c = 0; c < 3; ++c) wrong += std::abs(found[c] - colour(u, v, c)) > 12;
                } else if (!drawn) {
                    ++outside;
                    for (int c = 0; c < 3; ++c) wrong += std::abs(found[c] - 120) > 12;
                }
            }
    }
    check(seen > 100 && outside > 100 && wrong == 0,
          "the pages show another place: " + std::to_string(wrong) + " colours of " +
              std::to_string(seen) + " places inside and " + std::to_string(outside) + " outside");
    large.reset(); // Windows does not remove an open file
    std::filesystem::remove(file);
}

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
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(bytes);
    const auto &payload = std::get<mcr::formats::AsphaltDuellCoursePayloadView>(decoded);
    const auto world = mcr::simulation::CourseCollisionWorld::from_course_payload(payload);
    std::vector<std::uint32_t> found;
    world.collect_faces(-.1F, -.1F, .1F, .1F, found);
    check(found.size() >= 2, "the game finds the faces of both roads");
    check(write_course({track, camera, coverage, picture, cover, {}, 0x404040, 64}) == bytes,
          "the same track gives the same bytes");
    small_map(track, payload);

    // A route map follows the driven line through the crossing and leaves
    // clear space at the asset boundary, even for an elongated circuit.
    track.route_minimap = true;
    const auto route_bytes = write_course({track, camera, coverage, picture, cover, {}, 0x404040, 64});
    const auto route_payload = mcr::formats::decode_asphalt_duell_course_payload(route_bytes);
    const auto &route_view = std::get<mcr::formats::AsphaltDuellCoursePayloadView>(route_payload);
    const auto route_mask = mcr::formats::decode_course_minimap_mask(route_view.minimap_rle_bytes());
    check(route_mask.has_value(), "the route minimap decodes");
    if (route_mask) {
        bool on_line = true;
        long nearest = 155;
        const auto at = [&](long x, long y) {
            return route_mask->pixels[static_cast<std::size_t>(y * 155 + x)];
        };
        for (float s = 0; s < length; s += .10F) {
            const auto p = road.path.at(s).p;
            const auto dot = mcr::formats::authored_course_minimap_marker(
                p.x, p.y, route_view.minimap_world_scale());
            const long x = dot.x + 2, y = dot.y + 2;
            on_line &= x >= 0 && x < 155 && y >= 0 && y < 155 && at(x, y) == 8;
        }
        for (long y = 0; y < 155; ++y)
            for (long x = 0; x < 155; ++x)
                if (at(x, y) != 0) nearest = std::min({nearest, x, y, 154 - x, 154 - y});
        check(on_line, "the car dot tracks the drawn route through the full lap");
        check(nearest >= 22 && nearest <= 34,
              "the route is as large as an original map, with no padding specks");
    }
    track.route_minimap = false;
    large_pages(bytes, coverage);

    // The game hides what the studio wants, to the pixel: also at the last pixel
    // of a square of 32 and where one code follows another without a gap.
    Cover pattern = cover;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            pattern.code[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                         static_cast<std::size_t>(x)] = static_cast<std::uint8_t>(std::array{
                0, 4, 4, 2, 6,
                1}[static_cast<std::size_t>((x / 37 + y / 41 + (x % 64 == 9 ? 1 : 0)) % 6)]);
    const auto masked = write_course({track, camera, coverage, picture, pattern, {}, 0x404040, 64});
    const auto again = mcr::formats::decode_asphalt_duell_course_payload(masked);
    const auto mask =
        mcr::hd::CourseArt(std::get<mcr::formats::AsphaltDuellCoursePayloadView>(again), masked)
            .mask();
    const Screen screen(masked);
    int differ = 0;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const int code =
                pattern.code[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                             static_cast<std::size_t>(x)];
            const auto bits = mask.at(x, y);
            differ += ((code & 6) != 0) != ((bits & mcr::hd::CourseMask::hides_ground) != 0) ||
                      ((code & 4) != 0) != ((bits & mcr::hd::CourseMask::hides_bridge) != 0) ||
                      ((code & 1) != 0) != ((bits & mcr::hd::CourseMask::shaded) != 0) ||
                      screen.code({static_cast<float>(x), static_cast<float>(y)}) != code;
        }
    check(differ == 0, "the game hides other places: " + std::to_string(differ) + " pixels");

    // Nothing hides a car in that course. With the hidden places it is right.
    const auto open = overpasses(world, bytes);
    check(open.under > 5 && open.shown == open.under && !open.good(),
          "a car that shows through a bridge is found");
    const auto problem = [&](const std::vector<std::byte> &course) -> std::string {
        try {
            check_course(course, picture, coverage);
            return {};
        } catch (const std::exception &error) {
            return error.what();
        }
    };
    check(!problem(bytes).empty(), "and such a course is refused");
    Scene scene;
    scene.mesh.use(scene.add(V{.5F, .5F, .5F}));
    for (const auto &f : track.faces) {
        const auto at = [&](std::size_t i) {
            return track.vertices[static_cast<std::size_t>(f.v[i])];
        };
        scene.mesh.flat({at(0), at(1), at(2)});
    }
    const Tracer tracer(scene.mesh);
    const auto real = find_cover(scene, tracer, track, camera, coverage);
    const auto hidden = write_course({track, camera, coverage, picture, real, {}, 0x404040, 64});
    const auto roads = overpasses(world, hidden);
    check(roads.under == open.under && roads.shown == 0 && roads.over > 5 && roads.lost == 0,
          "the bridge hides cars below it and none on it: " + std::to_string(roads.shown) + " of " +
              std::to_string(roads.under) + ", " + std::to_string(roads.lost) + " of " +
              std::to_string(roads.over));
    check(problem(hidden).empty(), "the game reads the course: " + problem(hidden));
    // A car at the very edge of the lower road reaches over it, wheels and roof too.
    const Screen seen(hidden);
    const float low_road = 0, under = road.path.nearest({0, 0}, 3, &low_road).s;
    int parts = 0, shown = 0;
    for (float along = -3; along < 3; along += .05F)
        for (const float side : {-.5F, .5F}) {
            const auto stand = road.path.at(under + along);
            const Frame car = place(road.on(under + along, side), stand.yaw());
            for (const float x : {-.18F, 0.F, .18F})
                for (const float y : {-.08F, .08F})
                    for (const float z : {.01F, .06F, .12F}) {
                        const V at = car.at({x, y, z}), up{0, 0, .04F};
                        const auto covered = [&](V from) {
                            return tracer.first({from, Camera::direction() * -1.F}, .4F, 1e9F)
                                .any();
                        };
                        if (!covered(at) || !covered(at + up) || !covered(at - up)) continue;
                        ++parts, shown += !seen.hides(at, 0);
                    }
        }
    check(parts > 200 && shown == 0, "a car at the edge shows below the bridge: " +
                                         std::to_string(shown) + " of " + std::to_string(parts));

    // A low barrier on both sides: it hides the wheels beside the edge nearer to the
    // viewer, and nothing of a car in front of the one behind the road.
    for (float along = 2.6F; along < 4.4F; along += .05F)
        for (const float side : {-1.F, 1.F}) {
            const auto stand = road.path.at(under + along);
            scene.mesh.box(place(road.on(under + along, side * .71F), stand.yaw()),
                           {.06F, .2F, .1F});
        }
    const Tracer walled(scene.mesh);
    const auto fenced = find_cover(scene, walled, track, camera, coverage);
    const Screen between(
        write_course({track, camera, coverage, picture, fenced, {}, 0x404040, 64}));
    int behind = 0, poking = 0, before = 0, cut = 0;
    for (float along = 2.9F; along < 4.1F; along += .05F)
        for (const float side : {-.5F, .5F}) {
            const auto stand = road.path.at(under + along);
            const Frame car = place(road.on(under + along, side), stand.yaw());
            for (const float x : {-.18F, 0.F, .18F})
                for (const float y : {-.09F, 0.F, .09F})
                    for (const float z : {.01F, .05F, .12F}) {
                        const V at = car.at({x, y, z}), up{0, 0, .012F};
                        const auto covered = [&](V from) {
                            return walled.first({from, Camera::direction() * -1.F}, .02F, 1e9F)
                                .any();
                        };
                        const int many = covered(at) + covered(at + up) + covered(at - up);
                        if (many == 3) ++behind, poking += !between.hides(at, 0);
                        if (many == 0) ++before, cut += between.hides(at, 0);
                    }
        }
    check(behind > 50 && poking == 0, "a car shows through a barrier: " + std::to_string(poking) +
                                          " of " + std::to_string(behind));
    check(before > 300 && cut == 0, "a barrier hides a car in front of it: " + std::to_string(cut) +
                                        " of " + std::to_string(before));
}

} // namespace

int main() {
    paths();
    rays();
    thin_things();
    clear_roads();
    hidden_roads();
    lines_on_a_long_branch();
    grades();
    yard();
    lines();
    flybys();
    strips();
    eight();
    if (!failures) std::cout << "track studio tests passed\n";
    return failures ? 1 : 0;
}
