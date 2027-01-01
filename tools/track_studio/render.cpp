#include "render.hpp"

#include <cstdio>
#include <stdexcept>

namespace studio {
namespace {

// A sequence that fills a square evenly, shifted per pixel.
struct Sequence {
    float a, b;
    int i{};
    P2 next() {
        ++i;
        return {fract(a + static_cast<float>(i) * .7548776662F),
                fract(b + static_cast<float>(i) * .5698402910F)};
    }
};
Sequence sequence(int x, int y, int use) { return {hash(x, y, use, 11U), hash(x, y, use, 23U)}; }

V around(V n, P2 r) { // cosine distribution
    const float phi = 2 * pi * r.x, s = std::sqrt(r.y);
    const Frame f = along({}, n);
    return unit(f.x * (std::cos(phi) * s) + f.y * (std::sin(phi) * s) + f.z * std::sqrt(1.F - r.y));
}
V in_cone(V axis, float size, P2 r) {
    const float phi = 2 * pi * r.x, s = std::sqrt(r.y) * size;
    const Frame f = along({}, axis);
    return unit(f.z + f.x * (std::cos(phi) * s) + f.y * (std::sin(phi) * s));
}

Hit resolve(const Scene &scene, const Ray &ray, const Strike &s, int &material_index) {
    const auto &t = scene.mesh.triangles[s.triangle];
    const auto &a = scene.mesh.vertices[t.a], &b = scene.mesh.vertices[t.b],
               &c = scene.mesh.vertices[t.c];
    const float w = 1.F - s.u - s.v;
    Hit hit;
    hit.p = ray.o + ray.d * s.distance;
    hit.g = unit(cross(b.p - a.p, c.p - a.p));
    hit.n = unit(a.n * w + b.n * s.u + c.n * s.v);
    hit.t = a.t * w + b.t * s.u + c.t * s.v;
    hit.view = -ray.d;
    if (dot(hit.g, ray.d) > 0) hit.g = -hit.g;
    if (dot(hit.n, hit.g) < 0) hit.n = -hit.n;
    hit.object = t.object;
    material_index = t.material;
    return hit;
}

bool hole(const Scene &scene, std::uint32_t triangle, float u, float v) {
    const auto &t = scene.mesh.triangles[triangle];
    const auto &m = scene.materials[t.material];
    if (!m.hole) return false;
    const auto &a = scene.mesh.vertices[t.a], &b = scene.mesh.vertices[t.b],
               &c = scene.mesh.vertices[t.c];
    const float w = 1.F - u - v;
    return m.hole(a.p * w + b.p * u + c.p * v, a.t * w + b.t * u + c.t * v);
}

class Shader {
  public:
    Shader(const Scene &scene, const Tracer &tracer) : scene_(scene), tracer_(tracer) {
        see_ = [this](std::uint32_t t, float u, float v) { return !hole(t, u, v); };
        light_passes_ = [this](std::uint32_t t, float u, float v) {
            const auto &m = material(t);
            return !m.glass && !m.ghost && !hole(t, u, v);
        };
        // Lights by square of the ground, so that far ones cost nothing.
        for (std::size_t i = 0; i < scene.lights.size(); ++i) {
            const auto &l = scene.lights[i];
            for (int y = cell(l.p.y - l.reach); y <= cell(l.p.y + l.reach); ++y)
                for (int x = cell(l.p.x - l.reach); x <= cell(l.p.x + l.reach); ++x)
                    near_[index(x, y)].push_back(static_cast<int>(i));
        }
        for (int i = 0; i < 64; ++i) {
            const P2 r{fract(static_cast<float>(i) * .7548776662F),
                       fract(static_cast<float>(i) * .5698402910F)};
            ambient_ += scene.sky.glow(around({0, 0, 1}, r)) / 64.F;
        }
    }

