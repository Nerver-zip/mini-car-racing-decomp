#include "mcr/hd/lighting.hpp"

#include "mcr/hd/jpeg.hpp"
#include "mcr/platform/files.hpp"

#include "nlohmann/json.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace mcr::hd {
namespace {

using Json = nlohmann::ordered_json;

constexpr std::uint64_t kMaxLightingJsonBytes = 4U << 20U;
constexpr std::uint64_t kMaxGbufBytes = 64U << 20U;
constexpr std::array<char, 8> kGbufMagic{'M', 'C', 'R', 'G', 'B', 'U', 'F', '1'};
constexpr double kDegToRad = std::numbers::pi / 180.0;
// Visual model-to-world scale verified against captured_a1_main_matrix vs original_race_camera_matrix.
constexpr float kVisualModelToWorld = 1.0F / 4096.0F;

[[nodiscard]] bool finite_vec3(const std::array<float, 3> &v) noexcept {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

[[nodiscard]] std::array<float, 3> normalize3(std::array<float, 3> v,
                                              std::array<float, 3> fallback = {0.0F, 0.0F,
                                                                               1.0F}) noexcept {
    const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (!std::isfinite(len) || len <= 1e-6F) return fallback;
    return {v[0] / len, v[1] / len, v[2] / len};
}

[[nodiscard]] std::array<float, 3> read_vec3(const Json &j, const char *name) {
    if (!j.is_array() || j.size() != 3U)
        throw std::runtime_error(std::string(name) + " must be a 3-element array");
    std::array<float, 3> v{j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>()};
    if (!finite_vec3(v)) throw std::runtime_error(std::string(name) + " must be finite");
    return v;
}

[[nodiscard]] std::array<float, 3> read_color3(const Json &j, const char *name) {
    const auto v = read_vec3(j, name);
    for (float c : v)
        if (c < 0.0F || c > 100.0F)
            throw std::runtime_error(std::string(name) + " channel out of range");
    return v;
}

[[nodiscard]] float read_finite(const Json &j, const char *name, float min_v, float max_v) {
    const float v = j.get<float>();
    if (!std::isfinite(v) || v < min_v || v > max_v)
        throw std::runtime_error(std::string(name) + " out of range");
    return v;
}

template <typename T>
void append_le(std::vector<std::byte> &out, T value) {
    const auto bytes = std::bit_cast<std::array<std::byte, sizeof(T)>>(value);
    out.insert(out.end(), bytes.begin(), bytes.end());
}

template <typename T>
T read_le(std::span<const std::byte> data, std::size_t &offset) {
    if (offset + sizeof(T) > data.size())
        throw std::runtime_error("surface gbuffer is truncated");
    std::array<std::byte, sizeof(T)> raw{};
    std::copy_n(data.begin() + static_cast<std::ptrdiff_t>(offset), sizeof(T), raw.begin());
    offset += sizeof(T);
    return std::bit_cast<T>(raw);
}

// Simple byte-wise PackBits-style RLE over 4-byte pixels for compact lossless geometry planes.
std::vector<std::byte> rle_encode_u32(std::span<const std::uint8_t> rgba) {
    const std::size_t count = rgba.size() / 4U;
    std::vector<std::byte> out;
    out.reserve(rgba.size() / 2U);
    const auto pixel = [&](std::size_t i) -> std::uint32_t {
        std::uint32_t v{};
        std::memcpy(&v, rgba.data() + i * 4U, 4U);
        return v;
    };
    std::size_t i = 0;
    while (i < count) {
        std::size_t run = 1;
        const auto first = pixel(i);
        while (i + run < count && run < 128U && pixel(i + run) == first) ++run;
        if (run >= 3U) {
            out.push_back(static_cast<std::byte>(0x80U | (run - 1U)));
            append_le(out, first);
            i += run;
        } else {
            const std::size_t start = i;
            std::size_t lit = 0;
            while (i < count && lit < 128U) {
                if (i + 2U < count && pixel(i) == pixel(i + 1U) && pixel(i) == pixel(i + 2U))
                    break;
                ++i;
                ++lit;
            }
            out.push_back(static_cast<std::byte>(lit - 1U));
            for (std::size_t k = 0; k < lit; ++k) append_le(out, pixel(start + k));
        }
    }
    return out;
}

std::vector<std::uint8_t> rle_decode_u32(std::span<const std::byte> data, std::size_t pixel_count) {
    std::vector<std::uint8_t> out(pixel_count * 4U);
    std::size_t src = 0, dst = 0;
    while (dst < pixel_count) {
        if (src >= data.size()) throw std::runtime_error("surface gbuffer RLE truncated");
        const auto tag = std::to_integer<std::uint8_t>(data[src++]);
        const std::size_t n = static_cast<std::size_t>(tag & 0x7fU) + 1U;
        if (dst + n > pixel_count) throw std::runtime_error("surface gbuffer RLE overflow");
        if (tag & 0x80U) {
            const auto v = read_le<std::uint32_t>(data, src);
            for (std::size_t k = 0; k < n; ++k)
                std::memcpy(out.data() + (dst + k) * 4U, &v, 4U);
        } else {
            if (src + n * 4U > data.size())
                throw std::runtime_error("surface gbuffer RLE literal truncated");
            std::memcpy(out.data() + dst * 4U, data.data() + src, n * 4U);
            src += n * 4U;
        }
        dst += n;
    }
    return out;
}

std::vector<std::byte> rle_encode_u8(std::span<const std::uint8_t> bytes) {
    std::vector<std::byte> out;
    out.reserve(bytes.size() / 2U);
    std::size_t i = 0;
    while (i < bytes.size()) {
        std::size_t run = 1;
        while (i + run < bytes.size() && run < 128U && bytes[i + run] == bytes[i]) ++run;
        if (run >= 3U) {
            out.push_back(static_cast<std::byte>(0x80U | (run - 1U)));
            out.push_back(static_cast<std::byte>(bytes[i]));
            i += run;
        } else {
            const std::size_t start = i;
            std::size_t lit = 0;
            while (i < bytes.size() && lit < 128U) {
                if (i + 2U < bytes.size() && bytes[i] == bytes[i + 1U] &&
                    bytes[i] == bytes[i + 2U])
                    break;
                ++i;
                ++lit;
            }
            out.push_back(static_cast<std::byte>(lit - 1U));
            for (std::size_t k = 0; k < lit; ++k)
                out.push_back(static_cast<std::byte>(bytes[start + k]));
        }
    }
    return out;
}

std::vector<std::uint8_t> rle_decode_u8(std::span<const std::byte> data, std::size_t count) {
    std::vector<std::uint8_t> out(count);
    std::size_t src = 0, dst = 0;
    while (dst < count) {
        if (src >= data.size()) throw std::runtime_error("surface gbuffer spec RLE truncated");
        const auto tag = std::to_integer<std::uint8_t>(data[src++]);
        const std::size_t n = static_cast<std::size_t>(tag & 0x7fU) + 1U;
        if (dst + n > count) throw std::runtime_error("surface gbuffer spec RLE overflow");
        if (tag & 0x80U) {
            if (src >= data.size()) throw std::runtime_error("surface gbuffer spec RLE value");
            const auto v = std::to_integer<std::uint8_t>(data[src++]);
            std::fill_n(out.begin() + static_cast<std::ptrdiff_t>(dst), n, v);
        } else {
            if (src + n > data.size())
                throw std::runtime_error("surface gbuffer spec RLE literal truncated");
            for (std::size_t k = 0; k < n; ++k)
                out[dst + k] = std::to_integer<std::uint8_t>(data[src + k]);
            src += n;
        }
        dst += n;
    }
    return out;
}

} // namespace

std::array<std::uint8_t, 2> encode_octahedral(std::array<float, 3> normal) noexcept {
    const auto n = normalize3(normal);
    const float sum = std::abs(n[0]) + std::abs(n[1]) + std::abs(n[2]);
    float x = n[0] / sum;
    float y = n[1] / sum;
    if (n[2] < 0.0F) {
        const float ox = (1.0F - std::abs(y)) * (x >= 0.0F ? 1.0F : -1.0F);
        const float oy = (1.0F - std::abs(x)) * (y >= 0.0F ? 1.0F : -1.0F);
        x = ox;
        y = oy;
    }
    const auto pack = [](float v) -> std::uint8_t {
        return static_cast<std::uint8_t>(
            std::clamp(std::lround((v * 0.5F + 0.5F) * 255.0F), 0L, 255L));
    };
    return {pack(x), pack(y)};
}

std::array<float, 3> decode_octahedral(std::uint8_t u, std::uint8_t v) noexcept {
    float x = static_cast<float>(u) / 255.0F * 2.0F - 1.0F;
    float y = static_cast<float>(v) / 255.0F * 2.0F - 1.0F;
    float z = 1.0F - std::abs(x) - std::abs(y);
    if (z < 0.0F) {
        const float ox = (1.0F - std::abs(y)) * (x >= 0.0F ? 1.0F : -1.0F);
        const float oy = (1.0F - std::abs(x)) * (y >= 0.0F ? 1.0F : -1.0F);
        x = ox;
        y = oy;
    }
    return normalize3({x, y, z});
}

TrackLighting parse_track_lighting(std::string_view text) {
    Json root;
    try {
        root = Json::parse(text);
    } catch (const Json::exception &error) {
        throw std::runtime_error(std::string("lighting json parse error: ") + error.what());
    }
    if (!root.is_object()) throw std::runtime_error("lighting json root must be an object");
    TrackLighting out;
    out.schema = root.at("schema").get<int>();
    if (out.schema != track_lighting_schema)
        throw std::runtime_error("unsupported lighting schema version");
    out.enabled = root.value("enabled", true);
    out.headlights = root.value("headlights", out.enabled);
    if (root.contains("ambient")) out.ambient = read_color3(root.at("ambient"), "ambient");
    if (root.contains("shade_ambient"))
        out.shade_ambient = read_color3(root.at("shade_ambient"), "shade_ambient");
    if (root.contains("sky_light")) {
        const auto &sky = root.at("sky_light");
        if (!sky.is_object()) throw std::runtime_error("sky_light must be an object");
        if (sky.contains("direction"))
            out.sky_light.direction =
                normalize3(read_vec3(sky.at("direction"), "sky_light.direction"));
        if (sky.contains("color"))
            out.sky_light.color = read_color3(sky.at("color"), "sky_light.color");
    }
    if (root.contains("vehicle_exposure"))
        out.vehicle_exposure = read_finite(root.at("vehicle_exposure"), "vehicle_exposure", 0.0F, 8.0F);
    if (root.contains("ground_dynamic_scale"))
        out.ground_dynamic_scale =
            read_finite(root.at("ground_dynamic_scale"), "ground_dynamic_scale", 0.0F, 8.0F);
    if (root.contains("ground_exposure"))
        out.ground_exposure =
            read_finite(root.at("ground_exposure"), "ground_exposure", 0.05F, 4.0F);
    if (root.contains("specular_strength"))
        out.specular_strength =
            read_finite(root.at("specular_strength"), "specular_strength", 0.0F, 4.0F);
    if (root.contains("headlight_scale"))
        out.headlight_scale =
            read_finite(root.at("headlight_scale"), "headlight_scale", 0.0F, 4.0F);
    if (root.contains("gbuffer")) {
        out.gbuffer = root.at("gbuffer").get<std::string>();
        // A course comes from others: it names a file beside it, on any system.
        if (out.gbuffer.size() > 256U || out.gbuffer.find("..") != std::string::npos ||
            out.gbuffer.starts_with('/') || out.gbuffer.find_first_of("\\:") != std::string::npos)
            throw std::runtime_error("invalid gbuffer filename");
    }
    if (root.contains("lights")) {
        const auto &arr = root.at("lights");
        if (!arr.is_array()) throw std::runtime_error("lights must be an array");
        if (arr.size() > max_track_lights)
            throw std::runtime_error("lights exceeds maximum supported count");
        out.lights.reserve(arr.size());
        for (const auto &entry : arr) {
            if (!entry.is_object()) throw std::runtime_error("light entry must be an object");
            EnvLight l;
            const std::string kind = entry.value("type", std::string("point"));
            if (kind == "point") l.kind = LightKind::point;
            else if (kind == "spot") l.kind = LightKind::spot;
            else throw std::runtime_error("unknown light type: " + kind);
            l.position = read_vec3(entry.at("position"), "light.position");
            if (entry.contains("color")) l.color = read_color3(entry.at("color"), "light.color");
            if (entry.contains("intensity"))
                l.intensity = read_finite(entry.at("intensity"), "light.intensity", 0.0F, 100.0F);
            if (entry.contains("range"))
                l.range = read_finite(entry.at("range"), "light.range", 0.05F, 128.0F);
            if (entry.contains("direction"))
                l.direction = normalize3(read_vec3(entry.at("direction"), "light.direction"),
                                         {0.0F, 0.0F, -1.0F});
            if (entry.contains("inner_cone_deg"))
                l.inner_cone_deg =
                    read_finite(entry.at("inner_cone_deg"), "light.inner_cone_deg", 1.0F, 179.0F);
            if (entry.contains("outer_cone_deg"))
                l.outer_cone_deg =
                    read_finite(entry.at("outer_cone_deg"), "light.outer_cone_deg", 1.0F, 179.0F);
            if (l.outer_cone_deg < l.inner_cone_deg) l.outer_cone_deg = l.inner_cone_deg + 1.0F;
            l.affects_ground = entry.value("affects_ground", false);
            l.affects_vehicles = entry.value("affects_vehicles", true);
            l.layer = entry.value("layer", -1);
            if (l.layer < -1 || l.layer > 1)
                throw std::runtime_error("light.layer must be -1, 0, or 1");
            if (entry.contains("pulse_hz"))
                l.pulse_hz = read_finite(entry.at("pulse_hz"), "light.pulse_hz", 0.0F, 20.0F);
            if (entry.contains("pulse_depth"))
                l.pulse_depth =
                    read_finite(entry.at("pulse_depth"), "light.pulse_depth", 0.0F, 1.0F);
            l.tag = entry.value("tag", std::string{});
            if (l.tag.size() > 64U) throw std::runtime_error("light.tag is too long");
            out.lights.push_back(std::move(l));
        }
    }
    return out;
}

std::string format_track_lighting(const TrackLighting &lighting) {
    Json root = Json::object();
    root["schema"] = lighting.schema;
    root["enabled"] = lighting.enabled;
    root["headlights"] = lighting.headlights;
    root["ambient"] = lighting.ambient;
    root["shade_ambient"] = lighting.shade_ambient;
    root["sky_light"] = {
        {"direction", lighting.sky_light.direction},
        {"color", lighting.sky_light.color},
    };
    root["vehicle_exposure"] = lighting.vehicle_exposure;
    root["ground_dynamic_scale"] = lighting.ground_dynamic_scale;
    root["ground_exposure"] = lighting.ground_exposure;
    root["specular_strength"] = lighting.specular_strength;
    root["headlight_scale"] = lighting.headlight_scale;
    if (!lighting.gbuffer.empty()) root["gbuffer"] = lighting.gbuffer;
    Json arr = Json::array();
    for (const auto &l : lighting.lights) {
        Json item = Json::object();
        item["type"] = l.kind == LightKind::spot ? "spot" : "point";
        item["position"] = l.position;
        item["color"] = l.color;
        item["intensity"] = l.intensity;
        item["range"] = l.range;
        if (l.kind == LightKind::spot) {
            item["direction"] = l.direction;
            item["inner_cone_deg"] = l.inner_cone_deg;
            item["outer_cone_deg"] = l.outer_cone_deg;
        }
        if (l.affects_ground) item["affects_ground"] = true;
        if (!l.affects_vehicles) item["affects_vehicles"] = false;
        if (l.layer != -1) item["layer"] = l.layer;
        if (l.pulse_hz > 0.0F) {
            item["pulse_hz"] = l.pulse_hz;
            item["pulse_depth"] = l.pulse_depth;
        }
        if (!l.tag.empty()) item["tag"] = l.tag;
        arr.push_back(std::move(item));
    }
    root["lights"] = std::move(arr);
    return root.dump(2) + "\n";
}

std::optional<LoadedTrackLighting>
load_track_lighting(const std::optional<std::filesystem::path> &course_file,
                    const std::optional<std::filesystem::path> &explicit_path) {
    std::filesystem::path path;
    if (explicit_path && !explicit_path->empty()) {
        path = *explicit_path;
    } else if (course_file && !course_file->empty()) {
        path = *course_file;
        path.replace_extension(".lighting.json");
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) return std::nullopt;
    } else {
        return std::nullopt;
    }
    const auto text = platform::read_text(path, kMaxLightingJsonBytes);
    if (!text) throw std::runtime_error("cannot read lighting file: " + platform::utf8(path));
    auto config = parse_track_lighting(*text);
    std::filesystem::path gbuf;
    if (!config.gbuffer.empty()) {
        gbuf = path.parent_path() / config.gbuffer;
    } else if (course_file && !course_file->empty()) {
        auto candidate = *course_file;
        candidate.replace_extension(".gbuf");
        std::error_code ec;
        if (std::filesystem::is_regular_file(candidate, ec)) gbuf = std::move(candidate);
    }
    return LoadedTrackLighting{std::move(config), std::move(path), std::move(gbuf)};
}

