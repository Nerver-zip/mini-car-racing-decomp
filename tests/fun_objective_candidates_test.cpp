#include "mcr/simulation/fun_gameplay_rng.hpp"
#include "mcr/simulation/fun_objective_candidates.hpp"
#include "mcr/simulation/fun_refill_placement.hpp"

#include <cassert>
#include <cmath>
#include <utility>
#include <vector>

using namespace mcr::simulation;

int main() {
    CourseTriangleFace f{};
    f.vertices = {0, 1, 2};
    f.neighbors = {-1, -1, -1};
    f.layer = 3;
    // z=x+y. Clockwise winding makes the right-normal edge tests interior.
    const auto world = CourseCollisionWorld::from_triangles(
        {{0, 0, 0}, {0, 2, 2}, {2, 0, 2}}, {f}, 4.0F);
    const auto candidates = build_fun_objective_candidates(world);
    assert(!candidates.empty());
    std::vector<std::uint32_t> cell_references;
    world.collect_face_grid_cell(0.5F, 0.5F, cell_references);
    assert(cell_references.size() == 1U && cell_references.front() == 0U);
    bool found = false;
    for (const auto& c : candidates) {
        assert(c.face_index == 0 && c.layer == 3);
        assert(c.position.x > 0 && c.position.y > 0);
        assert(c.position.x + c.position.y < 2);
        assert(std::abs(c.position.z - c.position.x - c.position.y) < 1e-5F);
        if (c.grid_x == 34 && c.grid_y == 34) found = true;
    }
    assert(found);
    std::vector<CourseTriangleFace> overfull_faces(401U, f);
    const auto overfull = CourseCollisionWorld::from_triangles(
        {{0, 0, 0}, {0, 2, 2}, {2, 0, 2}}, std::move(overfull_faces),
        4.0F, 0U, {}, 0U, 1U);
    overfull.collect_face_grid_cell(0.5F, 0.5F, cell_references);
    assert(cell_references.empty());
    assert(build_fun_objective_candidates(overfull).empty());
    // Every retained grid point is ordered by row, then column.
    for (std::size_t i = 1; i < candidates.size(); ++i)
        assert(candidates[i - 1].grid_y < candidates[i].grid_y ||
               (candidates[i - 1].grid_y == candidates[i].grid_y &&
                candidates[i - 1].grid_x <= candidates[i].grid_x));
    std::uint32_t placement_seed = 1;
    const auto placement = place_fun_refill(world, {}, placement_seed);
    assert(placement && placement->face_index == 0 && placement->layer == 3);
    assert(placement->position.x > 0 && placement->position.y > 0);
    assert(std::abs(placement->position.z - placement->position.x - placement->position.y) < 1e-5F);
    std::uint32_t replay_seed = 1;
    const auto replay = place_fun_refill(world, {}, replay_seed);
    assert(replay && replay->position.x == placement->position.x &&
           replay->position.y == placement->position.y && replay_seed == placement_seed);
    std::uint32_t seed = 1;
    assert(next_fun_objective_random(seed) == 41);
    assert(next_fun_objective_random(seed) == 18467);
    assert(fun_objective_candidate_index(0, 11) == 0);
    assert(fun_objective_candidate_index(32766, 11) == 10);
    assert(!fun_objective_candidate_index(32767, 11));
    assert(!fun_objective_candidate_index(0, 0));
    // Process-level gameplay stream: one seed plus one advance, then continuity.
    // Seed 1 advanced once: the next draw is the second value of the seed-1 sequence.
    std::uint32_t advanced = 1U;
    (void)next_fun_objective_random(advanced);
    FunGameplayRng process_rng;
    assert(!process_rng.seeded());
    process_rng.seed_once(1U);
    assert(process_rng.seeded() && process_rng.state_value() == advanced);
    process_rng.seed_once(12345U); // A later per-race reseed attempt is ignored.
    assert(process_rng.state_value() == advanced);
    assert(next_fun_objective_random(process_rng.state()) == 18467U);
}
