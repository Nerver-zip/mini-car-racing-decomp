#pragma once

#include "race/assets/destruction.hpp"
#include "race/assets/sprites.hpp"
#include "race/assets/vehicle.hpp"

#include "mcr/hd/art_store.hpp"
#include "mcr/hd/painter.hpp"

#include <array>
#include <functional>
#include <optional>
#include <vector>

namespace mcr::app::race {

// A lit mesh in course pixels with its faces in the original's draw order.
struct Model {
    struct Face {
        double depth{};
        const hd::Image *image{}; // a flat colour without one
        std::uint8_t count{};
        std::array<hd::Vertex, 4> corners{};
    };
    std::vector<Face> faces;
    hd::Box bounds;
    hd::Layer layer{};
};

struct CarPose {
    hd::Point at; // the car's origin on the course
    double heading{}, pitch{}, roll{}, steer{}, spin{};
    hd::Layer layer{};
    std::array<double, 3> world_pos{};
    bool dynamic_lighting{};
};

struct CarModel : Model {
    hd::Point origin; // of the projection, which its shadow shares
};

// Both reuse the original fixed-point projection with finer screen rows, so
// faces, light and draw order stay original at a sixteenth of a pixel.
[[nodiscard]] std::optional<CarModel> car_model(const LoadedVehicle &vehicle, const CarPose &pose,
                                                hd::ArtStore &art);
// Where the picture of `car_model` shows a point of the car, given in world
// units from its body's origin. That projection is flatter than the race
// camera, so `to_map` of the same point is a little higher.
[[nodiscard]] hd::Point car_point(const CarPose &pose, std::array<double, 3> local);
// The car of the vehicle selectors.
[[nodiscard]] std::optional<Model> picker_model(const LoadedVehicle &vehicle, double degrees,
                                                hd::Point at, hd::ArtStore &art);
[[nodiscard]] std::optional<std::array<hd::Point, 4>>
car_shadow(const LoadedVehicle &vehicle, const CarModel &car, const CarPose &pose,
           const render::NativeRaceShadowPose &shadow);

using FaceArt = std::function<const hd::Image *(std::uint8_t selector)>;

// Wreck parts and projectiles.
[[nodiscard]] Model part_model(const DestructionRenderMesh &mesh,
                               const std::array<float, 16> &view_matrix,
                               std::array<std::int16_t, 3> angles, hd::Point at, hd::Layer layer,
                               const FaceArt &art,
                               std::optional<std::array<double, 3>> world_pos = std::nullopt);
[[nodiscard]] DestructionRenderMesh part_mesh(const RaceSprites::ProjectileMesh &mesh);
[[nodiscard]] Model arrow_model(std::span<const float, 16> camera, std::array<float, 3> angles,
                                hd::Point at, std::array<std::uint8_t, 3> rgb);

// Draws a model as one picture, so the course hides it once and its faces
// have smooth edges against each other and against the ground.
class ModelPainter {
  public:
    ModelPainter(hd::Painter &painter, render::SampleGrid samples)
        : painter_(painter), samples_(samples) {}
    ~ModelPainter() { hd::Painter::release(surface_); }
    ModelPainter(const ModelPainter &) = delete;
    ModelPainter &operator=(const ModelPainter &) = delete;
    void draw(const Model &model, float opacity = 1.0F);

  private:
    hd::Painter &painter_;
    render::SampleGrid samples_;
    hd::Painter::Surface surface_;
};

} // namespace mcr::app::race