std::vector<std::byte> write_surface_gbuf(const SurfaceGbuf &gbuf, int albedo_jpeg_quality) {
    if (!gbuf.valid()) throw std::invalid_argument("invalid surface gbuffer");
    const std::size_t pixels =
        static_cast<std::size_t>(gbuf.width) * static_cast<std::size_t>(gbuf.height);
    Rgb8Image albedo_rgb{gbuf.width, gbuf.height, {}};
    albedo_rgb.rgb.resize(pixels * 3U);
    std::vector<std::uint8_t> spec(pixels);
    for (std::size_t i = 0; i < pixels; ++i) {
        albedo_rgb.rgb[i * 3U + 0U] = gbuf.albedo_rgba[i * 4U + 0U];
        albedo_rgb.rgb[i * 3U + 1U] = gbuf.albedo_rgba[i * 4U + 1U];
        albedo_rgb.rgb[i * 3U + 2U] = gbuf.albedo_rgba[i * 4U + 2U];
        spec[i] = gbuf.albedo_rgba[i * 4U + 3U];
    }
    const auto geom_rle = rle_encode_u32(gbuf.geom_rgba);
    const auto albedo_jpg = write_jpeg(albedo_rgb, std::clamp(albedo_jpeg_quality, 50, 100));
    const auto spec_rle = rle_encode_u8(spec);

    std::vector<std::byte> out;
    out.reserve(64U + geom_rle.size() + albedo_jpg.size() + spec_rle.size());
    for (char c : kGbufMagic) out.push_back(static_cast<std::byte>(c));
    append_le<std::int32_t>(out, gbuf.origin_x);
    append_le<std::int32_t>(out, gbuf.origin_y);
    append_le<std::int32_t>(out, gbuf.map_width);
    append_le<std::int32_t>(out, gbuf.map_height);
    append_le<std::int32_t>(out, gbuf.width);
    append_le<std::int32_t>(out, gbuf.height);
    append_le<float>(out, gbuf.z_min);
    append_le<float>(out, gbuf.z_max);
    append_le<std::uint32_t>(out, static_cast<std::uint32_t>(geom_rle.size()));
    append_le<std::uint32_t>(out, static_cast<std::uint32_t>(albedo_jpg.size()));
    append_le<std::uint32_t>(out, static_cast<std::uint32_t>(spec_rle.size()));
    out.insert(out.end(), geom_rle.begin(), geom_rle.end());
    out.insert(out.end(), albedo_jpg.begin(), albedo_jpg.end());
    out.insert(out.end(), spec_rle.begin(), spec_rle.end());
    return out;
}

