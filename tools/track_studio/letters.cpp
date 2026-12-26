// Lettering for signs, labels and road paint: a small alphabet of our own.
#include "kit.hpp"

#include <cctype>

namespace studio {
namespace {

// Seven rows of five points, top row first.
struct Glyph {
    char c;
    std::array<const char *, 7> rows;
};
constexpr Glyph glyphs[] = {{'A', {".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
                            {'B', {"####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."}},
                            {'C', {".####", "#....", "#....", "#....", "#....", "#....", ".####"}},
                            {'D', {"####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."}},
                            {'E', {"#####", "#....", "#....", "####.", "#....", "#....", "#####"}},
                            {'F', {"#####", "#....", "#....", "####.", "#....", "#....", "#...."}},
                            {'G', {".####", "#....", "#....", "#.###", "#...#", "#...#", ".####"}},
                            {'H', {"#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
                            {'I', {".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."}},
                            {'J', {"..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.."}},
                            {'K', {"#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"}},
                            {'L', {"#....", "#....", "#....", "#....", "#....", "#....", "#####"}},
                            {'M', {"#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"}},
                            {'N', {"#...#", "##..#", "#.#.#", "#.#.#", "#..##", "#...#", "#...#"}},
                            {'O', {".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
                            {'P', {"####.", "#...#", "#...#", "####.", "#....", "#....", "#...."}},
                            {'Q', {".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"}},
                            {'R', {"####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"}},
                            {'S', {".####", "#....", "#....", ".###.", "....#", "....#", "####."}},
                            {'T', {"#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."}},
                            {'U', {"#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
                            {'V', {"#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."}},
                            {'W', {"#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#"}},
                            {'X', {"#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"}},
                            {'Y', {"#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."}},
                            {'Z', {"#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"}},
                            {'0', {".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."}},
                            {'1', {"..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."}},
                            {'2', {".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"}},
                            {'3', {"####.", "....#", "....#", ".###.", "....#", "....#", "####."}},
                            {'4', {"...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."}},
                            {'5', {"#####", "#....", "####.", "....#", "....#", "#...#", ".###."}},
                            {'6', {".###.", "#....", "#....", "####.", "#...#", "#...#", ".###."}},
                            {'7', {"#####", "....#", "...#.", "..#..", "..#..", ".#...", ".#..."}},
                            {'8', {".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."}},
                            {'9', {".###.", "#...#", "#...#", ".####", "....#", "....#", ".###."}},
                            {'.', {".....", ".....", ".....", ".....", ".....", "..#..", "..#.."}},
                            {',', {".....", ".....", ".....", ".....", "..#..", "..#..", ".#..."}},
                            {'!', {"..#..", "..#..", "..#..", "..#..", "..#..", ".....", "..#.."}},
                            {'?', {".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#.."}},
                            {'-', {".....", ".....", ".....", ".###.", ".....", ".....", "....."}},
                            {'+', {".....", "..#..", "..#..", "#####", "..#..", "..#..", "....."}},
                            {'/', {"....#", "....#", "...#.", "..#..", ".#...", "#....", "#...."}},
                            {':', {".....", "..#..", "..#..", ".....", "..#..", "..#..", "....."}},
                            {'=', {".....", ".....", "#####", ".....", "#####", ".....", "....."}},
                            {'<', {"...#.", "..#..", ".#...", "#....", ".#...", "..#..", "...#."}},
                            {'>', {".#...", "..#..", "...#.", "....#", "...#.", "..#..", ".#..."}},
                            {'%', {"##..#", "##.#.", "...#.", "..#..", ".#...", ".#.##", "#..##"}},
                            {'*', {".....", "#.#.#", ".###.", "#####", ".###.", "#.#.#", "....."}},
                            {'(', {"...#.", "..#..", ".#...", ".#...", ".#...", "..#..", "...#."}},
                            {')', {".#...", "..#..", "...#.", "...#.", "...#.", "..#..", ".#..."}},
                            {'^', {"..#..", ".###.", "#.#.#", "..#..", "..#..", "..#..", "..#.."}}};

const Glyph *glyph(char c) {
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    for (const auto &g : glyphs)
        if (g.c == c) return &g;
    return nullptr;
}

} // namespace

bool ink(char c, float x, float y) {
    const auto *g = glyph(c);
    if (!g || x < 0 || x >= 1 || y < 0 || y >= 1) return false;
    return g->rows[static_cast<std::size_t>((1 - y) * 6.999F)][static_cast<std::size_t>(x * 5)] ==
           '#';
}

float text_width(const std::string &text, float height) {
    return text.empty() ? 0.F : (static_cast<float>(text.size()) * 6 - 1) / 7 * height;
}

void letters(Mesh &mesh, const Frame &f, const std::string &text, float height, int material,
             float place, float thick) {
    mesh.use(material);
    const float dot = height / 7;
    float x = -text_width(text, height) * place;
    for (const char c : text) {
        if (const auto *g = glyph(c))
            for (int row = 0; row < 7; ++row)
                for (int from = 0; from < 5; ++from) {
                    if (g->rows[static_cast<std::size_t>(row)][from] != '#') continue;
                    int to = from;
                    while (to < 5 && g->rows[static_cast<std::size_t>(row)][to] == '#') ++to;
                    const float x0 = x + static_cast<float>(from) * dot,
                                x1 = x + static_cast<float>(to) * dot;
                    const float y1 = height - static_cast<float>(row) * dot, y0 = y1 - dot;
                    if (thick > 0)
                        mesh.box(f, {x0, y0, 0}, {x1, y1, thick});
                    else
                        mesh.flat({f.at({x0, y0, .002F}), f.at({x1, y0, .002F}),
                                   f.at({x1, y1, .002F}), f.at({x0, y1, .002F})});
                    from = to;
                }
        x += 6 * dot;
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