    struct Shaded {
        V light, color, bounced; // light that is done, and colour times bounced light
        V n{};
        float spec{};
        float depth{1e9F};
        std::uint16_t object{}, material{};
    };

    [[nodiscard]] Hit resolve(const Ray &ray, const Strike &s, int &material_index) const {
        return studio::resolve(scene_, ray, s, material_index);
    }

    // One eye ray. Reflections and glass follow up to `depth` surfaces.
    [[nodiscard]] Shaded eye(const Ray &ray, Sequence &light, Sequence &bounce, int depth,
                             bool gather, float from = 0) const {
        Shaded result;
        const auto s = tracer_.first(ray, from, 1e9F, &see_);
        if (!s.any()) {
            result.light = scene_.sky.glow(ray.d);
            return result;
        }
        int m = 0;
        const Hit hit = resolve(ray, s, m);
        Look look;
        look.n = hit.n;
        scene_.materials[static_cast<std::size_t>(m)].paint(hit, look);
        result.n = look.n, result.depth = s.distance;
        result.spec = clamp01(look.shine * .42F + look.mirror * 1.25F);
        result.object = static_cast<std::uint16_t>(hit.object),
        result.material = static_cast<std::uint16_t>(m);
        result.light = look.glow + direct(hit, look, light.next(), true);
        const V start = hit.p + hit.g * 1e-4F;
        result.color = look.color;
        // Light from the sky and from lit surfaces around. It is smoothed later,
        // so a part of the eye rays is enough.
        if (gather) {
            const V way = around(look.n, bounce.next());
            if (dot(way, hit.g) > 0) result.bounced = far({start, way}, light.next());
        }
        if (depth > 0 && look.mirror > 0) {
            V r = ray.d - look.n * (2 * dot(ray.d, look.n));
            if (look.rough > 0) r = in_cone(unit(r), look.rough, light.next());
            if (dot(r, hit.g) < .01F) r = unit(r + hit.g * (.02F - dot(r, hit.g)));
            const auto seen = eye({start, r}, light, bounce, depth - 1, true);
            result.light = result.light * (1 - look.mirror) + finished(seen) * look.mirror;
            result.color *= 1 - look.mirror;
        }
        if (depth > 0 && luminance(look.through) > 0) {
            const auto seen = eye({hit.p, ray.d}, light, bounce, depth - 1, true, 2e-3F);
            result.light += finished(seen) * look.through;
        }
        if (scene_.air) {
            // Mist adds light and takes some away: apply both parts.
            const V added = scene_.air(hit.p, {}), kept = scene_.air(hit.p, {1, 1, 1}) - added;
            result.light = result.light * kept + added, result.color *= kept;
        }
        return result;
    }
    [[nodiscard]] static V finished(const Shaded &s) { return s.light + s.color * s.bounced; }

  private:
    static int cell(float v) { return std::clamp(static_cast<int>((v + 48.F) / 1.5F), 0, 63); }
    static std::size_t index(int x, int y) { return static_cast<std::size_t>(y * 64 + x); }
    [[nodiscard]] const Material &material(std::uint32_t t) const {
        return scene_.materials[scene_.mesh.triangles[t].material];
    }
    [[nodiscard]] bool hole(std::uint32_t triangle, float u, float v) const {
        return studio::hole(scene_, triangle, u, v);
    }

