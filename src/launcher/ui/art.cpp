// Original artwork, drawn from a few numbers: a toy circuit seen from above,
// its cars, the wordmark and the monitor sketch. No image files.
#include "theme.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace mcr::launcher::ui {
namespace {

// Center line in units of the picture's height, clockwise from the grid.
constexpr std::array<ImVec2, 13> corners{{{0.95F, 0.14F},
                                          {1.55F, 0.13F},
                                          {1.86F, 0.26F},
                                          {1.80F, 0.48F},
                                          {1.48F, 0.50F},
                                          {1.36F, 0.66F},
                                          {1.62F, 0.80F},
                                          {1.50F, 0.95F},
                                          {1.05F, 0.90F},
                                          {0.96F, 0.62F},
                                          {0.72F, 0.50F},
                                          {0.46F, 0.40F},
                                          {0.52F, 0.18F}}};

struct Path {
    std::vector<ImVec2> points;
    std::vector<float> along; // distance from the start
    float length{};

    Path() {
        constexpr int steps = 18;
        const auto at = [](std::size_t i) { return corners[i % corners.size()]; };
        for (std::size_t i = 0; i < corners.size(); ++i) {
            const auto p0 = at(i + corners.size() - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
            for (int s = 0; s < steps; ++s) {
                const float t = static_cast<float>(s) / steps, t2 = t * t, t3 = t2 * t;
                const auto mix = [&](float a, float b, float c, float d) {
                    return 0.5F * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t2 +
                                   (3 * b - a - 3 * c + d) * t3);
                };
                points.push_back({mix(p0.x, p1.x, p2.x, p3.x), mix(p0.y, p1.y, p2.y, p3.y)});
            }
        }
        for (std::size_t i = 0; i < points.size(); ++i) {
            along.push_back(length);
            const auto next = points[(i + 1) % points.size()];
            length += std::hypot(next.x - points[i].x, next.y - points[i].y);
        }
    }

    struct Place {
        ImVec2 at, forward;
    };
    [[nodiscard]] Place place(float distance) const {
        distance = std::fmod(std::fmod(distance, length) + length, length);
        const auto after = std::upper_bound(along.begin(), along.end(), distance);
        const auto i = static_cast<std::size_t>(after - along.begin()) - 1;
        const auto a = points[i], b = points[(i + 1) % points.size()];
        const float span = std::max(1e-4F, std::hypot(b.x - a.x, b.y - a.y));
        const float t = (distance - along[i]) / span;
        return {{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t},
                {(b.x - a.x) / span, (b.y - a.y) / span}};
    }
};

// A toy car about `length` long, facing `forward`.
void car(ImDrawList *draw, ImVec2 at, ImVec2 forward, float length, ImU32 paint, ImU32 stripe) {
    const ImVec2 side{-forward.y, forward.x};
    const auto quad = [&](float front, float back, float half, float offset, ImU32 color) {
        const auto point = [&](float along, float across) {
            return ImVec2{at.x + (forward.x * along + side.x * across) * length,
                          at.y + (forward.y * along + side.y * across) * length};
        };
        draw->AddQuadFilled(point(front, offset - half), point(front, offset + half),
                            point(back, offset + half), point(back, offset - half), color);
    };
    const ImU32 dark = IM_COL32(0x14, 0x15, 0x18, 255);
    for (const float offset : {-0.26F, 0.26F}) {
        quad(0.38F, 0.20F, 0.06F, offset, dark);
        quad(-0.20F, -0.40F, 0.06F, offset, dark);
    }
    quad(0.50F, -0.50F, 0.215F, 0, paint);
    quad(0.50F, -0.50F, 0.05F, 0, stripe);
    quad(0.20F, 0.04F, 0.17F, 0, dark);
    quad(-0.24F, -0.34F, 0.16F, 0, dark);
    quad(-0.44F, -0.53F, 0.27F, 0, stripe);
}

} // namespace

