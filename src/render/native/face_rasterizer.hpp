#pragma once

#include "mcr/render/sample_bounds.hpp"
#include "mcr/render/sample_grid.hpp"
#include "renderer_impl.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace mcr::render {

// Per-frame references shared by every car. Ghosts and opponents have
// their own projection and visibility but use the same working buffers.
struct NativeRenderer::Impl::FaceRasterizer {
    const std::array<float, 16> &mvp;
    bool backface_culling;
    bool reverse_scanline_winding;
    bool show_native_wheels;
    bool race_projection_enabled;
    bool painter_order;
    int surface_width;
    int surface_height;
    int render_width;
    int render_height;
    int world_height;
    // Race sample grid; the picker path keeps 2x2.
    SampleGrid race_samples;
    double native_min_z;
    double native_max_z;
    const NativePixelFormat &pixel_format;
    std::vector<std::uint8_t> &covered;
    std::vector<double> &depth;
    std::vector<std::uint16_t> &supersample_pixels;
    std::size_t &scanline_visible_geometry_spans;

    [[nodiscard]] SampleBounds draw(const GpuScene *car_scene,
                                    const NativePickerProjection *projection,
                                    const NativeVisibilityRuns *visibility_runs,
                                    std::int32_t visibility_top, std::uint16_t visibility_mask,
                                    bool count_spans) const;

    void composite_car(std::span<std::uint16_t> resolved_pixels, bool opaque,
                       SampleBounds bounds) const;
};

} // namespace mcr::render