SurfaceGbuf read_surface_gbuf(std::span<const std::byte> bytes) {
    if (bytes.size() < 52U) throw std::runtime_error("surface gbuffer header is too small");
    for (std::size_t i = 0; i < kGbufMagic.size(); ++i)
        if (bytes[i] != static_cast<std::byte>(kGbufMagic[i]))
            throw std::runtime_error("surface gbuffer has invalid magic");
    std::size_t at = 8U;
    SurfaceGbuf g;
    g.origin_x = read_le<std::int32_t>(bytes, at);
    g.origin_y = read_le<std::int32_t>(bytes, at);
    g.map_width = read_le<std::int32_t>(bytes, at);
    g.map_height = read_le<std::int32_t>(bytes, at);
    g.width = read_le<std::int32_t>(bytes, at);
    g.height = read_le<std::int32_t>(bytes, at);
    g.z_min = read_le<float>(bytes, at);
    g.z_max = read_le<float>(bytes, at);
    const auto geom_size = read_le<std::uint32_t>(bytes, at);
    const auto albedo_size = read_le<std::uint32_t>(bytes, at);
    const auto spec_size = read_le<std::uint32_t>(bytes, at);
    if (g.width <= 0 || g.height <= 0 || g.width > 8192 || g.height > 8192 || g.map_width <= 0 ||
        g.map_height <= 0 || !std::isfinite(g.z_min) || !std::isfinite(g.z_max) ||
        g.z_max <= g.z_min)
        throw std::runtime_error("surface gbuffer dimensions or Z bounds are invalid");
    const std::size_t need =
        at + static_cast<std::size_t>(geom_size) + albedo_size + spec_size;
    if (need > bytes.size()) throw std::runtime_error("surface gbuffer payload is truncated");
    const std::size_t pixels =
        static_cast<std::size_t>(g.width) * static_cast<std::size_t>(g.height);
    g.geom_rgba = rle_decode_u32(bytes.subspan(at, geom_size), pixels);
    at += geom_size;
    const auto albedo = read_jpeg(bytes.subspan(at, albedo_size), g.width, g.height);
    at += albedo_size;
    const auto spec = rle_decode_u8(bytes.subspan(at, spec_size), pixels);
    g.albedo_rgba.resize(pixels * 4U);
    for (std::size_t i = 0; i < pixels; ++i) {
        g.albedo_rgba[i * 4U + 0U] = albedo.rgb[i * 3U + 0U];
        g.albedo_rgba[i * 4U + 1U] = albedo.rgb[i * 3U + 1U];
        g.albedo_rgba[i * 4U + 2U] = albedo.rgb[i * 3U + 2U];
        g.albedo_rgba[i * 4U + 3U] = spec[i];
    }
    return g;
}

