// Lettering for signs, labels and road paint: a small alphabet of our own.
#include "kit.hpp"

#include <cctype>
#include <cstdlib>
#include <map>

namespace studio {
namespace {

// Strokes of a pen with a round tip on a sheet of 4 by 6. A stroke is a list of
// corners "x,y"; a third number rounds the corner. A bar starts a new stroke.
struct Glyph {
    char c;
    const char *strokes;
};
constexpr Glyph glyphs[] = {
    {'A', "0,0 2,6 4,0|0.8,2 3.2,2"},
    {'B', "0,3.1 0,6 3.6,6,1.4 3.6,3.1,1.4 0,3.1 0,0 4,0,1.5 4,3.1,1.5 2,3.1"},
    {'C', "4,4.5 4,6,1.9 0,6,1.9 0,0,1.9 4,0,1.9 4,1.5"},
    {'D', "0,3 0,6 4,6,2.3 4,0,2.3 0,0 0,3"},
    {'E', "4,6 0,6 0,0 4,0|0,3.1 3.3,3.1"},
    {'F', "4,6 0,6 0,0|0,3 3.3,3"},
    {'G', "4,4.6 4,6,1.9 0,6,1.9 0,0,1.9 4,0,1.7 4,2.8 2.3,2.8"},
    {'H', "0,0 0,6|4,0 4,6|0,3 4,3"},
    {'I', "2,0 2,6"},
    {'J', "3.5,6 3.5,0,1.7 0,0,1.7 0,1.7"},
    {'K', "0,0 0,6|4,6 0,2.3|1.5,3.7 4,0"},
    {'L', "0,6 0,0 3.8,0"},
    {'M', "0,0 0,6 2,2.6 4,6 4,0"},
    {'N', "0,0 0,6 4,0 4,6"},
    {'O', "0,3 0,6,1.9 4,6,1.9 4,0,1.9 0,0,1.9 0,3"},
    {'P', "0,0 0,6 4,6,1.6 4,2.7,1.6 0,2.7"},
    {'Q', "0,3 0,6,1.9 4,6,1.9 4,0,1.9 0,0,1.9 0,3|2.5,1.6 4.2,-.3"},
    {'R', "0,0 0,6 4,6,1.6 4,2.8,1.6 0,2.8|2,2.8 4,0"},
    {'S', "3.8,4.8 3.8,6,1.3 0.1,6,1.45 0.1,3.1,1.4 4,3.1,1.4 4,0,1.45 0,0,1.3 0,1.2"},
    {'T', "0,6 4,6|2,6 2,0"},
    {'U', "0,6 0,0,1.9 4,0,1.9 4,6"},
    {'V', "0,6 2,0 4,6"},
    {'W', "0,6 0.9,0 2,4 3.1,0 4,6"},
    {'X', "0,6 4,0|0,0 4,6"},
    {'Y', "0,6 2,2.9 4,6|2,2.9 2,0"},
    {'Z', "0,6 4,6 0,0 4,0"},
    {'0', "0.1,3 0.1,6,1.85 3.9,6,1.85 3.9,0,1.85 0.1,0,1.85 0.1,3"},
    {'1', "0.8,4.8 2.3,6 2.3,0"},
    {'2', "0,4.7 0,6,1.6 4,6,1.7 4,3.6,1.4 0,0 4,0"},
    {'3', "0.1,4.9 0.1,6,1.2 3.7,6,1.4 3.7,3.1,1.4 1.6,3.1|2,3.1 4,3.1,1.5 4,0,1.5 0,0,1.3 0,1.2"},
    {'4', "3,0 3,6 0,1.8 4.1,1.8"},
    {'5', "3.7,6 0.5,6 0.3,3.6 4,3.6,1.7 4,0,1.7 0,0,1.4 0,1.1"},
    {'6', "3.7,5 3.7,6,1.2 0,6,1.9 0,0,1.8 4,0,1.7 4,3.5,1.7 0,3.5,1.6 0,2.2"},
    {'7', "0,6 4,6 1.5,0"},
    {'8', "0.2,4.6 0.2,6,1.4 3.8,6,1.4 3.8,3.2,1.4 0.2,3.2,1.4 0.2,4.6|0,1.6 0,3.2,1.5 4,3.2,1.5 "
          "4,0,1.55 0,0,1.55 0,1.6"},
    {'9', "0.3,1 0.3,0,1.2 4,0,1.9 4,6,1.8 0,6,1.7 0,2.5,1.7 4,2.5,1.6 4,3.8"},
    {'.', "2,0 2,0.1"},
    {',', "2,0.2 1.5,-0.9"},
    {'!', "2,6 2,2|2,0 2,0.1"},
    {'?', "0,4.7 0,6,1.6 4,6,1.7 4,3.4,1.3 2,3,.8 2,1.9|2,0 2,0.1"},
    {'-', "0.9,3 3.1,3"},
    {'+', "0,3 4,3|2,1 2,5"},
    {'/', "0,0 4,6"},
    {':', "2,1 2,1.1|2,4.2 2,4.3"},
    {'=', "0,2 4,2|0,4 4,4"},
    {'<', "3.4,5.4 0.6,3 3.4,0.6"},
    {'>', "0.6,5.4 3.4,3 0.6,0.6"},
    {'%', "0,0 4,6|0.4,5.4 0.4,5.5|3.6,0.5 3.6,0.6"},
    {'*', "2,1 2,5|0.3,2 3.7,4|0.3,4 3.7,2"},
    {'(', "3,6.3 1.5,5,1.4 1.5,1,1.4 3,-.3"},
    {')', "1,6.3 2.5,5,1.4 2.5,1,1.4 1,-.3"},
    {'^', "2,0 2,6|0.4,4.3 2,6 3.6,4.3"}};

using Stroke = std::vector<P2>;
std::vector<Stroke> drawn(const char *text) {
    struct Corner {
        P2 p;
        float round{};
    };
    std::vector<Stroke> all;
    std::vector<Corner> corners;
    const auto finish = [&] {
        Stroke stroke;
        for (std::size_t i = 0; i < corners.size(); ++i) {
            const auto &c = corners[i];
            if (c.round <= 0 || i == 0 || i + 1 == corners.size()) {
                stroke.push_back(c.p);
                continue;
            }
            const P2 before = corners[i - 1].p - c.p, after = corners[i + 1].p - c.p;
            const P2 a = c.p + unit(before) * std::min(c.round, length(before)),
                     b = c.p + unit(after) * std::min(c.round, length(after));
            constexpr int steps = 9; // near enough to an arc
            for (int j = 0; j <= steps; ++j) {
                const float t = static_cast<float>(j) / steps, u = 1 - t, k = 1.42F;
                const float whole = u * u + k * u * t + t * t;
                stroke.push_back((a * (u * u) + c.p * (k * u * t) + b * (t * t)) * (1 / whole));
            }
        }
        all.push_back(std::move(stroke)), corners.clear();
    };
    for (const char *at = text; *at;) {
        if (*at == '|') {
            finish(), ++at;
            continue;
        }
        std::array<float, 3> number{};
        for (std::size_t i = 0; i < 3; ++i) {
            char *next{};
            number[i] = std::strtof(at, &next);
            at = next;
            if (*at != ',') break;
            ++at;
        }
        corners.push_back({{number[0], number[1]}, number[2]});
        while (*at == ' ') ++at;
    }
    finish();
    return all;
}

const std::vector<Stroke> *glyph(char c) {
    static const auto all = [] {
        std::map<char, std::vector<Stroke>> known;
        for (const auto &g : glyphs) known[g.c] = drawn(g.strokes);
        return known;
    }();
    const auto found = all.find(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    return found == all.end() ? nullptr : &found->second;
}
constexpr float pen = .47F; // half the width of a stroke

} // namespace

bool ink(char c, float x, float y) {
    const auto *strokes = glyph(c);
    if (!strokes) return false;
    const P2 p{x * 5 - .5F, y * 7 - .5F};
    for (const auto &stroke : *strokes)
        for (std::size_t i = 0; i + 1 < stroke.size(); ++i)
            if (to_segment(p, stroke[i], stroke[i + 1]) < pen) return true;
    return false;
}

float text_width(const std::string &text, float height) {
    return text.empty() ? 0.F : (static_cast<float>(text.size()) * 6 - 1) / 7 * height;
}

void letters(Mesh &mesh, const Frame &f, const std::string &text, float height, int material,
             float place, float thick) {
    mesh.use(material);
    const float unit_ = height / 7;
    float x = -text_width(text, height) * place;
    const auto fill = [&](const std::vector<P2> &outline) {
        if (thick > 0) {
            mesh.prism(f, outline, thick);
            return;
        }
        std::vector<V> corners;
        for (const P2 &p : outline) corners.push_back(f.at({p.x, p.y, .002F}));
        mesh.flat(corners);
    };
    for (const char c : text) {
        if (const auto *strokes = glyph(c))
            for (const auto &stroke : *strokes) {
                const auto at = [&](P2 p) {
                    return P2{x + (p.x + .5F) * unit_, (p.y + .5F) * unit_};
                };
                const float r = pen * unit_;
                for (std::size_t i = 0; i < stroke.size(); ++i) {
                    const P2 a = at(stroke[i]);
                    // A round tip at both ends and at every sharp corner.
                    bool tip = i == 0 || i + 1 == stroke.size();
                    if (!tip) {
                        const P2 u = unit(stroke[i] - stroke[i - 1]),
                                 v = unit(stroke[i + 1] - stroke[i]);
                        tip = dot(u, v) < .8F;
                    }
                    if (tip) {
                        std::vector<P2> round;
                        for (int k = 0; k < 12; ++k)
                            round.push_back(a + polar(static_cast<float>(k) * pi / 6, r));
                        fill(round);
                    }
                    if (i + 1 == stroke.size()) continue;
                    const P2 b = at(stroke[i + 1]);
                    // The sides of neighbours meet where the stroke bends gently.
                    const auto side = [&](std::size_t k) {
                        const P2 before = k ? unit(stroke[k] - stroke[k - 1])
                                            : unit(stroke[k + 1] - stroke[k]),
                                 after = k + 1 < stroke.size() ? unit(stroke[k + 1] - stroke[k])
                                                               : before;
                        return dot(before, after) < .8F ? left_of(unit(b - a))
                                                        : left_of(unit(before + after));
                    };
                    const P2 p = side(i) * r, q = side(i + 1) * r;
                    fill({a - p, b - q, b + q, a + p});
                }
            }
        x += 6 * unit_;
    }
}

Frame facing(V foot, float yaw) { // x to the right and y up for someone who looks along `yaw`
    const Frame f = studio::place(foot, yaw);
    return {f.o, -f.y, f.z, -f.x};
}

void line_up(const Line3 &line, float piece, float tolerance,
             const std::function<void(const Frame &, float)> &straight, float small,
             const std::function<void(const Frame &, int)> &bent) {
    // Places by distance along the line.
    std::vector<float> s{0};
    std::vector<V> p = line.points;
    if (p.size() < 2) return;
    if (line.closed) p.push_back(p.front());
    for (std::size_t i = 1; i < p.size(); ++i) s.push_back(s.back() + length(p[i] - p[i - 1]));
    const auto at = [&](float where) {
        const auto i = static_cast<std::size_t>(
            std::clamp<std::ptrdiff_t>(std::upper_bound(s.begin(), s.end(), where) - s.begin(), 1,
                                       static_cast<std::ptrdiff_t>(s.size()) - 1));
        const float l = s[i] - s[i - 1];
        return mix(p[i - 1], p[i], l > 0 ? clamp01((where - s[i - 1]) / l) : 0);
    };
    const auto between = [&](float a, float b) {
        const V from = at(a), to = at(b), way = unit(to - from);
        Frame f = studio::place((from + to) * .5F, std::atan2(way.y, way.x));
        return f.pitched(std::asin(std::clamp(way.z, -1.F, 1.F)));
    };
    const float whole = s.back();
    int number = 0;
    for (float a = 0; a < whole - small * .5F;) {
        bool fits = a + piece <= whole;
        if (fits) {
            const V from = at(a), to = at(a + piece);
            for (int i = 1; i < 8 && fits; ++i)
                fits = length(at(a + piece * static_cast<float>(i) / 8) -
                              mix(from, to, static_cast<float>(i) / 8)) < tolerance;
        }
        const float step = fits ? piece : std::min(small, whole - a);
        if (fits)
            straight(between(a, a + step), step);
        else if (bent)
            bent(between(a, a + step), number);
        ++number, a += step;
    }
}

} // namespace studio
