// The open ground of the two themes, as the snow and the volcanic courses of the original have it:
// roads on banks that fall steeply to lower land, combed in strokes along its fall, with bowls
// that hold a frozen lake or molten rock.
#pragma once

#include "catalogue.hpp"
#include "site.hpp"

#include <functional>
#include <initializer_list>
#include <memory>
#include <vector>

namespace studio::elements {

// A number for every place of the ground, from a table, so that paint may ask for it at every ray.
class Field {
  public:
    Field() = default;
    explicit Field(const std::function<float(P2)> &f);
    [[nodiscard]] float operator()(P2 p) const;

  private:
    static constexpr int side_ = 1001;
    static constexpr float extent_ = 26.F;
    std::shared_ptr<std::vector<float>> values_;
};

// A lake or a stream. Its middle line as the viewer sees it, with half its width in `z`. The
// surface lies `deep` below the land around it.
struct Basin {
    std::vector<V> line;
    float deep{.45F};
};

struct Terrain {
    std::vector<Basin> basins;
    // Added to the open land, which follows the roads at a distance and lies `sunk` below them.
    std::function<float(P2 seen)> height{};
    // How much of it is bare rock, from 0 to 1.
    std::function<float(P2 seen)> rock{};
    float sunk{.30F}, hills{.55F};
    float waves{1.F}, patches{1.F}; // of snow, as in `Snowfield`
    std::uint32_t seed{1};
};

class Ground {
  public:
    // Shapes the ground around the roads. Bridges stand free above it.
    Ground(Work &w, Terrain terrain);
    // Lays it with the look of a theme, fills the bowls and puts the roads on their beds.
    void snow(Work &w, float light = .60F) const;
    void scorch(Work &w, const Scorch &look, float shine = .55F) const;
    [[nodiscard]] const Land &land() const { return *land_; }
    // How far a place as seen lies from the nearest shore: negative on a lake.
    [[nodiscard]] float shore(P2 seen) const { return shore_(uv(seen.x, seen.y)); }

  private:
    void fill(Work &w, int material, const std::function<void(V)> &each) const;
    Terrain terrain_;
    std::vector<float> levels_; // of the lakes
    Field shore_, level_, rock_, gap_;
    std::shared_ptr<Land> land_;
};

} // namespace studio::elements