std::optional<SurfaceGbuf> load_surface_gbuf(const std::filesystem::path &path) {
    if (path.empty()) return std::nullopt;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return std::nullopt;
    const auto bytes = platform::read_file(path, kMaxGbufBytes);
    if (!bytes) return std::nullopt;
    return read_surface_gbuf(*bytes);
}

SurfaceGbuf build_fallback_gbuf(const formats::AsphaltDuellCoursePayloadView &payload,
                                std::span<const float, 16> camera_matrix,
                                std::array<float, 2> camera_offsets, int origin_x, int origin_y,
                                int map_width, int map_height, int downsample) {
    downsample = std::clamp(downsample, 1, 16);
    const int w = std::max(1, (map_width + downsample - 1) / downsample);
    const int h = std::max(1, (map_height + downsample - 1) / downsample);
    const std::size_t pixels = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    std::vector<float> z_buf(pixels, -1.0F);
    std::vector<std::array<float, 3>> n_buf(pixels, {0.0F, 0.0F, 1.0F});
    std::vector<bool> filled(pixels, false);

    float z_min = 0.0F, z_max = 1.0F;
    bool have_z = false;
    const auto project = [&](const formats::AsphaltDuellCoursePoint &p) -> std::array<float, 2> {
        const float mx = camera_matrix[0] * p.x + camera_matrix[1] * p.y + camera_matrix[2] * p.z +
                         camera_matrix[3] - camera_offsets[0];
        const float my = camera_offsets[1] -
                         (camera_matrix[4] * p.x + camera_matrix[5] * p.y + camera_matrix[6] * p.z +
                          camera_matrix[7]);
        return {(mx - static_cast<float>(origin_x)) / static_cast<float>(downsample),
                (my - static_cast<float>(origin_y)) / static_cast<float>(downsample)};
    };

    for (std::size_t f = 0; f < payload.face_count; ++f) {
        const auto face = payload.decoded_face(f);
        if (!face) continue;
        std::array<formats::AsphaltDuellCoursePoint, 3> pts{};
        bool ok = true;
        for (std::size_t k = 0; k < 3U; ++k) {
            if (face->vertices[k] < 0) {
                ok = false;
                break;
            }
            const auto v = payload.vertex(static_cast<std::size_t>(face->vertices[k]));
            if (!v) {
                ok = false;
                break;
            }
            pts[k] = *v;
            if (!have_z) z_min = z_max = v->z, have_z = true;
            else z_min = std::min(z_min, v->z), z_max = std::max(z_max, v->z);
        }
        if (!ok) continue;
        const std::array<float, 3> e1{pts[1].x - pts[0].x, pts[1].y - pts[0].y, pts[1].z - pts[0].z};
        const std::array<float, 3> e2{pts[2].x - pts[0].x, pts[2].y - pts[0].y, pts[2].z - pts[0].z};
        auto normal = normalize3({e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
                                  e1[0] * e2[1] - e1[1] * e2[0]});
        if (normal[2] < 0.0F) normal = {-normal[0], -normal[1], -normal[2]};
        const auto s0 = project(pts[0]), s1 = project(pts[1]), s2 = project(pts[2]);
        const float area = (s1[0] - s0[0]) * (s2[1] - s0[1]) - (s2[0] - s0[0]) * (s1[1] - s0[1]);
        if (std::abs(area) < 1e-4F) continue;
        const int x0 = std::clamp(static_cast<int>(std::floor(std::min({s0[0], s1[0], s2[0]}))), 0, w - 1);
        const int x1 = std::clamp(static_cast<int>(std::ceil(std::max({s0[0], s1[0], s2[0]}))), 0, w - 1);
        const int y0 = std::clamp(static_cast<int>(std::floor(std::min({s0[1], s1[1], s2[1]}))), 0, h - 1);
        const int y1 = std::clamp(static_cast<int>(std::ceil(std::max({s0[1], s1[1], s2[1]}))), 0, h - 1);
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const float px = static_cast<float>(x) + 0.5F;
                const float py = static_cast<float>(y) + 0.5F;
                const float w0 = ((s1[0] - px) * (s2[1] - py) - (s2[0] - px) * (s1[1] - py)) / area;
                const float w1 = ((s2[0] - px) * (s0[1] - py) - (s0[0] - px) * (s2[1] - py)) / area;
                const float w2 = 1.0F - w0 - w1;
                if (w0 < -1e-3F || w1 < -1e-3F || w2 < -1e-3F) continue;
                const float z = w0 * pts[0].z + w1 * pts[1].z + w2 * pts[2].z;
                const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                                        static_cast<std::size_t>(x);
                if (!filled[idx] || z > z_buf[idx]) {
                    filled[idx] = true;
                    z_buf[idx] = z;
                    n_buf[idx] = normal;
                }
            }
        }
    }

    z_min = std::min(z_min - 0.5F, -1.0F);
    z_max = std::max(z_max + 0.5F, z_min + 1.0F);
    SurfaceGbuf g;
    g.origin_x = origin_x;
    g.origin_y = origin_y;
    g.map_width = map_width;
    g.map_height = map_height;
    g.width = w;
    g.height = h;
    g.z_min = z_min;
    g.z_max = z_max;
    g.geom_rgba.resize(pixels * 4U);
    g.albedo_rgba.resize(pixels * 4U);
    for (std::size_t i = 0; i < pixels; ++i) {
        const auto oct = encode_octahedral(n_buf[i]);
        const float zn = std::clamp((z_buf[i] - z_min) / (z_max - z_min), 0.0F, 1.0F);
        const auto q = static_cast<std::uint16_t>(std::lround(zn * 65535.0F));
        g.geom_rgba[i * 4U + 0U] = oct[0];
        g.geom_rgba[i * 4U + 1U] = oct[1];
        g.geom_rgba[i * 4U + 2U] = static_cast<std::uint8_t>(q >> 8U);
        g.geom_rgba[i * 4U + 3U] = static_cast<std::uint8_t>(q & 0xffU);
        // Neutral asphalt albedo fallback when no studio .gbuf exists.
        g.albedo_rgba[i * 4U + 0U] = 104U;
        g.albedo_rgba[i * 4U + 1U] = 108U;
        g.albedo_rgba[i * 4U + 2U] = 116U;
        g.albedo_rgba[i * 4U + 3U] = 48U;
    }
    return g;
}

