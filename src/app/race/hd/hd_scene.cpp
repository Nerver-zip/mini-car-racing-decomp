// MCRE-02 proof of concept, see hd_scene.hpp. Experimental, not production code.
#include "hd_scene.hpp"
#include "hd_shaders.hpp"

#include "race/diagnostics.hpp"
#include "race/scene/drive.hpp"
#include "race/scene/projection.hpp"

#include "mcr/render/destruction_effect.hpp"
#include "mcr/render/gl_api.hpp"
#include "mcr/render/sample_grid.hpp"
#include "mcr/render/time_trial_hud.hpp"
#include "mcr/simulation/cpu_driver.hpp"
#include "mcr/simulation/fun_low_health_particle_position.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace mcr::app::race {
namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using Map = std::array<double, 2>; // absolute course raster position in game pixels

constexpr double k_world_height = 480.0;
constexpr double k_car_y = 230.0;
constexpr float k_car_half = 96.0F; // half side of the car buffer in game pixels
constexpr GLint k_filter_nearest = 0, k_filter_linear = 1, k_filter_mip = 3;

struct Vertex {
    float pos[2], uv[2], color[4], map[2], extra[2];
};
using Color = std::array<float, 4>;

struct Texture {
    GLuint id{};
    float x{}, y{}, w{}, h{}; // placement in game pixels
    int width{}, height{};
    int layer_hint{};
};

struct Pack {
    Pack(std::string pack_name, bool is_enhanced)
        : name(std::move(pack_name)), enhanced(is_enhanced) {}
    std::string name;
    bool enhanced{}, loaded{};
    std::vector<Texture> pages;
    std::map<std::string, Texture> textures;
    std::uint64_t bytes{};
    double load_ms{};
};

struct Look {
    char id{};
    std::string label;
    bool baseline{}, wide{}, native{}, enhanced{};
};

struct Skid {
    Map from, to;
    std::uint64_t born{};
    int life{};
    bool ground{};
};

GLuint compile(GLenum kind, const char *source) {
    const auto shader = glCreateShader(kind);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok{};
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048]{};
        glGetShaderInfoLog(shader, sizeof log, nullptr, log);
        throw std::runtime_error(std::string("HD shader: ") + log);
    }
    return shader;
}

std::string env(const char *name) {
    const char *value = std::getenv(name);
    return value ? value : "";
}

std::vector<std::uint64_t> ticks_from(const std::string &text) {
    std::vector<std::uint64_t> result;
    std::stringstream in(text);
    for (std::string part; std::getline(in, part, ',');)
        if (!part.empty()) result.push_back(std::stoull(part));
    std::sort(result.begin(), result.end());
    return result;
}

} // namespace

struct HdScene::Impl {
    DriveScene &drive;
    Viewer &viewer;
    std::vector<Look> looks;
    std::size_t look{}, other{};
    bool wipe{}, border{true}, autopilot{}, announce{true};
    float wipe_at{0.5F};
    int original_filter{2};
    std::vector<Pack> packs; // packs[0] is the original art
    std::map<std::string, Texture> part_textures; // explosion parts, always original
    Pack labels{"labels", false};
    std::size_t enhanced_pack{1};

    GLuint program{}, vao{}, vbo{}, white{};
    GLint u_view{}, u_mask_rect{}, u_mode{}, u_filter{}, u_layer{}, u_soft{}, u_border{};
    GLuint noise{}, minimap{}, baseline_texture{};
    float minimap_size{};
    Texture mask;
    std::vector<std::uint8_t> mask_codes; // CPU copy: bit 0 ground hidden, bit 1 all hidden
    struct Target {
        GLuint framebuffer{}, texture{}, renderbuffer{};
        int width{}, height{};
    };
    Target car_multi, car_single, small, capture;

    // `state` stays at the point of impact during an explosion, `running` does not.
    simulation::OriginalVehicleState state{}, running{};
    const simulation::OriginalSmokePool *smoke{};
    std::deque<Skid> skids;
    std::uint32_t skid_rng{0x2545F491U};
    std::uint64_t label_until{}, tick{};
    std::string label;

    std::optional<simulation::CpuDriver> driver;
    simulation::OpponentCourseNavigation navigation;

    // Evidence and measurement.
    std::vector<std::uint64_t> shots;
    fs::path evidence;
    std::string record_looks;
    std::map<char, std::FILE *> movies;
    std::uint64_t record_from{}, stop_at{};
    std::uint32_t steps{};
    bool bench{};
    Clock::time_point frame_start;
    std::map<std::string, std::vector<float>> frame_ms;
    bool shoot_now{};
    std::map<std::uint64_t, SDL_Keycode> scripted_keys;

    explicit Impl(DriveScene &scene) : drive(scene), viewer(scene.viewer) {}

    // ---- resources -------------------------------------------------------
    void setup() {
        if (!SDL_GL_ExtensionSupported("GL_ARB_texture_compression_bptc"))
            throw std::runtime_error("HD packs need BC7 texture support");
        program = glCreateProgram();
        const auto vs = compile(GL_VERTEX_SHADER, hd::vertex_shader);
        const auto fs_ = compile(GL_FRAGMENT_SHADER, hd::fragment_shader);
        glAttachShader(program, vs);
        glAttachShader(program, fs_);
        glLinkProgram(program);
        glDeleteShader(vs);
        glDeleteShader(fs_);
        GLint ok{};
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) throw std::runtime_error("HD program does not link");
        glUseProgram(program);
        const auto at = [&](const char *n) { return glGetUniformLocation(program, n); };
        u_view = at("uView"), u_mask_rect = at("uMaskRect"), u_mode = at("uMode");
        u_filter = at("uFilter"), u_layer = at("uLayer"), u_soft = at("uSoft");
        u_border = at("uBorder");
        glUniform1i(at("uTex"), 0);
        glUniform1i(at("uMask"), 1);
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        const auto attribute = [](GLuint index, GLint size, std::size_t offset) {
            glVertexAttribPointer(index, size, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                  reinterpret_cast<const void *>(offset));
            glEnableVertexAttribArray(index);
        };
        attribute(0, 2, offsetof(Vertex, pos));
        attribute(1, 2, offsetof(Vertex, uv));
        attribute(2, 4, offsetof(Vertex, color));
        attribute(3, 2, offsetof(Vertex, map));
        attribute(4, 2, offsetof(Vertex, extra));
        glBindVertexArray(0);

        const std::uint32_t pixel = 0xffffffffU;
        white = plain_texture(1, 1, GL_RGBA8, GL_RGBA, &pixel);
        noise = plain_texture(render::kNativeSmokeNoiseWidth, render::kNativeSmokeNoiseRows, GL_R8,
                              GL_RED, viewer.smoke_noise_table.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        if (const auto &assets = viewer.destruction_assets) {
            for (std::size_t i = 0; i < assets->static_material.textures.size(); ++i)
                part_textures["static/" + std::to_string(i)] =
                    material_texture(assets->static_material, i);
            for (std::size_t i = 0; i < assets->sphere_material.textures.size(); ++i)
                part_textures["sphere/" + std::to_string(i)] =
                    material_texture(assets->sphere_material, i);
        }
        if (const auto map =
                formats::decode_course_minimap_mask(viewer.course.payload.minimap_rle_bytes())) {
            std::vector<std::uint8_t> coverage;
            for (const auto c : map->pixels)
                coverage.push_back(static_cast<std::uint8_t>(c == 0U   ? 0U
                                                             : c >= 8U ? 255U
                                                                       : (8U - c) * 255U / 8U));
            minimap = plain_texture(static_cast<int>(map->width), static_cast<int>(map->height),
                                    GL_R8, GL_RED, coverage.data());
            minimap_size = static_cast<float>(map->width);
        }
    }

