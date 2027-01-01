// MCR-13 layered-terrain regression on the canonical course 10 (0-based DAT
// resource), the multilayer bridge whose layer-1 deck (faces 8/9, Z 0.5) crosses
// the layer-0 road (faces 6/7, Z 0). The prepared Original runs
// mcr13-c10-quantum-deck-a and mcr13-c10-plasma-deckwall-c (QA shim with
// FUN_COURSE_RESOURCE=10) recorded the projectile layer byte (+0x323) per tick;
// the native layer column matches them with zero mismatches. Evidence:
// analysis/evidence/MCR-13-LAYERED-TERRAIN.md.
//
// This test checks, on the real geometry and without the Original:
//   * the layer-1 face census (6 faces: 4, 5, 8, 9, 12, 13);
//   * the ground layer and height of original_projectile_ground at the observed
//     positions, including the layer-1 to layer-0 switch at the deck's west edge
//     (Plasma, tick 605 -> 607), and the order-independent case under the deck
//     (Z 0.2 is below the deck, so the road always wins);
//   * the edge layer gate of find_fun_projectile_edge_contact: the layer-0 road
//     walls at x 1.011 and 2.011 are invisible to a layer-1 shot, and the layer-1
//     deck wall at y 2.2549 is invisible to a layer-0 shot;
//   * every original course keeps the original ground rule, and its file gives the upper
//     of two crossing roads last, which that rule relies on.
// Native-only checks against the static reading and the recorded layer column;
// they do not replace the Original comparison. The canonical DAT (argv[1]) is
// required; the test exits with status 77 when it is absent.
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/fun_projectile.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <variant>
#include <vector>

using namespace mcr::simulation;