namespace {

// The front (`side` 1) or rear (-1) of the body at one place across and up, in
// model units: the outermost face that a line along the car passes through.
std::optional<float> body_end(const render::NativeRaceBodyPreparedVertices &body,
                              std::span<const render::VehicleFace> faces, float x, float z,
                              float side) noexcept {
    std::optional<float> best;
    const auto visit = [&](const formats::AsphaltDuellMeshVertex &a,
                           const formats::AsphaltDuellMeshVertex &b,
                           const formats::AsphaltDuellMeshVertex &c) {
        const float ax = static_cast<float>(a.x) - x, az = static_cast<float>(a.z) - z;
        const float bx = static_cast<float>(b.x) - x, bz = static_cast<float>(b.z) - z;
        const float cx = static_cast<float>(c.x) - x, cz = static_cast<float>(c.z) - z;
        const float wa = bx * cz - cx * bz, wb = cx * az - ax * cz, wc = ax * bz - bx * az;
        const float area = wa + wb + wc;
        if (std::abs(area) < 1.0F) return; // edge-on: its neighbours are hit
        if ((wa < 0.0F || wb < 0.0F || wc < 0.0F) && (wa > 0.0F || wb > 0.0F || wc > 0.0F)) return;
        const float y = (wa * static_cast<float>(a.y) + wb * static_cast<float>(b.y) +
                         wc * static_cast<float>(c.y)) /
                        area;
        if (!best || y * side > *best * side) best = y;
    };
    for (const auto &face : faces) {
        if (face.corner_count < 3U || face.corner_count > 4U) continue;
        std::array<const formats::AsphaltDuellMeshVertex *, 4> v{};
        bool known = true;
        for (std::size_t i = 0; i < face.corner_count; ++i) {
            known = known && face.vertex_indices[i] < body.vertices.size();
            if (known) v[i] = &body.vertices[face.vertex_indices[i]];
        }
        if (!known) continue;
        visit(*v[0], *v[1], *v[2]);
        if (face.corner_count == 4U) visit(*v[0], *v[2], *v[3]);
    }
    return best;
}

} // namespace