    [[nodiscard]] V direct(const Hit &hit, const Look &look, P2 r, bool shine) const {
        V sum{};
        const V start = hit.p + hit.g * 1e-4F;
        const auto add = [&](V way, V color) {
            const float facing = dot(look.n, way);
            V part = look.color * color * std::max(0.F, facing);
            if (shine && look.shine > 0 && facing > 0)
                part +=
                    color * (look.shine * std::pow(std::max(0.F, dot(look.n, unit(way + hit.view))),
                                                   look.shine_size));
            sum += part;
        };
        const auto &sky = scene_.sky;
        if (luminance(sky.sun_color) > 0) {
            const V way = in_cone(sky.sun, sky.sun_size, r);
            if (dot(way, look.n) > 0 && dot(way, hit.g) > 0 &&
                !tracer_.blocked({start, way}, 1e-4F, 1e9F, &light_passes_))
                add(way, sky.sun_color);
        }
        const auto &near = near_[index(cell(hit.p.x), cell(hit.p.y))];
        if (near.empty()) return sum;
        // One of the lights, picked by how much it gives here.
        const auto strength = [&](const Light &l) {
            const V d = l.p - hit.p;
            const float far = length(d);
            if (far >= l.reach) return 0.F;
            const float facing = dot(d, look.n) / far;
            if (facing <= 0) return 0.F;
            const float fade = 1 - far / l.reach;
            float value = fade * fade / (far * far + .02F) * facing;
            if (l.cone > -1)
                value *= smooth(l.cone, l.cone + (1 - l.cone) * .4F, -dot(d, unit(l.aim)) / far);
            return value;
        };
        float total = 0;
        std::array<float, 64> weight;
        const auto many = std::min<std::size_t>(near.size(), weight.size());
        for (std::size_t i = 0; i < many; ++i) {
            const auto &l = scene_.lights[static_cast<std::size_t>(near[i])];
            total += weight[i] = strength(l) * luminance(l.color);
        }
        if (total <= 0) return sum;
        float pick = fract(r.x * 7.13F + r.y * 3.71F) * total;
        for (std::size_t i = 0; i < many; ++i) {
            pick -= weight[i];
            if (pick > 0 && i + 1 < many) continue;
            if (weight[i] <= 0) break;
            const auto &l = scene_.lights[static_cast<std::size_t>(near[i])];
            const V goal = l.p + (around({0, 0, 1}, r) - V{0, 0, .5F}) * l.size;
            const V d = goal - start;
            const float far = length(d);
            const V way = d / far;
            if (dot(way, hit.g) <= 0 ||
                tracer_.blocked({start, way}, 1e-4F, far - l.size - .01F, &light_passes_))
                break;
            const float given =
                strength(l) * total / weight[i] / std::max(.05F, dot(unit(l.p - hit.p), look.n));
            add(way, l.color * given);
            break;
        }
        return sum;
    }

    // What arrives from a direction, with one more surface lit simply.
    [[nodiscard]] V far(const Ray &ray, P2 r) const {
        const auto s = tracer_.first(ray, 1e-4F, 60.F, &see_);
        if (!s.any()) return scene_.sky.glow(ray.d);
        int m = 0;
        const Hit hit = resolve(ray, s, m);
        Look look;
        look.n = hit.n;
        scene_.materials[static_cast<std::size_t>(m)].paint(hit, look);
        const V ambient = ambient_ * (.35F + .25F * look.n.z);
        const V sum = look.glow + direct(hit, look, r, false) + look.color * ambient;
        const float bright = luminance(sum); // no single bright spots
        return bright > 4.F ? sum * (4.F / bright) : sum;
    }