    GLuint plain_texture(int w, int h, GLenum internal, GLenum format, const void *pixels) {
        GLuint id{};
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(internal), w, h, 0, format,
                     GL_UNSIGNED_BYTE, pixels);
        for (const auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
            glTexParameteri(GL_TEXTURE_2D, axis, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        return id;
    }

    // Full-bright texture of a mesh material, like the exported car art.
    Texture material_texture(const render::DiagnosticMaterial &material, std::size_t index) {
        const auto &source = material.textures[index];
        std::vector<std::uint8_t> rgba;
        for (const auto sample : source.sample_bytes) {
            const auto entry = std::size_t{source.palette_base} + sample;
            const auto word = entry < material.raw_palette_words.size()
                                  ? material.raw_palette_words[entry]
                                  : 0U;
            for (const auto shift : {16U, 8U, 0U})
                rgba.push_back(static_cast<std::uint8_t>(word >> shift));
            rgba.push_back(255U);
        }
        rgba.resize(std::size_t{source.width} * source.height * 4U, 255U);
        const auto w = static_cast<int>(source.width), h = static_cast<int>(source.height);
        Texture t{plain_texture(w, h, GL_RGBA8, GL_RGBA, rgba.data()), 0, 0,
                  static_cast<float>(w), static_cast<float>(h), w, h};
        for (const auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
            glTexParameteri(GL_TEXTURE_2D, axis, GL_REPEAT);
        return t;
    }

    void load(Pack &pack) {
        if (pack.loaded) return;
        const auto start = Clock::now();
        const fs::path path = fs::path(env("MCR_HD_PACKS")) / (pack.name + ".pack");
        std::ifstream in(path, std::ios::binary);
        char magic[4]{};
        std::uint32_t count{};
        in.read(magic, 4).read(reinterpret_cast<char *>(&count), 4);
        if (!in || std::string(magic, 4) != "MHD1" || count > 4096U)
            throw std::runtime_error("not an HD pack: " + path.string());
        struct Entry {
            char name[32];
            std::uint32_t format, width, height, levels;
            float rect[4];
            std::uint64_t offset, size;
        };
        static_assert(sizeof(Entry) == 80U);
        std::vector<Entry> entries(count);
        in.read(reinterpret_cast<char *>(entries.data()),
                static_cast<std::streamsize>(count * sizeof(Entry)));
        std::vector<char> data;
        for (const auto &e : entries) {
            data.resize(e.size);
            in.seekg(static_cast<std::streamoff>(e.offset));
            in.read(data.data(), static_cast<std::streamsize>(e.size));
            if (!in) throw std::runtime_error("truncated HD pack: " + path.string());
            Texture t{0U, e.rect[0], e.rect[1], e.rect[2], e.rect[3], static_cast<int>(e.width),
                      static_cast<int>(e.height)};
            glGenTextures(1, &t.id);
            glBindTexture(GL_TEXTURE_2D, t.id);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            std::size_t at = 0;
            int w = t.width, h = t.height;
            for (std::uint32_t level = 0; level < e.levels; ++level) {
                const auto size =
                    e.format == 1U ? static_cast<std::size_t>((w + 3) / 4) * ((h + 3) / 4) * 16U
                                   : static_cast<std::size_t>(w) * h * 4U;
                if (at + size > data.size()) throw std::runtime_error("bad HD pack entry");
                if (e.format == 1U)
                    glCompressedTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(level),
                                           GL_COMPRESSED_RGBA_BPTC_UNORM, w, h, 0,
                                           static_cast<GLsizei>(size), data.data() + at);
                else
                    glTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(level), GL_RGBA8, w, h, 0,
                                 GL_RGBA, GL_UNSIGNED_BYTE, data.data() + at);
                at += size;
                w /= 2, h /= 2;
            }
            pack.bytes += at;
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(e.levels) - 1);
            const std::string name(e.name, strnlen(e.name, sizeof e.name));
            const bool car_art = name.starts_with("car/");
            for (const auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
                glTexParameteri(GL_TEXTURE_2D, axis, car_art ? GL_REPEAT : GL_CLAMP_TO_EDGE);
            if (car_art) // faces are seen at a slant
                glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, 8.0F);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                            e.levels > 1U ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            if (name.starts_with("map/"))
                pack.pages.push_back(t);
            else if (name == "mask") {
                mask = t;
                mask_codes.resize(data.size() / 4U);
                for (std::size_t i = 0; i < mask_codes.size(); ++i)
                    mask_codes[i] = static_cast<std::uint8_t>((data[i * 4U] ? 1 : 0) |
                                                              (data[i * 4U + 1U] ? 2 : 0));
            } else
                pack.textures[name] = t;
        }
        if (glGetError() != GL_NO_ERROR) throw std::runtime_error("HD pack upload failed");
        glFinish();
        pack.loaded = true;
        pack.load_ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        std::cout << "hd_pack=" << pack.name << " textures=" << count << " vram_mb="
                  << static_cast<double>(pack.bytes) / 1e6 << " load_ms=" << pack.load_ms
                  << std::endl;
    }

    void ensure(Target &t, int w, int h, int samples) {
        if (t.width == w && t.height == h) return;
        if (!t.framebuffer) glGenFramebuffers(1, &t.framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, t.framebuffer);
        if (samples > 1) {
            if (!t.renderbuffer) glGenRenderbuffers(1, &t.renderbuffer);
            glBindRenderbuffer(GL_RENDERBUFFER, t.renderbuffer);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, w, h);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                                      t.renderbuffer);
        } else {
            if (t.texture) glDeleteTextures(1, &t.texture);
            t.texture = plain_texture(w, h, GL_RGBA8, GL_RGBA, nullptr);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.texture,
                                   0);
        }
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("HD framebuffer is incomplete");
        t.width = w, t.height = h;
    }

    // ---- drawing helpers -------------------------------------------------
    // One view being drawn: map position of its left top corner and its size.
    struct View {
        Map camera{};
        double width{}, height{k_world_height};
        double scale{};
        bool hard{}; // the 640x480 presentation: whole pixels, one-bit masks
        const Pack *pack{};
        int filter{};
    } view;

    void draw(int mode, GLuint texture, std::span<const Vertex> vertices, int filter, int layer = 0,
              GLenum primitive = GL_TRIANGLES) {
        if (vertices.empty()) return;
        glUniform1i(u_mode, mode);
        glUniform1i(u_filter, filter);
        glUniform1i(u_layer, layer);
        glBindTexture(GL_TEXTURE_2D, texture);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size_bytes()),
                     vertices.data(), GL_STREAM_DRAW);
        glDrawArrays(primitive, 0, static_cast<GLsizei>(vertices.size()));
    }

    static Vertex corner(Map p, const Map &camera, float u, float v, Color c, float e0 = 0,
                         float e1 = 0) {
        return {{static_cast<float>(p[0] - camera[0]), static_cast<float>(p[1] - camera[1])},
                {u, v},
                {c[0], c[1], c[2], c[3]},
                {static_cast<float>(p[0]), static_cast<float>(p[1])},
                {e0, e1}};
    }

    static void quad(std::vector<Vertex> &out, const std::array<Vertex, 4> &c) {
        for (const auto i : {0U, 1U, 2U, 0U, 2U, 3U}) out.push_back(c[i]);
    }

    // Axis-aligned rectangle in map coordinates.
    std::vector<Vertex> rect(double x, double y, double w, double h, Color c = {1, 1, 1, 1},
                             std::array<float, 4> uv = {0, 0, 1, 1}) const {
        std::vector<Vertex> out;
        quad(out, {corner({x, y}, view.camera, uv[0], uv[1], c),
                   corner({x + w, y}, view.camera, uv[2], uv[1], c),
                   corner({x + w, y + h}, view.camera, uv[2], uv[3], c),
                   corner({x, y + h}, view.camera, uv[0], uv[3], c)});
        return out;
    }

    const Texture *art(const std::string &name) const {
        for (const auto *pack : {view.pack, &packs[0]})
            if (const auto it = pack->textures.find(name); it != pack->textures.end())
                return &it->second;
        return nullptr;
    }
    const Texture *part_art(const std::string &name) const {
        const auto it = part_textures.find(name);
        return it != part_textures.end() ? &it->second : art(name);
    }
    int filter_for(const std::string &name) const {
        return view.pack->enhanced && view.pack->textures.contains(name) ? k_filter_mip
               : view.pack->enhanced                                    ? 2
                                                                        : view.filter;
    }

    Map to_map(double x, double y, double z) const {
        const auto &m = drive.camera_matrix;
        const auto offsets = drive.course_camera_offsets();
        return {m[0] * x + m[1] * y + m[2] * z + m[3] - offsets[0],
                offsets[1] - (m[4] * x + m[5] * y + m[6] * z + m[7])};
    }
    // Sprites and marks land on whole pixels in the 640x480 presentation.
    Map settle(Map p) const {
        if (view.hard) return {std::floor(p[0] + 0.5), std::floor(p[1] + 0.5)};
        return p;
    }

    void sprite(const std::string &name, Map at, int layer) {
        const auto *t = art(name);
        if (!t) return;
        at = settle(at);
        draw(1, t->id, rect(at[0] + t->x, at[1] + t->y, t->w, t->h), filter_for(name), layer);
    }

    Map car_position() const {
        const auto anchor = render::original_race_camera_anchor(
            {state.pos_x, state.pos_y, state.pos_z},
            {state.forward_x, state.forward_y, state.forward_z}, drive.camera_center);
        if (!anchor) throw std::runtime_error("HD camera has no anchor");
        return to_map((*anchor)[0], (*anchor)[1], (*anchor)[2]);
    }

    // ---- world -----------------------------------------------------------
    void draw_course() {
        const auto &pack = *view.pack;
        constexpr float margin = 8.0F;
        for (const auto &t : pack.pages) {
            const double x = t.x + margin, y = t.y + margin;
            const double w = t.w - 2 * margin, h = t.h - 2 * margin;
            if (x >= view.camera[0] + view.width || y >= view.camera[1] + view.height ||
                x + w <= view.camera[0] || y + h <= view.camera[1])
                continue;
            draw(0, t.id,
                 rect(x, y, w, h, {1, 1, 1, 1},
                      {margin / t.w, margin / t.h, 1 - margin / t.w, 1 - margin / t.h}),
                 pack.enhanced ? k_filter_mip : view.filter);
        }
    }

    void draw_skids() {
        while (!skids.empty() && skids.front().born + 4200U < state.tick) skids.pop_front();
        std::array<std::vector<Vertex>, 2> marks;
        for (const auto &s : skids) {
            const auto left = static_cast<double>(s.life) - (static_cast<double>(state.tick) - static_cast<double>(s.born));
            if (left <= 0) continue;
            const Map a = settle(s.from), b = settle(s.to);
            const double x = (a[0] + b[0]) / 2 - view.camera[0];
            const double y = (a[1] + b[1]) / 2 - view.camera[1];
            if (x < -40 || y < -40 || x > view.width + 40 || y > view.height + 40) continue;
            double dx = b[0] - a[0], dy = b[1] - a[1];
            const double length = std::hypot(dx, dy);
            if (length < 1e-3 || length > 40) continue;
            dx /= length, dy /= length;
            // The original stamps 2x2 blocks: a line two pixels wide.
            const double half = 1.0, pad = view.hard ? 0.0 : 1.0 / view.scale;
            const auto alpha = static_cast<float>(std::min(1.0, left / 1200.0));
            const Color c{33 / 255.0F, 32 / 255.0F, 33 / 255.0F, alpha};
            const auto point = [&](double along, double across) {
                // Ends are not faded, so neighbouring segments join.
                const Map p{a[0] + dx * along - dy * across + (view.hard ? 1 : 0),
                            a[1] + dy * along + dx * across + (view.hard ? 1 : 0)};
                return corner(p, view.camera, 0.5F,
                              static_cast<float>((across + half) / (2 * half)), c);
            };
            quad(marks[s.ground ? 0 : 1],
                 {point(0, -half - pad), point(length, -half - pad), point(length, half + pad),
                  point(0, half + pad)});
        }
        draw(2, white, marks[0], 0, 1);
        draw(2, white, marks[1], 0, 2);
    }

    void draw_ground_effects() {
        const auto &hud = drive.hud;
        const auto &fire = drive.destruction.fireball_sprite;
        if (hud.explosion_age >= 0 && fire.active && viewer.sprites.fire_sprite_bank) {
            const auto frame = render::destruction_fireball_frame_index(
                hud.explosion_age, viewer.sprites.fire_sprite_bank->frames.size());
            if (frame) {
                const double lift = drive.destruction.active ? 0.0 : hud.explosion_age * 0.00015;
                auto at = to_map(fire.x, fire.y, fire.z + lift);
                if (drive.destruction.active) at[0] -= 9, at[1] += 3;
                sprite("fire24/" + std::to_string(*frame), at, fire.layer == 0 ? 1 : 2);
            }
        }
        for (const auto &spark : drive.visuals.collision_sparks) {
            if (state.tick < spark.tick) continue;
            const auto age = state.tick - spark.tick;
            sprite("spark/" + std::to_string(age < 5U ? 0U : 1U + (age - 5U) / 6U),
                   to_map(spark.position[0], spark.position[1], spark.position[2]), 0);
        }
        if (viewer.sprites.low_health_sprite_bank && running.low_health_emitter_history_size >= 24U)
            for (const auto &p : running.low_health.particles()) {
                if (!p.active || !p.velocity_known) continue;
                const auto at = simulation::original_low_health_particle_position(
                    p.age, 120,
                    static_cast<std::int32_t>(viewer.sprites.low_health_sprite_bank->frames.size()),
                    {}, p.velocity, running.low_health_emitter_history);
                if (at)
                    sprite("low_health/" + std::to_string(at->frame),
                           to_map(at->position[0], at->position[1], at->position[2]),
                           p.layer == 0U ? 1 : 2);
            }
        if (!hud.lamps) return;
        for (std::size_t g = 0; g < viewer.course.payload.gantry_light_count(); ++g) {
            const auto set = viewer.course.payload.gantry_light_set(g);
            if (!set) continue;
            const auto lamp = [&](const auto &p, const char *name) {
                sprite(name, to_map(p.x, p.y, p.z), 0);
            };
            if (hud.lamps & simulation::kLampRed) lamp(set->red, "lamp/0");
            if (hud.lamps & simulation::kLampYellow) lamp(set->yellow, "lamp/0");
            if (hud.lamps & simulation::kLampGreen) lamp(set->green, "lamp/1");
        }
    }

    void draw_smoke() {
        if (!smoke) return;
        for (std::size_t wheel = simulation::OriginalSmokePool::kEmitterCount; wheel-- > 0U;) {
            auto trail = smoke->wheel_trail_puffs(wheel);
            if (trail.size() > 12U) trail.resize(12U);
            if (trail.size() < 2U) continue;
            struct Side {
                Map left, right;
                float alpha, row;
            };
            std::vector<Side> sides;
            for (std::size_t i = 0; i < trail.size(); ++i) {
                const auto &p = trail[i];
                const double half = (24.0 - p.lifetime) / 24.0 *
                                    static_cast<double>(render::native_smoke_kind_scale(p.kind));
                const double ox = -p.dir_y * half, oy = p.dir_x * half;
                const bool end = i == 0U || i + 1U == trail.size();
                sides.push_back({to_map(p.x + ox, p.y + oy, p.z), to_map(p.x - ox, p.y - oy, p.z),
                                 end ? 0.0F : static_cast<float>(p.lifetime) / 24.0F,
                                 static_cast<float>(p.sequence) * 256.0F / 20.0F});
            }
            for (std::size_t i = 0; i + 1U < sides.size(); ++i) {
                const auto &a = sides[i], &b = sides[i + 1U];
                const auto rgb = render::native_smoke_kind_rgb565_components(trail[i].kind, false);
                const Color c{static_cast<float>(rgb[0] >> 11U) / 31.0F,
                              static_cast<float>(rgb[1] >> 5U) / 63.0F,
                              static_cast<float>(rgb[2]) / 31.0F, 1.0F};
                std::vector<Vertex> out;
                quad(out, {corner(a.left, view.camera, 1.0F, a.row, c, a.alpha),
                           corner(b.left, view.camera, 1.0F, b.row, c, b.alpha),
                           corner(b.right, view.camera, 31.0F, b.row, c, b.alpha),
                           corner(a.right, view.camera, 31.0F, a.row, c, a.alpha)});
                draw(3, noise, out, 1, trail[i].layer == 0U ? 1 : 2);
            }
        }
    }

    // ---- the car ---------------------------------------------------------
    struct CarFace {
        double z{};
        std::size_t order{};
        int texture{-1};
        std::vector<Vertex> triangles;
    };
    struct Car {
        Map at{};
        int layer{};
        std::vector<CarFace> faces;
        std::array<Map, 4> shadow{};
        bool has_shadow{}, occluded{};
    } car;

    // The original fixed-point projection is reused with its screen rows scaled
    // by 16, so faces, light and draw order stay original at 1/16 pixel.
    void project_car() {
        constexpr double fine = 16.0;
        car = {};
        car.at = car_position();
        car.layer = state.surface_material == 0 ? 1 : 2;
        const auto &vehicle = viewer.vehicle;
        const auto z_reference = vehicle.prepared_race_body_source->z_alignment_reference;
        const auto angles = render::original_race_body_angles(
            state.yaw, state.pitch, state.roll,
            simulation::original_vehicle_visual_drift_roll(state));
        auto matrix = captured_a1_main_matrix();
        for (std::size_t i = 0; i < 4U; ++i) matrix[i] *= 8.0F, matrix[4U + i] *= 16.0F;
        const auto result = render::project_native_race_vehicle_pose(
            vehicle.payload, *vehicle.mesh.native_wheels, matrix, z_reference, angles.heading,
            render::original_visual_wheel_angle(state.visual_steer_angle, 1.3F),
            render::original_visual_wheel_angle(state.wheel_spin, 2.0),
            captured_a1_face_orientation_matrix(), captured_a1_light, angles.pitch, angles.roll);
        const auto *pose = std::get_if<render::NativePickerProjection>(&result);
        if (!pose || !pose->reference_anchor.valid) return;
        const auto &anchor = pose->reference_anchor;
        const auto point = [&](std::uint32_t index) -> Map {
            const auto &v = pose->vertices.at(index);
            return {(static_cast<double>(v.x_16_16) - anchor.x_16_16) / 65536.0 / fine,
                    (static_cast<double>(v.y) - anchor.y) / fine};
        };
        std::size_t order = 0, open = 0, seen = 0;
        const auto add = [&](const auto &face, std::uint32_t base, int texture, Color flat) {
            const auto index = order++;
            if (index < pose->native_face_visibility.size() && !pose->native_face_visibility[index])
                return;
            CarFace out;
            out.order = index;
            out.texture = texture;
            const float light = index < pose->native_face_light_levels.size()
                                    ? pose->native_face_light_levels[index]
                                    : 31.0F;
            const auto *t = texture >= 0 ? art("car/" + std::to_string(texture)) : nullptr;
            std::array<Vertex, 4> corners{};
            Map middle{};
            for (std::size_t i = 0; i < face.corner_count; ++i) {
                const auto id = base + face.vertex_indices[i];
                const auto p = point(id);
                middle[0] += p[0] / face.corner_count, middle[1] += p[1] / face.corner_count;
                out.z += static_cast<double>(pose->vertices[id].z_16_16) / face.corner_count;
                const auto packed = face.packed_corner_words[i];
                const float u = static_cast<float>(std::bit_cast<std::int16_t>(
                                    static_cast<std::uint16_t>(packed & 0xffffU))) /
                                256.0F;
                const float v = static_cast<float>(std::bit_cast<std::int16_t>(
                                    static_cast<std::uint16_t>(packed >> 16U))) /
                                64.0F;
                corners[i] = {{static_cast<float>(p[0]), static_cast<float>(p[1])},
                              {t ? u / t->w : 0.0F, t ? v / t->h : 0.0F},
                              {flat[0], flat[1], flat[2], 1.0F},
                              {static_cast<float>(car.at[0] + p[0]),
                               static_cast<float>(car.at[1] + p[1])},
                              {light, t ? 1.0F : 0.0F}};
            }
            ++seen;
            open += code_at({car.at[0] + middle[0], car.at[1] + middle[1]}) & car.layer ? 0U : 1U;
            for (const auto i : {0U, 1U, 2U}) out.triangles.push_back(corners[i]);
            if (face.corner_count == 4U)
                for (const auto i : {0U, 2U, 3U}) out.triangles.push_back(corners[i]);
            car.faces.push_back(std::move(out));
        };
        for (const auto &face : vehicle.mesh.faces)
            add(face, 0U, render::native_face_uses_texture(face) ? face.texture_selector : -1,
                {face.raw_color_components[0] / 255.0F, face.raw_color_components[1] / 255.0F,
                 face.raw_color_components[2] / 255.0F, 1.0F});
        const auto wheels = static_cast<std::uint32_t>(vehicle.mesh.source_vertices.size());
        for (const auto &face : vehicle.mesh.native_wheels->faces)
            add(face, wheels,
                face.texture_selector < vehicle.material.textures.size() ? face.texture_selector
                                                                         : -1,
                face.texture_selector == 0xffU ? Color{0.018F, 0.019F, 0.020F, 1}
                                               : Color{0.105F, 0.108F, 0.112F, 1});
        std::sort(car.faces.begin(), car.faces.end(), [](const auto &a, const auto &b) {
            return a.z != b.z ? a.z < b.z : a.order > b.order;
        });
        car.occluded = seen > 0U && open == 0U;

        // Same routine for the ground shadow. Its sun shift is not part of the
        // matrix, so it is taken off before and added after the division.
        const auto pose_shadow = render::original_race_shadow_pose(
            state.pitch, state.target_pitch, state.roll, state.target_roll, state.pos_z,
            state.forward_z,
            drive.vehicle_parameters.model_contact_anchors
                ? drive.vehicle_parameters.model_contact_anchors->center_offset
                : 0.0F,
            state.ground_z);
        auto ground = captured_a1_main_matrix();
        for (std::size_t i = 0; i < 8U; ++i) ground[i] *= 16.0F;
        const auto shadow = render::project_native_race_ground_shadow(
            vehicle.payload, *vehicle.mesh.native_wheels, ground, z_reference, angles.heading,
            pose_shadow.pitch, pose_shadow.roll, pose_shadow.height_above_ground, 10000, 10000,
            20000, 20000);
        if (!shadow) return;
        const double lift = std::bit_cast<float>(vehicle.payload.header_words[4U]) +
                            vehicle.prepared_race_body_source->prepared_vertices.translation.z /
                                256.0;
        const double shift = 100.0 * (-lift * 0.1 - pose_shadow.height_above_ground);
        const double raw_x = (pose->bounds.x_origin + anchor.x_16_16 / 65536.0) / fine;
        const double raw_y = static_cast<double>(pose->bounds.y_origin + anchor.y) / fine;
        for (std::size_t i = 0; i < 4U; ++i) {
            const double x = shadow->polygon[i].x_16_16 / 65536.0 - 10000.0;
            const double y = static_cast<double>(shadow->polygon[i].y) - 10000.0;
            car.shadow[i] = {car.at[0] + (x - shift) / fine + shift - raw_x,
                             car.at[1] + (y + shift) / fine - shift - raw_y};
        }
        car.has_shadow = true;
    }

    int code_at(Map p) const {
        const auto x = static_cast<int>(std::floor(p[0] - mask.x));
        const auto y = static_cast<int>(std::floor(p[1] - mask.y));
        if (x < 0 || y < 0 || x >= mask.width || y >= mask.height) return 0;
        return mask_codes[static_cast<std::size_t>(y) * static_cast<std::size_t>(mask.width) +
                          static_cast<std::size_t>(x)];
    }

    void draw_shadow() {
        if (!car.has_shadow) return;
        // Grow the quad by a pixel so its smooth edge has room.
        const double grow = view.hard ? 0.0 : 1.0 / view.scale;
        const auto &s = car.shadow;
        const double wide = std::hypot(s[3][0] - s[0][0], s[3][1] - s[0][1]);
        const double tall = std::hypot(s[1][0] - s[0][0], s[1][1] - s[0][1]);
        if (wide < 1 || tall < 1) return;
        const double gu = grow / wide, gv = grow / tall;
        const auto at = [&](double u, double v) {
            const Map p{s[0][0] + (s[3][0] - s[0][0]) * u + (s[1][0] - s[0][0]) * v,
                        s[0][1] + (s[3][1] - s[0][1]) * u + (s[1][1] - s[0][1]) * v};
            return corner(p, view.camera, static_cast<float>(u), static_cast<float>(v),
                          {0, 0, 0, 0.5F}, 1.0F);
        };
        std::vector<Vertex> out;
        quad(out, {at(-gu, -gv), at(1 + gu, -gv), at(1 + gu, 1 + gv), at(-gu, 1 + gv)});
        draw(2, white, out, 0, car.layer);
    }

    // Painter's order into a separate buffer; occlusion is applied once when
    // the finished car goes onto the course.
    int open_buffer(double scale, bool smooth) {
        const int size = std::max(16, static_cast<int>(std::lround(2 * k_car_half * scale)));
        ensure(car_single, size, size, 1);
        if (smooth) ensure(car_multi, size, size, 4);
        glBindFramebuffer(GL_FRAMEBUFFER, (smooth ? car_multi : car_single).framebuffer);
        glDisable(GL_SCISSOR_TEST);
        glViewport(0, 0, size, size);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        glUniform4f(u_view, -k_car_half, -k_car_half, 2 * k_car_half, 2 * k_car_half);
        return size;
    }
    void close_buffer(int size, bool smooth) {
        if (!smooth) return;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, car_multi.framebuffer);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, car_single.framebuffer);
        glBlitFramebuffer(0, 0, size, size, 0, 0, size, size, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }

    void draw_car_buffer(double scale, bool smooth) {
        const int size = open_buffer(scale, smooth);
        std::vector<Vertex> run;
        int current = -2;
        const auto flush = [&] {
            const auto name = "car/" + std::to_string(current);
            const auto *t = current >= 0 ? art(name) : nullptr;
            const int filter = view.hard && !view.pack->enhanced ? k_filter_nearest
                                                                 : filter_for(name);
            draw(4, t ? t->id : white, run, filter);
            run.clear();
        };
        for (const auto &face : car.faces) {
            if (face.texture != current) flush(), current = face.texture;
            run.insert(run.end(), face.triangles.begin(), face.triangles.end());
        }
        flush();
        close_buffer(size, smooth);
    }

    // Puts the finished buffer onto the course.
    void place_buffer(Map at, int layer) {
        at = settle(at);
        draw(1, car_single.texture,
             rect(at[0] - k_car_half, at[1] - k_car_half, 2 * k_car_half, 2 * k_car_half,
                  {1, 1, 1, 1}, {0, 1, 1, 0}),
             k_filter_linear, layer);
    }

    void draw_arrow_buffer(double scale, bool smooth) {
        const auto &indicator = drive.hud.indicator;
        const auto body = render::original_race_body_angles(
            state.yaw, state.pitch, state.roll,
            simulation::original_vehicle_visual_drift_roll(state));
        const auto transform = render::compose_original_scene_transform(
            drive.camera_matrix, {static_cast<float>(body.heading) +
                                      render::kVehicleIndicatorQuarterTurn,
                                  static_cast<float>(body.pitch), static_cast<float>(body.roll)});
        const float a = static_cast<float>(indicator.alpha) / 255.0F;
        const auto &rgb = viewer.vehicle.mesh.minimap_rgb;
        const Color c{rgb[0] / 255.0F * a, rgb[1] / 255.0F * a, rgb[2] / 255.0F * a, a};
        std::array<Vertex, 7> p{};
        for (std::size_t i = 0; i < p.size(); ++i) {
            const auto &v = render::kVehicleIndicatorLocalVertices[i];
            const auto row = [&](std::size_t base) {
                return (transform[base] * v[0] + transform[base + 1U] * v[1] +
                        transform[base + 2U] * v[2]) / 256.0F;
            };
            p[i] = corner({row(0U), -row(4U)}, {}, 0, 0, c);
        }
        const std::array out{p[0], p[1], p[2], p[0], p[2], p[3], p[4], p[5], p[6]};
        const int size = open_buffer(scale, smooth);
        draw(7, white, out, 0);
        close_buffer(size, smooth);
    }

    // The wreck, after draw_destruction_debris: same matrices, light and draw
    // order, kept in floating point instead of whole raster rows.
    void draw_wreck(double scale, bool smooth, const std::function<void()> &output) {
        const auto &wreck = drive.destruction;
        if (!wreck.active || !viewer.destruction_geometry || !viewer.destruction_assets) return;
        const auto main_matrix = captured_a1_main_matrix();
        const auto facing_matrix = captured_a1_face_orientation_matrix();
        std::vector<const render::DestructionParticle *> pieces;
        for (const auto &p : wreck.particles)
            if (p.active && p.object_index >= 7U && p.object_index < 14U) pieces.push_back(&p);
        const auto depth = [&](const auto *p) {
            const auto &m = drive.camera_matrix;
            return p->x * m[4] + p->y * m[5] + p->z * m[6];
        };
        std::stable_sort(pieces.begin(), pieces.end(),
                         [&](const auto *a, const auto *b) { return depth(a) > depth(b); });
        for (const auto *piece : pieces) {
            const auto &mesh = (*viewer.destruction_geometry)[piece->object_index - 5U];
            const auto angles = render::destruction_record_angles(*piece);
            const auto base =
                render::destruction_object_base_view_matrix(main_matrix, piece->object_index);
            const auto m = render::destruction_mesh_instance_matrix(base, 1.0, angles);
            const auto o = render::destruction_mesh_instance_matrix(facing_matrix, 1.0, angles);
            std::array<std::int32_t, 12U> turn{};
            for (std::size_t i = 0; i < turn.size(); ++i)
                turn[i] = render::native_projection_coefficient_to_8_8(static_cast<float>(o[i]));
            const auto at = to_map(piece->x, piece->y, piece->z);
            const auto row = [&](const auto &v, std::size_t r) {
                return (m[r] * v[0] + m[r + 1U] * v[1] + m[r + 2U] * v[2]) / 256.0 + m[r + 3U];
            };
            const std::string kind = piece->object_index <= 9U   ? "static/"
                                     : piece->object_index == 10U ? "sphere/"
                                                                  : "car/";
            struct Side {
                double z{};
                int texture{};
                std::vector<Vertex> triangles;
            };
            std::vector<Side> sides;
            for (const auto &face : mesh.faces) {
                if (face.corner_count < 3U || face.corner_count > 4U) continue;
                const auto whole = [&](std::size_t i) {
                    const auto &v = mesh.vertices.at(face.vertex_indices[i]).position;
                    return std::array{static_cast<std::int32_t>(v[0]),
                                      static_cast<std::int32_t>(v[1]),
                                      static_cast<std::int32_t>(v[2])};
                };
                const auto normal =
                    render::destruction_mesh_face_normal(whole(0), whole(1), whole(2));
                const auto facing = std::int64_t{normal[0]} * turn[8] +
                                    std::int64_t{normal[1]} * turn[9] +
                                    std::int64_t{normal[2]} * turn[10];
                const bool two_sided = render::destruction_face_two_sided(face.backface_flags);
                if (facing < 0 && !two_sided) continue;
                const bool back =
                    render::destruction_face_backface_exception(facing, face.backface_flags);
                const float light =
                    render::native_face_light_level(normal, turn, captured_a1_light, two_sided);
                Side side;
                const bool textured =
                    render::destruction_face_uses_texture(face.texture_selector, back);
                const auto *t = textured ? part_art(kind + std::to_string(face.texture_selector))
                                         : nullptr;
                side.texture = t ? face.texture_selector : -1;
                std::array<Vertex, 4> c{};
                for (std::size_t i = 0; i < face.corner_count; ++i) {
                    const auto &v = mesh.vertices[face.vertex_indices[i]].position;
                    const double x = row(v, 0U) / render::kGoodSamples.horizontal;
                    const double y = -row(v, 4U) / render::kGoodSamples.vertical;
                    side.z += row(v, 8U) / face.corner_count;
                    const auto packed = face.packed_corner_words[i];
                    const auto part = [&](unsigned shift) {
                        return static_cast<float>(std::bit_cast<std::int16_t>(
                            static_cast<std::uint16_t>(packed >> shift & 0xffffU)));
                    };
                    c[i] = {{static_cast<float>(x), static_cast<float>(y)},
                            {t ? part(0U) / 256.0F / t->w : 0.0F,
                             t ? part(16U) / 64.0F / t->h : 0.0F},
                            {face.color[0] / 255.0F, face.color[1] / 255.0F,
                             face.color[2] / 255.0F, 1.0F},
                            {static_cast<float>(at[0] + x), static_cast<float>(at[1] + y)},
                            {light, t ? 1.0F : 0.0F}};
                }
                side.triangles = {c[0], c[1], c[2]};
                if (face.corner_count == 4U)
                    side.triangles.insert(side.triangles.end(), {c[0], c[2], c[3]});
                sides.push_back(std::move(side));
            }
            std::stable_sort(sides.begin(), sides.end(),
                             [](const auto &a, const auto &b) { return a.z < b.z; });
            const int size = open_buffer(scale, smooth);
            for (const auto &side : sides) {
                const auto name = kind + std::to_string(side.texture);
                const auto *t = side.texture >= 0 ? part_art(name) : nullptr;
                draw(4, t ? t->id : white, side.triangles,
                     view.hard && !view.pack->enhanced ? k_filter_nearest : filter_for(name));
            }
            close_buffer(size, smooth);
            output();
            place_buffer(at, piece->layer == 0U ? 1 : 2);
        }
    }

    // ---- HUD -------------------------------------------------------------
    // Positions are those of the 640x480 frame; the right block follows the
    // right edge of a wide view and the banners stay centred.
    void draw_hud() {
        const auto &hud = drive.hud;
        const auto camera = view.camera;
        view.camera = {};
        const double shift = view.width - 640.0;
        constexpr Color white_ink{1, 1, 1, 1}, red_ink{1, 0, 0, 1};
        const auto glyph = [&](std::size_t id, double x, double y, Color c) {
            const auto name = "hud/" + std::to_string(id);
            const auto *t = art(name);
            if (t) draw(1, t->id, rect(x + t->x, y + t->y, t->w, t->h, c), filter_for(name));
        };
        const auto timer = [&](double x, double y, int centis) {
            centis = std::max(centis, 0);
            const std::array digits{centis / 60000,       centis / 6000 % 10, centis / 1000 % 6,
                                    centis / 100 % 10,    centis / 10 % 10,   centis % 10};
            for (std::size_t i = 0; i < digits.size(); ++i) {
                glyph(208U + static_cast<std::size_t>(digits[i]), x, y, white_ink);
                x += 13;
                if (i == 1U || i == 3U) glyph(223U, x, y + 3, white_ink), x += 8;
            }
        };
        if (hud.active) {
            glyph(218U, 9, 0, white_ink);
            glyph(198U + static_cast<std::size_t>(((hud.lap % 10) + 10) % 10), 40, 0, white_ink);
            if (minimap) {
                draw(5, minimap, rect(0, -1, minimap_size, minimap_size),
                     view.pack->enhanced && !view.hard ? k_filter_mip : view.filter);
                if (!hud.display_destroyed) {
                    const double scale = viewer.course.payload.minimap_world_scale();
                    const double c = 0.70710678118654752;
                    const double x = (state.pos_x * c + state.pos_y * c) * scale + 77.5;
                    const double y = (state.pos_x * c - state.pos_y * c) * scale + 77.5;
                    const auto &rgb = viewer.vehicle.mesh.minimap_rgb;
                    draw(6, white,
                         rect(x - 2.5, y - 2.5, 5, 5,
                              {rgb[0] / 255.0F, rgb[1] / 255.0F, rgb[2] / 255.0F, 1},
                              {-1, -1, 1, 1}),
                         0);
                }
            }
            glyph(242U, 480 + shift, 19, white_ink);
            timer(500 + shift, 20, viewer.record_centis);
            timer(500 + shift, 40, hud.time_centis);
            if (hud.false_start_banner_visible)
                glyph(240U, 256 + shift / 2, 40, red_ink);
            else if (hud.wrong_way_banner_visible) {
                if (const auto *t = art("hud/235"))
                    glyph(235U, (view.width - t->w - 2 * t->x) / 2, 40, red_ink);
            }
            // The strip keeps its ends and stretches its plain right part.
            if (const auto *t = art("hud/227_strip")) {
                const int filter = filter_for("hud/227_strip");
                const auto part = [&](double from, double to, float u0, float u1) {
                    draw(1, t->id, rect(from, 460, to - from, 20, white_ink,
                                        {u0 / 640, 0, u1 / 640, 1}), filter);
                };
                part(0, 230, 0, 230);
                part(230, view.width - 10, 230, 630);
                part(view.width - 10, view.width, 630, 640);
            }
            const int health = std::min(hud.health, static_cast<int>(state.current_health));
            const auto name =
                "hud/228_health_" + std::to_string(render::hud_health_level(health, hud.max_health));
            if (const auto *t = art(name))
                draw(1, t->id, rect(161, 462, t->w, t->h), filter_for(name));
        }
        view.camera = camera;
    }

    // ---- one picture -----------------------------------------------------
    void begin_drawing() {
        glUseProgram(program);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE); // the diagnostic mesh view leaves it on
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, mask.id);
        glActiveTexture(GL_TEXTURE0);
        glUniform4f(u_mask_rect, mask.x, mask.y, mask.w, mask.h);
        glUniform1i(u_border, border ? 1 : 0);
    }

    void end_drawing() {
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glBindVertexArray(0);
        glUseProgram(0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glClearColor(0.055F, 0.070F, 0.090F, 1.0F);
    }

    // Draws `what` into a width x height framebuffer, limited to [x0, x1).
    void picture(const Look &what, GLuint framebuffer, int width, int height, int x0, int x1) {
        const auto clear = [&] {
            glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
            glEnable(GL_SCISSOR_TEST);
            glScissor(x0, 0, x1 - x0, height);
            glViewport(0, 0, width, height);
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
        };
        const auto fitted = render::place_picture({640, 480}, {width, height}, render::ScalePolicy::fit);
        const auto enlarge = [&](GLuint texture, bool top_down) {
            clear();
            glViewport(fitted.x, fitted.y, fitted.width, fitted.height);
            glUniform4f(u_view, 0, 0, 1, 1);
            view.camera = {};
            const auto uv = top_down ? std::array<float, 4>{0, 0, 1, 1}
                                     : std::array<float, 4>{0, 1, 1, 0};
            draw(1, texture, rect(0, 0, 1, 1, {1, 1, 1, 1}, uv), k_filter_nearest);
        };
        if (what.baseline) {
            int w{}, h{};
            const auto pixels = viewer.renderer.read_picture_rgba(w, h);
            begin_drawing();
            if (baseline_texture) glDeleteTextures(1, &baseline_texture);
            baseline_texture = plain_texture(w, h, GL_RGBA8, GL_RGBA, pixels.data());
            enlarge(baseline_texture, true);
            return;
        }
        auto &pack = packs[what.enhanced ? enhanced_pack : 0U];
        load(pack);
        begin_drawing();
        view = {};
        view.pack = &pack;
        view.hard = !what.native;
        view.filter = view.hard ? k_filter_nearest : original_filter;
        view.width = 640.0;
        if (what.wide)
            view.width = std::clamp(k_world_height * width / height, 640.0, 1140.0);
        view.scale = view.hard ? 1.0 : what.wide ? width / view.width : fitted.width / 640.0;
        auto focus = car.at;
        if (view.hard) focus = settle(focus);
        view.camera = {focus[0] - view.width / 2, focus[1] - k_car_y};
        glUniform1f(u_soft, view.hard ? 0.0F
                                      : static_cast<float>(std::clamp(0.36 / view.scale, 0.04, 0.3)));
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        const bool alive = drive.hud.explosion_age < 0;
        const double fine = view.hard ? 1.0 : view.scale * 2.0;
        if (alive) draw_car_buffer(fine, !view.hard);
        if (view.hard) {
            ensure(small, 640, 480, 1);
        } else
            clear();
        const auto output = [&] {
            if (view.hard) {
                glBindFramebuffer(GL_FRAMEBUFFER, small.framebuffer);
                glDisable(GL_SCISSOR_TEST);
                glViewport(0, 0, 640, 480);
            } else {
                glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
                glEnable(GL_SCISSOR_TEST);
                if (what.wide) {
                    glViewport(0, 0, width, height);
                } else {
                    glViewport(fitted.x, fitted.y, fitted.width, fitted.height);
                    const int left = std::max(x0, fitted.x);
                    const int right = std::min(x1, fitted.x + fitted.width);
                    glScissor(left, 0, std::max(0, right - left), height);
                }
            }
            glUniform4f(u_view, 0, 0, static_cast<float>(view.width),
                        static_cast<float>(k_world_height));
        };
        output();
        draw_course();
        draw_skids();
        if (!alive) draw_wreck(fine, !view.hard, output);
        draw_ground_effects();
        if (alive) {
            draw_shadow();
            draw_smoke();
            place_buffer(car.at, car.layer);
            if (drive.hud.indicator.alpha > 0) {
                draw_arrow_buffer(fine, !view.hard);
                output();
                place_buffer(car.at, 0);
            }
        } else {
            draw_smoke();
        }
        draw_hud();
        if (view.hard) enlarge(small.texture, false);
    }

    void draw_label(const std::string &name, double x, double anchor, int width, int height) {
        const auto it = labels.textures.find(("label/" + name).substr(0, 31));
        if (it == labels.textures.end()) return;
        glDisable(GL_SCISSOR_TEST);
        glViewport(0, 0, width, height);
        glUniform4f(u_view, 0, 0, 1920, static_cast<float>(1920.0 * height / width));
        view.camera = {};
        const auto &t = it->second;
        draw(1, t.id, rect(x - t.w * anchor, 64, t.w, t.h), k_filter_linear);
    }

    // ---- frame -----------------------------------------------------------
    std::vector<std::uint8_t> read(const Look &what, int width, int height) {
        ensure(capture, width, height, 1);
        picture(what, capture.framebuffer, width, height, 0, width);
        glBindFramebuffer(GL_FRAMEBUFFER, capture.framebuffer);
        return read_bound(GL_COLOR_ATTACHMENT0, width, height);
    }

    static std::vector<std::uint8_t> read_bound(GLenum buffer, int width, int height) {
        std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) *
                                         static_cast<std::size_t>(height) * 4U);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadBuffer(buffer);
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        return pixels;
    }

    void write_picture(const std::string &name, std::vector<std::uint8_t> pixels, int width,
                       int height) const {
        const auto row = static_cast<std::ptrdiff_t>(width) * 4;
        for (int y = 0; y < height / 2; ++y)
            std::swap_ranges(pixels.begin() + y * row, pixels.begin() + (y + 1) * row,
                             pixels.begin() + (height - 1 - y) * row);
        write_ppm(evidence / ("tick" + std::to_string(tick) + "_" + name + ".ppm"), width, height,
                  pixels);
    }
    void write_bound(const std::string &name, GLenum buffer, int width, int height) const {
        write_picture(name, read_bound(buffer, width, height), width, height);
    }

    void write_shots(int width, int height) {
        fs::create_directories(evidence);
        for (const auto &l : looks)
            write_picture(std::string(1, l.id), read(l, width, height), width, height);
        std::cout << "hd_shot=tick=" << tick << " folder=" << evidence.string() << std::endl;
    }

    void record(int width, int height) {
#ifndef _WIN32
        fs::create_directories(evidence);
        std::ofstream(evidence / "camera.csv", std::ios::app)
            << std::setprecision(10) << tick << ',' << car.at[0] << ',' << car.at[1] << '\n';
        for (const auto &l : looks) {
            if (record_looks.find(l.id) == std::string::npos) continue;
            auto &movie = movies[l.id];
            if (!movie) {
                std::ostringstream command;
                command << "ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s " << width << 'x'
                        << height << " -r " << 120U / std::max(1U, steps)
                        << " -i - -vf vflip -c:v libx264 -preset veryfast -crf 12 -pix_fmt yuv420p '"
                        << (evidence / (std::string("movie_") + l.id + ".mp4")).string() << "'";
                movie = popen(command.str().c_str(), "w");
                if (!movie) throw std::runtime_error("cannot start ffmpeg");
            }
            const auto pixels = read(l, width, height);
            if (std::fwrite(pixels.data(), 1, pixels.size(), movie) != pixels.size())
                throw std::runtime_error("recording stopped");
        }
#endif
    }

    [[nodiscard]] bool captures_all() const noexcept {
        return shoot_now || (!shots.empty() && tick + 8U >= shots.front()) ||
               (!record_looks.empty() && tick + 8U >= record_from);
    }

    void say(std::string text) {
        label = std::move(text);
        label_until = tick + 300U;
        std::cout << "hd_view=" << label << std::endl;
    }

    void finish() {
        for (auto &[id, movie] : movies)
#ifndef _WIN32
            if (movie) pclose(movie);
#else
            (void)id, (void)movie;
#endif
        movies.clear();
        for (auto &[name, times] : frame_ms) {
            if (times.size() < 10U) continue;
            std::sort(times.begin(), times.end());
            double sum = 0;
            for (const auto t : times) sum += t;
            const auto at = [&](double q) {
                return times[static_cast<std::size_t>(q * static_cast<double>(times.size() - 1U))];
            };
            std::cout << "hd_bench=" << name << " frames=" << times.size()
                      << " mean_ms=" << sum / static_cast<double>(times.size())
                      << " median_ms=" << at(0.5) << " p99_ms=" << at(0.99)
                      << " max_ms=" << times.back() << '\n';
        }
        frame_ms.clear();
    }
};