VehicleLightRig vehicle_light_rig(std::size_t model_index,
                                  const render::NativeRaceBodyPreparedVertices &body,
                                  std::span<const render::VehicleFace> faces) noexcept {
    // `across` is a share of half the body's width and `up` of its height, both
    // read from the lamps in the car's own textures. The Micro has no rear lamps
    // and the Multi's headlight recesses are black; theirs are where they belong.
    struct Place {
        float across, up;
    };
    struct Profile {
        std::array<float, 3> color;
        float intensity, range, inner_deg, outer_deg, pitch_down;
        Place head, tail;
    };
    static constexpr std::array<Profile, 8> kProfiles{{
        // 0: Micro — compact warm halogen
        {{1.00F, 0.90F, 0.72F}, 3.9F, 4.9F, 18.0F, 44.0F, 0.100F, {0.85F, 0.43F}, {0.80F, 0.40F}},
        // 1: Small car — balanced warm-white hatchback
        {{1.00F, 0.93F, 0.78F}, 4.2F, 5.3F, 18.0F, 43.0F, 0.095F, {0.82F, 0.43F}, {0.62F, 0.42F}},
        // 2: Streetcruiser — wide classic warm headlamps
        {{1.00F, 0.91F, 0.74F}, 4.6F, 5.6F, 19.5F, 45.0F, 0.090F, {0.85F, 0.53F}, {0.84F, 0.48F}},
        // 3: Pickup — utility grille lamps
        {{1.00F, 0.93F, 0.76F}, 4.8F, 5.8F, 20.5F, 46.0F, 0.104F, {0.67F, 0.32F}, {0.64F, 0.19F}},
        // 4: Van — boxy flood-style headlamps
        {{1.00F, 0.94F, 0.80F}, 4.7F, 5.5F, 21.5F, 49.0F, 0.108F, {0.73F, 0.22F}, {0.71F, 0.20F}},
        // 5: Multi — crisp bright touring headlamps
        {{0.96F, 0.96F, 1.00F}, 5.0F, 5.9F, 17.0F, 41.0F, 0.088F, {0.66F, 0.36F}, {0.70F, 0.35F}},
        // 6: Meloreas — low wide xenon-white supercar beams
        {{0.90F, 0.95F, 1.00F}, 5.4F, 6.3F, 16.0F, 40.0F, 0.084F, {0.61F, 0.43F}, {0.57F, 0.62F}},
        // 7: Stallion — aggressive GT warm-white long throw
        {{1.00F, 0.95F, 0.84F}, 5.3F, 6.2F, 17.5F, 42.0F, 0.086F, {0.60F, 0.36F}, {0.75F, 0.62F}},
    }};
    // Where the light on the road starts, by the look of its pool and not by the lamps.
    static constexpr std::array<Place, 8> kBeams{{{0.66F, 0.34F},
                                                  {0.70F, 0.36F},
                                                  {0.74F, 0.34F},
                                                  {0.72F, 0.42F},
                                                  {0.74F, 0.40F},
                                                  {0.70F, 0.34F},
                                                  {0.76F, 0.32F},
                                                  {0.74F, 0.35F}}};
    const std::size_t known = model_index < kProfiles.size() ? model_index : 2U;
    const auto &prof = kProfiles[known];

    float half_w = 0.0F, min_y = 0.0F, max_y = 0.0F, min_z = 0.0F, max_z = 0.0F;
    if (!body.vertices.empty())
        min_z = max_z = static_cast<float>(body.vertices.front().z);
    for (const auto &v : body.vertices) {
        half_w = std::max(half_w, std::abs(static_cast<float>(v.x)));
        min_y = std::min(min_y, static_cast<float>(v.y));
        max_y = std::max(max_y, static_cast<float>(v.y));
        min_z = std::min(min_z, static_cast<float>(v.z));
        max_z = std::max(max_z, static_cast<float>(v.z));
    }
    // A lens stands off the paint by a hair, so its light leaves the body.
    constexpr float lens = 12.0F;
    const auto lamp = [&](Place at, float side) -> std::array<float, 3> {
        const float z = min_z + (max_z - min_z) * at.up;
        // Rounded corners can leave the wanted place beside the body: move in.
        for (float across = at.across; across > at.across * 0.5F; across -= at.across * 0.04F)
            // Beside a narrow nose the line meets the other end of the car.
            if (const auto y = body_end(body, faces, across * half_w, z, side);
                y && (*y - (min_y + max_y) * 0.5F) * side > 0.0F)
                return {across * half_w * kVisualModelToWorld,
                        (*y + side * lens) * kVisualModelToWorld, z * kVisualModelToWorld};
        return {at.across * half_w * kVisualModelToWorld,
                ((side > 0.0F ? max_y : min_y) + side * lens) * kVisualModelToWorld,
                z * kVisualModelToWorld};
    };
    const auto head = lamp(prof.head, 1.0F), tail = lamp(prof.tail, -1.0F);

    VehicleLightRig rig;
    // Local +X is car right, -X is car left, +Y is car forward, +Z is car up.
    rig.headlights[0] = {-head[0], head[1], head[2]};
    rig.headlights[1] = head;
    rig.taillights[0] = {-tail[0], tail[1], tail[2]};
    rig.taillights[1] = tail;
    const float beam_x = half_w * kBeams[known].across * kVisualModelToWorld;
    const float beam_y = max_y * kVisualModelToWorld + 0.015F;
    const float beam_z =
        (min_z + (max_z - min_z) * kBeams[known].up) * kVisualModelToWorld + 0.032F;
    rig.beams[0] = {-beam_x, beam_y, beam_z};
    rig.beams[1] = {beam_x, beam_y, beam_z};
    rig.fill = {0.0F, beam_y + 0.03F, beam_z + 0.03F};
    rig.headlight_color = prof.color;
    rig.headlight_intensity = prof.intensity;
    rig.headlight_range = prof.range;
    rig.inner_cone_deg = prof.inner_deg;
    rig.outer_cone_deg = prof.outer_deg;
    rig.pitch_down_rad = prof.pitch_down;
    rig.toe_out_rad = 0.055F;
    rig.fill_intensity = prof.intensity * 0.11F;
    rig.fill_range = 1.95F;
    return rig;
}

