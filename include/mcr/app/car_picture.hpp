#pragma once

#include "mcr/hd/art_store.hpp"
#include "mcr/hd/painter.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>

namespace mcr::app {

// The turning car of the vehicle selectors at any size, from the same picker
// projection as NativeVehiclePreview.
class CarPicture {
  public:
    CarPicture(hd::Painter &painter, hd::ArtStore &art, std::filesystem::path dat,
               std::filesystem::path executable);
    ~CarPicture();
    // `control` is the 171x93 control that shows the car.
    void draw(std::size_t model, std::int32_t paint, double degrees, hd::Box control);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mcr::app