namespace {

using Point = mcr::formats::AsphaltDuellCoursePoint;

constexpr std::uint32_t dat_size = 475009693U;
constexpr std::size_t course_resource = 10U;

std::optional<mcr::formats::AsphaltDuellCoursePayloadView> decode_course(
    const std::string& dat_path, std::size_t resource, std::vector<std::byte>& storage) {
    std::ifstream file(dat_path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) return std::nullopt;
    const auto parsed = mcr::formats::parse_datfile_index(raw, dat_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) return std::nullopt;
    const auto extent = index->entry(resource);
    if (!extent || extent->length > mcr::formats::asphalt_duell_course_max_payload_size) return std::nullopt;
    storage.assign(extent->length, std::byte{});
    file.clear();
    file.seekg(extent->offset);
    if (!file.read(reinterpret_cast<char*>(storage.data()), storage.size())) return std::nullopt;
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(storage);
    const auto* course = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (!course || !course->has_face_grid) return std::nullopt;
    return *course;
}

Point at(float x, float y, float z) { return Point{x, y, z}; }

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "FAIL: expected canonical DAT path\n";
        return 1;
    }
    const std::filesystem::path path(argv[1]);
    std::error_code error;
    if (!std::filesystem::exists(path, error) && !error) {
        std::cout << "SKIP: canonical DAT is absent\n";
        return 77;
    }
    if (error || std::filesystem::file_size(path, error) != dat_size || error) {
        std::cerr << "FAIL: incorrect DAT size or unreadable path\n";
        return 1;
    }

    std::vector<std::byte> storage;
    const auto course = decode_course(path.string(), course_resource, storage);
    if (!course) {
        std::cerr << "FAIL: course 10 does not decode\n";
        return 1;
    }
    const auto world = CourseCollisionWorld::from_course_payload(*course);
    const auto& faces = world.faces();

    int failures = 0;
    const auto check = [&](bool ok, const std::string& label) {
        if (!ok) {
            std::cerr << "FAIL: " << label << "\n";
            ++failures;
        }
    };

    std::size_t originals = 0, with_bridge = 0;
    for (std::size_t resource = 0; resource < 52U; ++resource) {
        std::vector<std::byte> bytes;
        const auto original = decode_course(path.string(), resource, bytes);
        if (!original) continue;
        ++originals;
        auto ground = CourseCollisionWorld::from_course_payload(*original);
        const auto name = "course " + std::to_string(resource);
        check(!ground.track_studio_course(), name + " is an original");
        auto by_height = ground;
        by_height.set_track_studio_course(true);
        bool bridge = false, same = true;
        const float half = ground.world_half_extent();
        for (float y = -half; y < half; y += 0.2F)
            for (float x = -half; x < half; x += 0.2F) {
                const auto top = at(x, y, 50.0F);
                const auto listed = original_projectile_ground(ground, top, top);
                const auto highest = original_projectile_ground(by_height, top, top);
                bridge = bridge || listed.layer == 1;
                same = same && listed.height == highest.height;
            }
        with_bridge += bridge ? 1U : 0U;
        check(same, name + " lists the upper road last");
    }
    check(originals >= 35U && with_bridge >= 20U, "the original courses were read");

    // Census (MCR-13-LAYERED-TERRAIN section 1): six layer-1 faces; the deck is
    // faces 8 and 9 at Z 0.5 and the road under it is layer 0 (faces 6 and 7).
    std::size_t layer1 = 0;
    for (const auto& face : faces) layer1 += face.layer == 1 ? 1U : 0U;
    check(layer1 == 6U, "course 10 has six layer-1 faces");
    check(faces.size() > 9U && faces[8].layer == 1 && faces[9].layer == 1,
          "deck faces 8 and 9 are layer 1");
    check(faces.size() > 7U && faces[6].layer == 0 && faces[7].layer == 0,
          "road faces 6 and 7 are layer 0");

    // Ground layer at the positions observed in the Original (layer byte +0x323).
    // Plasma, mcr13-c10-plasma-deckwall-c: tick 605 on the deck, tick 607 off it.
    const auto deck_before = original_projectile_ground(world, at(-0.2652F, 1.3215F, 0.54F),
                                                        at(-0.2652F, 1.3215F, 0.54F));
    check(deck_before.layer && *deck_before.layer == 1 && deck_before.height == 0.5F,
          "tick 605 position is on the layer-1 deck at height 0.5");
    const auto deck_after = original_projectile_ground(world, at(-0.2652F, 1.3215F, 0.54F),
                                                       at(-0.2894F, 1.3925F, 0.54F));
    check(deck_after.layer && *deck_after.layer == 0 && deck_after.height == 0.5F,
          "tick 607 position (west of the deck) selects layer 0 at height 0.5");
    // Quantumtorpedo, mcr13-c10-quantum-deck-a: the deck interior is layer 1.
    const auto deck_interior = original_projectile_ground(world, at(1.0F, 1.75F, 0.53F),
                                                          at(1.0F, 1.75F, 0.53F));
    check(deck_interior.layer && *deck_interior.layer == 1 && deck_interior.height == 0.5F,
          "deck interior selects layer 1 at height 0.5");
    // Under the deck at Z 0.2 the deck (0.5) is above the projectile, so the
    // road (0.0) is the only containing face below it, whatever the list order.
    const auto under_deck = original_projectile_ground(world, at(1.5F, 1.75F, 0.2F),
                                                       at(1.5F, 1.75F, 0.2F));
    check(under_deck.layer && *under_deck.layer == 0 && under_deck.height == 0.0F,
          "under the deck at Z 0.2 selects the layer-0 road at height 0");

    // Edge layer gate (FUN_00412ad0 0x412b51..0x412b60): the candidate face must
    // have the shot's layer. A segment crossing the road wall x = 1.011 at y 1.75
    // is a hit for a layer-0 shot and invisible to a layer-1 shot.
    const auto road_wall_l0 = find_fun_projectile_edge_contact(world, at(0.9F, 1.75F, 0.53F),
                                                               at(1.1F, 1.75F, 0.53F), 0);
    check(road_wall_l0.has_value() && faces[road_wall_l0->face_index].layer == 0,
          "layer-0 shot is stopped by the layer-0 road wall at x 1.011");
    const auto road_wall_l1 = find_fun_projectile_edge_contact(world, at(0.9F, 1.75F, 0.53F),
                                                               at(1.1F, 1.75F, 0.53F), 1);
    check(!road_wall_l1.has_value(), "layer-1 shot ignores the layer-0 road wall");

    // The deck's north wall (layer-1 boundary edge 0 of face 8, y 2.2549) is hit
    // by a layer-1 shot and ignored by a layer-0 shot.
    const auto deck_wall_l1 = find_fun_projectile_edge_contact(world, at(1.0F, 2.20F, 0.54F),
                                                               at(1.0F, 2.30F, 0.54F), 1);
    check(deck_wall_l1.has_value() && deck_wall_l1->face_index == 8U && deck_wall_l1->edge_index == 0U,
          "layer-1 shot is stopped by the deck north wall (face 8, edge 0)");
    const auto deck_wall_l0 = find_fun_projectile_edge_contact(world, at(1.0F, 2.20F, 0.54F),
                                                               at(1.0F, 2.30F, 0.54F), 0);
    check(!deck_wall_l0.has_value(), "layer-0 shot ignores the layer-1 deck wall");

    if (failures == 0) std::cout << "PASS: layered terrain on course 10 (census, ground layer, edge gate)\n";
    return failures == 0 ? 0 : 1;
}