HdScene::HdScene(std::unique_ptr<Impl> value) : impl(std::move(value)) {}
HdScene::~HdScene() { impl->finish(); }

std::unique_ptr<HdScene> HdScene::create(DriveScene &drive) {
    const auto folder = env("MCR_HD_PACKS");
    if (folder.empty() || !drive.viewer.options.time_trial || drive.viewer.options.frontend_session)
        return nullptr;
    auto impl = std::make_unique<Impl>(drive);
    auto &s = *impl;
    s.packs.emplace_back("original", false);
    for (const auto *name : {"mix", "clean", "natural", "photo", "mix2x", "mix3x"})
        if (fs::exists(fs::path(folder) / (std::string(name) + ".pack")))
            s.packs.emplace_back(name, true);
    if (s.packs.size() < 2U) throw std::runtime_error("no enhanced pack in " + folder);
    s.looks = {{'A', "A Baseline", true, false, false, false},
               {'B', "B Full HD", false, true, true, false},
               {'C', "C Enhanced textures", false, false, false, true},
               {'D', "D Full enhanced", false, true, true, true},
               {'E', "E 4 to 3 native enhanced", false, false, true, true},
               // No key: the new renderer in the original format, to measure it against A.
               {'F', "F Check", false, false, false, false}};
    if (const auto wanted = env("MCR_HD_PACK"); !wanted.empty())
        for (std::size_t i = 1; i < s.packs.size(); ++i)
            if (s.packs[i].name == wanted) s.enhanced_pack = i;
    const auto mode = env("MCR_HD_MODE");
    for (std::size_t i = 0; i < s.looks.size(); ++i)
        if (!mode.empty() ? s.looks[i].id == mode[0] : s.looks[i].id == 'D') s.look = i;
    s.autopilot = !env("MCR_HD_AUTOPILOT").empty();
    s.announce = env("MCR_HD_NO_LABEL").empty();
    if (const auto f = env("MCR_HD_FILTER"); !f.empty()) s.original_filter = std::stoi(f);
    s.border = env("MCR_HD_BORDER") != "0";
    s.bench = !env("MCR_HD_BENCH").empty();
    s.shots = ticks_from(env("MCR_HD_SHOTS"));
    s.evidence = env("MCR_HD_OUT").empty() ? "build/mcre-02/shots" : env("MCR_HD_OUT");
    s.record_looks = env("MCR_HD_RECORD");
    if (const auto v = env("MCR_HD_RECORD_FROM"); !v.empty()) s.record_from = std::stoull(v);
    if (const auto v = env("MCR_HD_STOP"); !v.empty()) s.stop_at = std::stoull(v);
    if (const auto v = env("MCR_HD_STEPS"); !v.empty())
        s.steps = static_cast<std::uint32_t>(std::stoul(v));
    std::stringstream keys(env("MCR_HD_KEYS")); // "tick:F9,tick:Tab", goes through the event queue
    for (std::string part; std::getline(keys, part, ',');)
        if (const auto colon = part.find(':'); colon != std::string::npos)
            s.scripted_keys[std::stoull(part)] = SDL_GetKeyFromName(part.c_str() + colon + 1U);
    if (!env("MCR_HD_FULLSCREEN").empty())
        (void)SDL_SetWindowFullscreen(drive.viewer.renderer.window(), true);
    s.setup();
    s.load(s.packs[0]);
    if (!s.mask.id) throw std::runtime_error("original.pack has no visibility mask");
    s.load(s.packs[s.enhanced_pack]);
    if (fs::exists(fs::path(folder) / "labels.pack")) s.load(s.labels);
    s.end_drawing();
    if (s.bench) (void)SDL_GL_SetSwapInterval(0);
    s.say(s.looks[s.look].label);
    std::cout << "hd_keys=F1..F5 modes; Tab last two modes; F6 pack; F7 original filter; F8 border; "
                 "F9 wipe; F10/F11 move wipe; F12 screenshots; F fullscreen; P autopilot\n";
    return std::unique_ptr<HdScene>(new HdScene(std::move(impl)));
}

