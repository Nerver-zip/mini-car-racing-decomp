#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

namespace mcr::render {

class VehicleCatalogSelection {
public:
    [[nodiscard]] std::size_t model_index() const noexcept { return model_index_; }
    [[nodiscard]] std::int32_t variant() const noexcept { return variant_; }
    [[nodiscard]] std::optional<std::size_t> dat_resource_id() const noexcept;

    [[nodiscard]] bool select_model(std::size_t model_index) noexcept;
    [[nodiscard]] bool select_variant(std::int32_t variant) noexcept;
    void cycle_model(int direction) noexcept;
    void cycle_variant(int direction) noexcept;

private:
    std::size_t model_index_{};
    std::int32_t variant_{-1};
};

} // namespace mcr::render