GpuLightingBlock disabled_lighting_block() noexcept {
    GpuLightingBlock block{};
    block.ambient = {1.0F, 1.0F, 1.0F, 0.0F};
    block.shade_ambient = {0.3F, 0.3F, 0.3F, 0.0F};
    block.sky_dir = {0.0F, 0.0F, 1.0F, 0.0F};
    block.sky_color = {0.0F, 0.0F, 0.0F, 1.0F};
    block.gbuf_z = {-1.5F, 3.0F, 0.0F, 1.0F};
    return block;
}

namespace {

// Rows of the race camera that turn a place in the world into course map pixels.
struct MapRows {
    std::array<float, 4> x{}, y{};
};

MapRows map_rows(const CullView &view) noexcept {
    const auto &m = view.camera_matrix;
    return {{m[0], m[1], m[2], m[3] - view.camera_offsets[0]},
            {-m[4], -m[5], -m[6], view.camera_offsets[1] - m[7]}};
}

} // namespace

std::optional<double> light_in_view(const CullView &view, const std::array<float, 3> &position,
                                    float range) noexcept {
    const auto rows = map_rows(view);
    const auto at = [&](const std::array<float, 4> &row) {
        return static_cast<double>(row[0]) * position[0] +
               static_cast<double>(row[1]) * position[1] +
               static_cast<double>(row[2]) * position[2] + row[3];
    };
    // Maximum screen-space radius per world unit of a light sphere under the parallel camera.
    const auto &m = view.camera_matrix;
    const double px_per_unit =
        std::max(std::hypot(static_cast<double>(m[0]), static_cast<double>(m[1])),
                 std::hypot(static_cast<double>(m[4]), static_cast<double>(m[5]),
                            static_cast<double>(m[6])));
    const double mx = at(rows.x), my = at(rows.y);
    const double rad = static_cast<double>(range) * px_per_unit + 64.0;
    if (mx + rad < view.x || mx - rad > view.x + view.width || my + rad < view.y ||
        my - rad > view.y + view.height)
        return std::nullopt;
    return std::hypot(mx - (view.x + view.width * 0.5), my - (view.y + view.height * 0.5));
}