std::uint32_t HdScene::steps_per_frame() const noexcept { return impl->steps; }

bool HdScene::key(SDL_Keycode key) {
    auto &s = *impl;
    const auto select = [&](std::size_t i) {
        if (i != s.look) s.other = std::exchange(s.look, i);
        s.say(s.looks[i].label);
    };
    if (key >= SDLK_F1 && key <= SDLK_F5) {
        select(static_cast<std::size_t>(key - SDLK_F1));
    } else if (key == SDLK_TAB) {
        select(s.other);
    } else if (key == SDLK_F6) {
        s.enhanced_pack = s.enhanced_pack % (s.packs.size() - 1U) + 1U;
        s.say("pack " + s.packs[s.enhanced_pack].name);
    } else if (key == SDLK_F7) {
        s.original_filter = (s.original_filter + 1) % 3;
        constexpr std::array names{"filter nearest", "filter bilinear", "filter bicubic"};
        s.say(names[static_cast<std::size_t>(s.original_filter)]);
    } else if (key == SDLK_F8) {
        s.border = !s.border;
        s.say(s.border ? "border continued" : "border original black");
    } else if (key == SDLK_F9) {
        s.wipe = !s.wipe;
        s.wipe_at = 0.5F;
        s.label_until = s.tick + 300U;
    } else if (key == SDLK_F10 || key == SDLK_F11) {
        s.wipe_at = std::clamp(s.wipe_at + (key == SDLK_F10 ? -0.05F : 0.05F), 0.0F, 1.0F);
    } else if (key == SDLK_F12) {
        s.shoot_now = true;
    } else if (key == SDLK_F) {
        auto *window = s.viewer.renderer.window();
        (void)SDL_SetWindowFullscreen(window,
                                      !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
    } else if (key == SDLK_P) {
        s.autopilot = !s.autopilot;
        s.say(s.autopilot ? "autopilot on" : "autopilot off");
    } else {
        return false;
    }
    return true;
}

void HdScene::drive_input(simulation::OriginalVehicleInput &input,
                          const simulation::OriginalVehicleState &state,
                          const simulation::TimeTrialSession *trial) {
    auto &s = *impl;
    if (!s.autopilot || !trial) return;
    if (env("MCR_HD_AUTOPILOT") == "crash") { // shows damage, smoke and the explosion
        input = {};
        const bool back = state.tick > 900U && state.tick % 600U < 200U;
        input.throttle = !trial->green() ? 0.0F : back ? -1.0F : 1.0F;
        return;
    }
    if (!s.driver) {
        const auto profile =
            simulation::original_cpu_parameters(0U, simulation::CpuDifficulty::hard);
        if (!profile) return;
        s.navigation = simulation::build_opponent_course_navigation(s.viewer.course.payload,
                                                                    s.drive.collision_world);
        s.driver.emplace(*profile, s.drive.vehicle_parameters);
    }
    const auto &d = trial->driver();
    auto seen = simulation::cpu_observation(state, s.drive.vehicle_parameters, d.last_segment,
                                            d.checkpoint_progress, trial->green());
    seen.tactics.course_field_3f68 = trial->config().route_length;
    seen.tactics.course_route_count_3f50 = static_cast<std::int32_t>(s.navigation.links.size());
    seen.tactics.course_route_records_3e98 = s.navigation.route_records;
    seen.tactics.vehicle_field_acc = d.route_remaining;
    const std::array self{simulation::cpu_vehicle(state, s.drive.vehicle_parameters)};
    input = s.driver->decide(state.tick % 4U == 0U, seen, self, 0U, s.navigation);
    // A start before green is a false start in Time Trial; wait on the line.
    if (!trial->green()) input = {};
}

void HdScene::add_skid(const simulation::SkidMarkSegment &g) {
    auto &s = *impl;
    s.skid_rng = s.skid_rng * 1664525U + 1013904223U;
    s.skids.push_back({s.to_map(g.x0, g.y0, g.z0), s.to_map(g.x1, g.y1, g.z1), g.created_tick,
                       3600 + static_cast<int>((s.skid_rng >> 8U) % 600U),
                       g.surface_material == 0});
}

void HdScene::clear() {
    impl->skids.clear();
    impl->driver.reset();
}

bool HdScene::needs_baseline() const noexcept {
    const auto &s = *impl;
    return s.looks[s.look].baseline || (s.wipe && s.looks[s.other].baseline) || s.captures_all();
}

void HdScene::begin_frame() { impl->frame_start = Clock::now(); }

void HdScene::update(const simulation::OriginalVehicleState &stepped,
                     const simulation::OriginalVehicleState &active,
                     const simulation::OriginalSmokePool &smoke) {
    auto &s = *impl;
    s.state = active;
    s.running = stepped;
    s.smoke = &smoke;
}

void HdScene::render(std::uint64_t tick) {
    auto &s = *impl;
    s.tick = tick;
    auto *window = s.viewer.renderer.window();
    int width{}, height{};
    if (!SDL_GetWindowSizeInPixels(window, &width, &height) || width <= 0 || height <= 0) return;
    const auto &current = s.looks[s.look];
    const bool plain_baseline = current.baseline && !s.wipe;
    const bool captures = s.captures_all();
    if (!plain_baseline || captures) {
        s.view.pack = &s.packs[current.enhanced ? s.enhanced_pack : 0U];
        s.project_car();
        // The original arrow appears once no part of the car is visible.
        if (!needs_baseline()) s.drive.hud.indicator.hidden = s.car.occluded;
    }
    if (!s.record_looks.empty() && tick >= s.record_from) s.record(width, height);
    const bool shot = (!s.shots.empty() && tick >= s.shots.front()) || s.shoot_now;
    if (shot) {
        s.write_shots(width, height);
        if (!s.shoot_now) s.shots.erase(s.shots.begin());
        s.shoot_now = false;
    }
    if (plain_baseline && s.tick >= s.label_until) {
        s.end_drawing();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (s.bench) glFinish();
        s.viewer.renderer.present();
    } else {
        int split = 0;
        if (s.wipe) {
            split = static_cast<int>(s.wipe_at * static_cast<float>(width));
            s.picture(s.looks[s.other], 0U, width, height, 0, split);
        }
        s.picture(current, 0U, width, height, split, width);
        if (s.wipe) {
            glDisable(GL_SCISSOR_TEST);
            glViewport(0, 0, width, height);
            glUniform4f(s.u_view, 0, 0, static_cast<float>(width), static_cast<float>(height));
            s.view.camera = {};
            s.draw(7, s.white, s.rect(split - 1, 0, 2, height), 0);
        }
        if (s.announce && s.tick < s.label_until) {
            if (s.wipe) {
                s.draw_label(s.looks[s.other].label, 1920.0 * s.wipe_at - 24, 1.0, width, height);
                s.draw_label(current.label, 1920.0 * s.wipe_at + 24, 0.0, width, height);
            } else
                s.draw_label(s.label, 960, 0.5, width, height);
        }
        s.end_drawing();
        if (shot) { // exactly what the player sees, with labels and wipe
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            s.write_bound("screen", GL_BACK, width, height);
        }
        if (s.bench) glFinish();
        SDL_GL_SwapWindow(window);
    }
    if (s.bench && !captures && tick > 240U && tick >= s.label_until) {
        auto name = std::string(1, current.id) + (s.wipe ? "+wipe" : "");
        s.frame_ms[name].push_back(
            std::chrono::duration<float, std::milli>(Clock::now() - s.frame_start).count());
    }
    while (!s.scripted_keys.empty() && s.scripted_keys.begin()->first <= tick) {
        SDL_Event press{};
        press.type = SDL_EVENT_KEY_DOWN;
        press.key.windowID = SDL_GetWindowID(window);
        press.key.key = s.scripted_keys.begin()->second;
        press.key.scancode = SDL_GetScancodeFromKey(press.key.key, nullptr);
        press.key.down = true;
        SDL_PushEvent(&press);
        press.type = SDL_EVENT_KEY_UP;
        press.key.down = false;
        SDL_PushEvent(&press);
        s.scripted_keys.erase(s.scripted_keys.begin());
    }
    if (s.stop_at && tick >= s.stop_at) {
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
    }
}

} // namespace mcr::app::race
