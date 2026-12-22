#include "models.hpp"

#include "mcr/app/car_picture.hpp"
#include "mcr/render/orbit_camera.hpp"

#include <optional>
#include <stdexcept>
#include <utility>

namespace mcr::app {

struct CarPicture::Impl {
    hd::ArtStore &art;
    race::DatFile dat;
    std::optional<render::PinnedWheelTexture> wheel;
    std::optional<race::LoadedVehicle> car;
    race::ModelPainter painter;
    render::OrbitCamera camera;
};

CarPicture::CarPicture(hd::Painter &painter, hd::ArtStore &art, std::filesystem::path dat,
                       std::filesystem::path executable) {
    race::Options options;
    options.executable_path = std::move(executable);
    impl_.reset(new Impl{art, race::DatFile(dat), race::load_wheel_texture(options), std::nullopt,
                         {painter, render::kExcellentSamples}, {}});
    impl_->camera.set_native_picker_view(true);
}

CarPicture::~CarPicture() = default;

void CarPicture::draw(std::size_t model, std::int32_t paint, double degrees, hd::Box control) {
    auto &car = impl_->car;
    if (!car || car->model != model || car->variant != paint)
        car = race::load_vehicle(impl_->dat, model, paint, impl_->wheel);
    impl_->camera.set_native_picker_angle_degrees(degrees);
    // The original passes half the control's size as the model's origin.
    const hd::Point at{control.x + static_cast<int>(control.width) / 2,
                       control.y + static_cast<int>(control.height) / 2};
    if (const auto shown = race::picker_model(
            *car, impl_->camera.native_picker_transform_angle_degrees(), at, impl_->art))
        impl_->painter.draw(*shown);
}

} // namespace mcr::app