void circuit(ImDrawList *draw, ImVec2 min, ImVec2 max, bool racing) {
    static const Path path;
    const ImU32 ground =
        look().high_contrast ? IM_COL32(0x10, 0x10, 0x10, 255) : IM_COL32(0xD9, 0x6A, 0x1F, 255);
    const ImU32 shade =
        look().high_contrast ? IM_COL32(0x18, 0x18, 0x18, 255) : IM_COL32(0xCB, 0x5F, 0x18, 255);
    draw->PushClipRect(min, max, true);
    draw->AddRectFilled(min, max, ground);
    // Fit by height and keep the drawing at the right edge.
    const float unit = std::max((max.y - min.y) * 1.02F, (max.x - min.x) / 2.05F);
    const ImVec2 origin{max.x - unit * 2.0F, (min.y + max.y) / 2 - unit * 0.53F};
    // Mown bands give the ground a direction without a texture.
    for (float x = min.x - (max.y - min.y); x < max.x; x += unit * 0.22F)
        draw->AddQuadFilled({x + (max.y - min.y) * 0.3F, min.y},
                            {x + (max.y - min.y) * 0.3F + unit * 0.11F, min.y},
                            {x + unit * 0.11F, max.y}, {x, max.y}, shade);
    const auto map = [&](ImVec2 p) { return ImVec2{origin.x + p.x * unit, origin.y + p.y * unit}; };
    std::vector<ImVec2> line;
    line.reserve(path.points.size());
    for (const auto &point : path.points)
        line.push_back(map(point));
    const auto stroke = [&](ImU32 color, float width) {
        draw->AddPolyline(line.data(), static_cast<int>(line.size()), color, width * unit,
                          ImDrawFlags_Closed);
    };
    const ImU32 asphalt = IM_COL32(0x2A, 0x2D, 0x33, 255), paint = IM_COL32(0xF4, 0xF1, 0xE8, 255),
                red = IM_COL32(0xC9, 0x2A, 0x22, 255);
    // Kerbs: red under white dashes, following the road.
    stroke(red, 0.170F);
    const float kerb = path.length / 92;
    for (int i = 0; i < 92; i += 2) {
        const auto a = path.place(static_cast<float>(i) * kerb),
                   b = path.place(static_cast<float>(i + 1) * kerb);
        draw->AddLine(map(a.at), map(b.at), paint, 0.170F * unit);
    }
    stroke(asphalt, 0.146F);
    for (int i = 0; i < 46; ++i) {
        const auto a = path.place((static_cast<float>(i) + 0.3F) * kerb * 2),
                   b = path.place((static_cast<float>(i) + 0.7F) * kerb * 2);
        draw->AddLine(map(a.at), map(b.at), IM_COL32(0xF4, 0xF1, 0xE8, 110), 0.006F * unit);
    }
    // Start line, two rows of squares.
    const auto start = path.place(path.length * 0.045F);
    const ImVec2 side{-start.forward.y, start.forward.x};
    for (int row = 0; row < 2; ++row)
        for (int i = 0; i < 8; ++i) {
            const float across = (static_cast<float>(i) - 3.5F) * 0.0176F,
                        ahead = static_cast<float>(row) * 0.0176F;
            const ImVec2 at = map({start.at.x + side.x * across + start.forward.x * ahead,
                                   start.at.y + side.y * across + start.forward.y * ahead});
            const float half = 0.0090F * unit;
            draw->AddRectFilled({at.x - half, at.y - half}, {at.x + half, at.y + half},
                                (row + i) % 2 ? paint : IM_COL32(0x14, 0x15, 0x18, 255));
        }
    struct Racer {
        float grid, speed, lane;
        ImU32 paint, stripe;
    };
    const std::array<Racer, 4> racers{
        {{-0.05F, 0.200F, -0.028F, IM_COL32(0xFF, 0xC6, 0x0A, 255),
          IM_COL32(0x16, 0x18, 0x1C, 255)},
         {-0.14F, 0.196F, 0.030F, IM_COL32(0x2F, 0x7B, 0xD9, 255), paint},
         {-0.24F, 0.203F, -0.024F, paint, red},
         {-0.33F, 0.193F, 0.028F, IM_COL32(0x3E, 0xA3, 0x5A, 255), paint}}};
    const float time = racing ? animation_time() : 0;
    for (const auto &racer : racers) {
        const auto here = path.place(path.length * 0.045F + racer.grid + time * racer.speed);
        // Look a little ahead, as a driver does, for a steady heading.
        const auto ahead =
            path.place(path.length * 0.045F + racer.grid + time * racer.speed + 0.05F);
        ImVec2 forward{ahead.at.x - here.at.x, ahead.at.y - here.at.y};
        const float size = std::max(1e-4F, std::hypot(forward.x, forward.y));
        forward = {forward.x / size, forward.y / size};
        const float sway =
            racing ? std::sin(time * 0.7F + racer.grid * 20) * 0.010F * (time > 0 ? 1.0F : 0.0F)
                   : 0;
        const ImVec2 at{here.at.x - forward.y * (racer.lane + sway),
                        here.at.y + forward.x * (racer.lane + sway)};
        car(draw, map(at), forward, 0.092F * unit, racer.paint, racer.stripe);
    }
    draw->PopClipRect();
}

void wordmark(ImVec2 at, float height) {
    const auto &c = colors();
    auto *draw = ImGui::GetWindowDrawList();
    const float scale = look().scale;
    float below = at.y;
    {
        const Text font(Font::display, height / scale * 0.62F);
        draw->AddText(at, c.accent, "MINI CAR");
        below += ImGui::GetTextLineHeight() * 0.82F;
    }
    const Text font(Font::display, height / scale * 0.62F);
    draw->AddText({at.x, below}, c.text, "RACING");
}

void monitor_sketch(ImVec2 size, ImVec2 monitor, ImVec2 window, ImVec4 picture) {
    const auto &c = colors();
    auto *draw = ImGui::GetWindowDrawList();
    const auto min = ImGui::GetCursorScreenPos();
    const float fit = std::min(size.x / monitor.x, size.y / monitor.y);
    const ImVec2 screen{monitor.x * fit, monitor.y * fit};
    const ImVec2 a{min.x, min.y}, b{a.x + screen.x, a.y + screen.y};
    draw->AddRectFilled(a, b, c.raised, px(3));
    const ImVec2 w{a.x + (monitor.x - window.x) * fit / 2, a.y + (monitor.y - window.y) * fit / 2};
    draw->AddRectFilled(w, {w.x + window.x * fit, w.y + window.y * fit}, IM_COL32_BLACK);
    const ImVec2 p{w.x + picture.x * fit, w.y + picture.y * fit},
        q{p.x + picture.z * fit, p.y + picture.w * fit};
    if (q.x > p.x && q.y > p.y)
        circuit(draw, p, q, false);
    draw->AddRect(a, b, c.line, px(3), std::max(1.0F, px(2)));
    ImGui::Dummy(screen);
}

} // namespace mcr::launcher::ui
