#pragma once

#include "mcr/hd/art_store.hpp"
#include "mcr/hd/tape.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string_view>
#include <vector>

namespace mcr::hd {

// Draws a tape with the best art and at the size of the painter's view.
class TapePlayer {
  public:
    TapePlayer(Painter &painter, ArtStore &art) : painter_(painter), art_(art) {}
    ~TapePlayer();
    TapePlayer(const TapePlayer &) = delete;
    TapePlayer &operator=(const TapePlayer &) = delete;

    void play(const Tape &tape);
    std::function<void(const Tape::Step &)> custom; // draws custom steps
    // The animated pointer of `step` with its hot spot at a game pixel.
    void draw_pointer(const Tape::Step &step, double x, double y);

  private:
    struct Coverage { // a picture made of coverage values, and its source
        std::vector<std::uint8_t> source;
        Image image;
        int cell_width{}, cell_height{};
    };
    struct Loose { // RGB565 pixels without a known source
        std::shared_ptr<const Tape::Pixels> source;
        Image image;
        std::uint64_t used{};
    };
    void picture(const Tape::Step &step);
    void text(const Tape::Step &step);
    void marker(const Tape::Step &step);
    [[nodiscard]] const Coverage &atlas(const formats::SystemFont &font);
    [[nodiscard]] const Image &minimap(const formats::CourseMinimapMask &mask);
    [[nodiscard]] const Image &loose(const Tape::Step &step);

    Painter &painter_;
    ArtStore &art_;
    std::map<const void *, Coverage> coverage_;
    std::map<const void *, Loose> loose_;
    std::uint64_t plays_{};
};

} // namespace mcr::hd