GpuLightingBlock cull_and_pack_lights(const TrackLighting &lighting, const CullView &view,
                                      std::span<const DynamicLightInput> dynamic_lights) {
    if (!lighting.enabled) return disabled_lighting_block();

    GpuLightingBlock block{};
    block.ambient = {lighting.ambient[0], lighting.ambient[1], lighting.ambient[2], 1.0F};
    block.shade_ambient = {lighting.shade_ambient[0], lighting.shade_ambient[1],
                           lighting.shade_ambient[2], view.has_gbuf ? 1.0F : 0.0F};
    const auto sky_dir = normalize3(lighting.sky_light.direction);
    block.sky_dir = {sky_dir[0], sky_dir[1], sky_dir[2], lighting.ground_dynamic_scale};
    const float one_shadow = view.quality == LightingQuality::high ? 0.0F : 0.2F;
    block.tone = {lighting.ground_exposure, one_shadow, 0.0F, 0.0F};
    block.sky_color = {lighting.sky_light.color[0], lighting.sky_light.color[1],
                       lighting.sky_light.color[2], lighting.vehicle_exposure};

    const auto rows = map_rows(view);
    block.camera_row0 = rows.x;
    block.camera_row1 = rows.y;
    block.gbuf_rect = view.gbuf_rect;
    // The most steps of a shadow ray. Every quality has to stop light at walls: with
    // 0.12 units in a step they do up to 2.9, 2.4 and 1.9 units from the lamp.
    const float march_steps = view.quality == LightingQuality::high     ? 24.0F
                              : view.quality == LightingQuality::medium ? 20.0F
                                                                        : 16.0F;
    block.gbuf_z = {view.gbuf_z_min, view.gbuf_z_max, view.has_gbuf ? march_steps : 0.0F,
                    lighting.specular_strength};

    const std::size_t budget = view.quality == LightingQuality::high     ? max_gpu_lights
                               : view.quality == LightingQuality::medium ? 40U
                                                                         : 24U;

    struct Candidate {
        GpuLight gpu;
        bool affects_ground{};
        int priority{};
        double score{};
    };
    std::vector<Candidate> ground_candidates;
    std::vector<Candidate> vehicle_candidates;
    ground_candidates.reserve(dynamic_lights.size() + 16U);
    vehicle_candidates.reserve(32U);

    const auto consider = [&](LightKind kind, std::array<float, 3> pos, std::array<float, 3> col,
                              float intensity, float range, std::array<float, 3> dir,
                              float inner_deg, float outer_deg, float spec_scale,
                              bool affects_ground, bool affects_vehicles, int layer, int priority,
                              bool road_only, bool steady_rank, float shadow_height) {
        if (intensity <= 1e-4F || range <= 1e-3F || (!affects_ground && !affects_vehicles)) return;
        const auto dist_px = light_in_view(view, pos, range);
        if (!dist_px) return;

        const float ground = !affects_ground ? 0.0F : road_only ? 2.0F : 1.0F;
        GpuLight gpu{};
        gpu.pos_range = {pos[0], pos[1], pos[2], range};
        gpu.color_spec = {col[0] * intensity, col[1] * intensity, col[2] * intensity, spec_scale};
        if (kind == LightKind::spot) {
            const auto d = normalize3(dir, {1.0F, 0.0F, 0.0F});
            const float c_in = static_cast<float>(std::cos(inner_deg * kDegToRad));
            const float c_out = static_cast<float>(std::cos(outer_deg * kDegToRad));
            gpu.dir_inner = {d[0], d[1], d[2], c_in};
            gpu.outer_flags = {std::min(c_out, c_in - 1e-3F), static_cast<float>(layer),
                               ground, affects_vehicles ? 1.0F : 0.0F};
        } else {
            // > 1.5 denotes omnidirectional point light, > 2.5 one with shadows
            const bool shadows = shadow_height > 0.0F;
            gpu.dir_inner = {0.0F, 0.0F, -1.0F, shadows ? 3.0F : 2.0F};
            gpu.outer_flags = {shadows ? shadow_height : -2.0F, static_cast<float>(layer), ground,
                               affects_vehicles ? 1.0F : 0.0F};
        }
        const double luma = 0.299 * col[0] + 0.587 * col[1] + 0.114 * col[2];
        const double power = steady_rank ? 1.0 : luma * intensity * range;
        const double score = power / (1.0 + *dist_px / std::max(120.0, view.width * 0.35));
        Candidate cand{gpu, affects_ground, priority, score};
        if (affects_ground) ground_candidates.push_back(cand);
        else vehicle_candidates.push_back(cand);
    };

    for (const auto &d : dynamic_lights) {
        consider(d.kind, d.position, d.color, d.intensity, d.range, d.direction, d.inner_cone_deg,
                 d.outer_cone_deg, d.spec_scale, d.affects_ground, d.affects_vehicles, d.layer,
                 d.priority, d.road_only, d.steady_rank, d.shadow_height);
    }

    for (const auto &e : lighting.lights) {
        float intensity = e.intensity;
        if (e.pulse_hz > 0.0F && e.pulse_depth > 0.0F) {
            const float wave =
                0.5F + 0.5F * static_cast<float>(std::sin(view.time_seconds * 2.0 * std::numbers::pi *
                                                          static_cast<double>(e.pulse_hz)));
            intensity *= 1.0F - e.pulse_depth * (1.0F - wave);
        }
        consider(e.kind, e.position, e.color, intensity, e.range, e.direction, e.inner_cone_deg,
                 e.outer_cone_deg, 1.0F, e.affects_ground, e.affects_vehicles, e.layer, 0, false,
                 false, 0.0F);
    }

    const auto by_rank = [](const Candidate &a, const Candidate &b) {
        if (a.priority != b.priority) return a.priority > b.priority;
        return a.score > b.score;
    };
    std::sort(ground_candidates.begin(), ground_candidates.end(), by_rank);
    std::sort(vehicle_candidates.begin(), vehicle_candidates.end(), by_rank);

    // Reserve at least a quarter of the budget for vehicle environmental lights when crowded,
    // while giving dynamic ground lights (headlights/explosions) top priority.
    const std::size_t max_ground =
        vehicle_candidates.empty() ? budget : std::max<std::size_t>(budget * 3U / 4U, 16U);
    const std::size_t g_count = std::min(ground_candidates.size(), max_ground);
    const std::size_t v_count = std::min(vehicle_candidates.size(), budget - g_count);

    std::size_t out_idx = 0;
    for (std::size_t i = 0; i < g_count; ++i) block.lights[out_idx++] = ground_candidates[i].gpu;
    for (std::size_t i = 0; i < v_count; ++i) block.lights[out_idx++] = vehicle_candidates[i].gpu;

    block.counts = {static_cast<std::int32_t>(g_count), static_cast<std::int32_t>(v_count),
                    static_cast<std::int32_t>(out_idx), 0};
    return block;
}

} // namespace mcr::hd