    const Scene &scene_;
    const Tracer &tracer_;
    Tracer::Accept see_, light_passes_;
    std::array<std::vector<int>, 64 * 64> near_;
    V ambient_{};
};

// Smooths the bounced light where neighbours lie on the same surface.
void calm(std::vector<V> &light, const Picture &p, const std::vector<V> &place) {
    std::vector<V> other(light.size());
    for (int step : {1, 2, 4}) {
        parallel(p.height, [&](int y) {
            for (int x = 0; x < p.width; ++x) {
                const auto i = p.at(x, y);
                if (p.depth[i] > 1e8F) continue;
                V sum = light[i];
                float total = 1;
                for (int dy = -2; dy <= 2; ++dy)
                    for (int dx = -2; dx <= 2; ++dx) {
                        const int nx = x + dx * step, ny = y + dy * step;
                        if ((!dx && !dy) || nx < 0 || ny < 0 || nx >= p.width || ny >= p.height)
                            continue;
                        const auto j = p.at(nx, ny);
                        if (p.depth[j] > 1e8F) continue;
                        const float same = dot(p.normal[i], p.normal[j]);
                        if (same < .8F) continue;
                        const float off = std::abs(dot(p.normal[i], place[j] - place[i]));
                        const float w =
                            std::exp(-(static_cast<float>(dx * dx + dy * dy)) * .25F - off * 60.F) *
                            (same - .8F) * 5.F;
                        sum += light[j] * w, total += w;
                    }
                other[i] = sum / total;
            }
        });
        light.swap(other);
    }
}

} // namespace

Solid behind_thin(const Scene &scene, const Tracer &tracer, const Ray &ray) {
    const Tracer::Accept solid = [&scene](std::uint32_t t, float u, float v) {
        return !scene.materials[scene.mesh.triangles[t].material].thin && !hole(scene, t, u, v);
    };
    const auto s = tracer.first(ray, 0.F, 1e9F, &solid);
    if (!s.any()) return {};
    int m = 0;
    const Hit hit = resolve(scene, ray, s, m);
    Look look;
    look.n = hit.n;
    scene.materials[static_cast<std::size_t>(m)].paint(hit, look);
    return {hit.p, look.n, s.distance};
}

Picture render(const Scene &scene, const Tracer &tracer, const Camera &camera, int width,
               int height, const RenderSettings &settings) {
    Picture p;
    p.width = width, p.height = height;
    const auto count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    p.color.resize(count), p.normal.resize(count), p.albedo.resize(count), p.place.resize(count);
    p.spec.assign(count, 0.F), p.depth.assign(count, 1e9F);
    p.object.resize(count), p.material.resize(count);
    std::vector<V> bounced(count);
    const Shader shader(scene, tracer);
    const int blocks = (height + 15) / 16;
    parallel(blocks, [&](int row) {
        for (int column = 0; column * 16 < width; ++column) {
            if (settings.wanted && !settings.wanted(column, row)) continue;
            for (int y = row * 16; y < std::min(height, row * 16 + 16); ++y)
                for (int x = column * 16; x < std::min(width, column * 16 + 16); ++x) {
                    const auto i = p.at(x, y);
                    const int whole = settings.top + y;
                    auto inner = sequence(x, whole, 0), light = sequence(x, whole, 1),
                         bounce = sequence(x, whole, 2);
                    V done{}, color{}, in{}, n{};
                    float spec_sum = 0;
                    float in_weight = 0, first = 0, second = 0;
                    int taken = 0;
                    for (int s = 0; s < settings.samples; ++s) {
                        // Even places need fewer eye rays than edges.
                        if (s >= 5 && s % 2) {
                            const float mean = first / static_cast<float>(s);
                            const float spread = second / static_cast<float>(s) - mean * mean;
                            const float error =
                                std::sqrt(std::max(0.F, spread) / static_cast<float>(s));
                            if (error < .02F * mean + .002F) break;
                        }
                        const P2 at = inner.next();
                        const P2 pixel{(static_cast<float>(x) + at.x) / settings.scale,
                                       (static_cast<float>(whole) + at.y) / settings.scale};
                        const Ray ray = camera.ray(pixel);
                        auto seen = shader.eye(ray, light, bounce, 2, s % 3 == 0);
                        if (seen.depth > 1e8F && scene.backdrop)
                            seen.light = scene.backdrop(pixel, camera);
                        // Soft limit against single bright dots.
                        const float bright = luminance(seen.light);
                        if (bright > 8.F) seen.light *= 8.F / bright;
                        done += seen.light, color += seen.color, spec_sum += seen.spec, ++taken;
                        const float value =
                            std::min(2.F, luminance(seen.light) + .4F * luminance(seen.color));
                        first += value, second += value * value;
                        if (s % 3 == 0 && seen.depth < 1e8F) in += seen.bounced, in_weight += 1;
                        n += seen.n;
                        if (s == 0 || seen.depth < p.depth[i]) {
                            if (s == 0) p.object[i] = seen.object, p.material[i] = seen.material;
                            p.depth[i] = seen.depth, p.place[i] = ray.o + ray.d * seen.depth;
                        }
                    }
                    p.color[i] = done / static_cast<float>(taken),
                    p.albedo[i] = color / static_cast<float>(taken), p.normal[i] = unit(n);
                    p.spec[i] = spec_sum / static_cast<float>(taken);
                    bounced[i] = in_weight > 0 ? in / in_weight : V{};
                }
        }
    });
    calm(bounced, p, p.place);
    parallel(height, [&](int y) {
        for (int x = 0; x < width; ++x) {
            const auto i = p.at(x, y);
            p.color[i] += p.albedo[i] * bounced[i] * scene.bounce_scale;
        }
    });
    return p;
}

Picture render_strips(const Scene &scene, const Tracer &tracer, const Camera &camera, int width,
                      int height, const RenderSettings &settings) {
    // Smoothing reads 14 pixels around each one: a block of 16 above and below
    // makes a strip the same as that part of the whole.
    constexpr int strip = 512, around = 16;
    Picture whole;
    whole.width = width, whole.height = height;
    whole.color.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    for (int top = 0; top < height; top += strip) {
        const int from = std::max(0, top - around), to = std::min(height, top + strip + around);
        auto part = settings;
        part.top = settings.top + from;
        if (settings.wanted)
            part.wanted = [&](int x, int y) { return settings.wanted(x, y + from / 16); };
        const auto picture = render(scene, tracer, camera, width, to - from, part);
        const auto rows = static_cast<std::size_t>(std::min(height, top + strip) - top);
        std::copy_n(picture.color.begin() + static_cast<std::ptrdiff_t>(picture.at(0, top - from)),
                    rows * static_cast<std::size_t>(width),
                    whole.color.begin() + static_cast<std::ptrdiff_t>(whole.at(0, top)));
    }
    return whole;
}

Rgb8 develop(const Scene &scene, const Picture &picture, float scale) {
    Rgb8 image{picture.width, picture.height, {}};
    image.rgb.resize(picture.color.size() * 3);
    // Glow: the bright parts, small and blurred.
    const int step = 4, bw = picture.width / step + 1, bh = picture.height / step + 1;
    std::vector<V> glow;
    if (scene.bloom > 0) {
        glow.assign(static_cast<std::size_t>(bw) * static_cast<std::size_t>(bh), {});
        const auto at = [&](int x, int y) {
            return static_cast<std::size_t>(y) * static_cast<std::size_t>(bw) +
                   static_cast<std::size_t>(x);
        };
        for (int y = 0; y < picture.height; ++y)
            for (int x = 0; x < picture.width; ++x) {
                const V c = picture.color[picture.at(x, y)] * scene.exposure;
                const float l = std::max({c.x, c.y, c.z});
                if (l > scene.bloom_from)
                    glow[at(x / step, y / step)] +=
                        c * ((l - scene.bloom_from) / l / static_cast<float>(step * step));
            }
        std::vector<V> other(glow.size());
        for (int radius : {static_cast<int>(3 * scale), static_cast<int>(3 * scale),
                           static_cast<int>(8 * scale), static_cast<int>(8 * scale)}) {
            const float part = 1.F / static_cast<float>(2 * radius + 1);
            parallel(bh, [&](int y) {
                V sum{};
                for (int x = -radius; x < bw; ++x) {
                    if (x + radius < bw) sum += glow[at(x + radius, y)];
                    if (x - radius - 1 >= 0) sum += -glow[at(x - radius - 1, y)];
                    if (x >= 0) other[at(x, y)] = sum * part;
                }
            });
            parallel(bw, [&](int x) {
                V sum{};
                for (int y = -radius; y < bh; ++y) {
                    if (y + radius < bh) sum += other[at(x, y + radius)];
                    if (y - radius - 1 >= 0) sum += -other[at(x, y - radius - 1)];
                    if (y >= 0) glow[at(x, y)] = sum * part;
                }
            });
        }
    }
    parallel(picture.height, [&](int y) {
        for (int x = 0; x < picture.width; ++x) {
            const auto i = picture.at(x, y);
            V c = picture.color[i] * scene.exposure;
            if (!glow.empty()) {
                const float gx = (static_cast<float>(x) + .5F) / step - .5F,
                            gy = (static_cast<float>(y) + .5F) / step - .5F;
                const int x0 = std::clamp(static_cast<int>(std::floor(gx)), 0, bw - 2),
                          y0 = std::clamp(static_cast<int>(std::floor(gy)), 0, bh - 2);
                const float u = clamp01(gx - static_cast<float>(x0)),
                            v = clamp01(gy - static_cast<float>(y0));
                const auto g = [&](int a, int b) {
                    return glow[static_cast<std::size_t>(y0 + b) * static_cast<std::size_t>(bw) +
                                static_cast<std::size_t>(x0 + a)];
                };
                c += mix(mix(g(0, 0), g(1, 0), u), mix(g(0, 1), g(1, 1), u), v) * scene.bloom;
            }
            // A soft shoulder above one half, straight below it.
            const auto curve = [](float v) {
                v = std::max(0.F, v);
                return v < .5F ? v : 1.F - .5F * std::exp(-(v - .5F) * 2.F);
            };
            const float l = luminance(c);
            c = V{l, l, l} + (c - V{l, l, l}) * scene.saturation;
            for (int k = 0; k < 3; ++k) {
                float v = std::pow(curve(k == 0 ? c.x : k == 1 ? c.y : c.z), 1.F / 2.2F);
                v = clamp01((v - .5F) * scene.contrast + .5F);
                image.rgb[i * 3 + static_cast<std::size_t>(k)] =
                    static_cast<std::uint8_t>(v * 255.F + .5F);
            }
        }
    });
    return image;
}

void write_ppm(const std::string &path, const Rgb8 &image) {
    std::FILE *file = std::fopen(path.c_str(), "wb");
    if (!file) throw std::runtime_error("cannot write " + path);
    std::fprintf(file, "P6\n%d %d\n255\n", image.width, image.height);
    std::fwrite(image.rgb.data(), 1, image.rgb.size(), file);
    std::fclose(file);
}

Rgb8 shrink(const Rgb8 &image, int width, int height) {
    Rgb8 result{width, height, {}};
    result.rgb.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const int x0 = x * image.width / width,
                      x1 = std::max(x0 + 1, (x + 1) * image.width / width);
            const int y0 = y * image.height / height,
                      y1 = std::max(y0 + 1, (y + 1) * image.height / height);
            std::array<float, 3> sum{};
            for (int v = y0; v < y1; ++v)
                for (int u = x0; u < x1; ++u)
                    for (std::size_t k = 0; k < 3; ++k)
                        sum[k] += std::pow(image.rgb[(static_cast<std::size_t>(v) *
                                                          static_cast<std::size_t>(image.width) +
                                                      static_cast<std::size_t>(u)) *
                                                         3 +
                                                     k] /
                                               255.F,
                                           2.2F);
            for (std::size_t k = 0; k < 3; ++k)
                result.rgb[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                            static_cast<std::size_t>(x)) *
                               3 +
                           k] =
                    static_cast<std::uint8_t>(
                        std::pow(sum[k] / static_cast<float>((x1 - x0) * (y1 - y0)), 1 / 2.2F) *
                            255.F +
                        .5F);
        }
    return result;
}

} // namespace studio
