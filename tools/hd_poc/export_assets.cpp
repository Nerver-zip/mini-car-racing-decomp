// MCRE-02 PoC: writes the original race art of one course and one vehicle as
// plain image files for the local texture enhancement experiments. Reads the
// owner's game data and never changes it.
#include "race/assets/course.hpp"
#include "race/assets/dat.hpp"
#include "race/assets/sprites.hpp"
#include "race/assets/vehicle.hpp"

#include "mcr/formats/asphalt_duell_hud_sprite.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace race = mcr::app::race;
namespace render = mcr::render;
namespace formats = mcr::formats;

namespace {

std::ofstream create(const fs::path &path) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("cannot write " + path.string());
    return out;
}

template <class T> void write_values(std::ofstream &out, const std::vector<T> &values) {
    out.write(reinterpret_cast<const char *>(values.data()),
              static_cast<std::streamsize>(values.size() * sizeof(T)));
}

std::uint8_t expand(unsigned value, unsigned maximum) {
    return static_cast<std::uint8_t>((value * 255U + maximum / 2U) / maximum);
}

void push_rgb565(std::vector<std::uint8_t> &out, std::uint16_t pixel) {
    out.push_back(expand((pixel >> 11U) & 31U, 31U));
    out.push_back(expand((pixel >> 5U) & 63U, 63U));
    out.push_back(expand(pixel & 31U, 31U));
}

void write_pnm(const fs::path &path, std::size_t width, std::size_t height, unsigned channels,
               const std::vector<std::uint8_t> &bytes) {
    auto out = create(path);
    if (channels == 4U)
        out << "P7\nWIDTH " << width << "\nHEIGHT " << height
            << "\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
    else
        out << (channels == 1U ? "P5\n" : "P6\n") << width << ' ' << height << "\n255\n";
    write_values(out, bytes);
}

void write_rgb565(const fs::path &path, std::size_t width, std::size_t height,
                  std::span<const std::uint16_t> pixels) {
    std::vector<std::uint8_t> bytes;
    bytes.reserve(pixels.size() * 3U);
    for (const auto pixel : pixels) push_rgb565(bytes, pixel);
    write_pnm(path, width, height, 3U, bytes);
}

// The codec keeps 8 fractional bits per sample and half-resolution chroma, and
// the original throws both away before RGB565. Keep them for the experiments.
void export_map(race::DatFile &dat, std::size_t course_id, const fs::path &out, bool overview) {
    auto course = race::load_course(dat, course_id);
    int first_row = 512, last_row = -1, first_column = 1 << 20, last_column = -1;
    for (int row = 0; row < 512; ++row) {
        const auto view = course.payload.tile_map_row(static_cast<std::size_t>(row));
        if (!view || !view->has_cells()) continue;
        first_row = std::min(first_row, row);
        last_row = std::max(last_row, row);
        first_column = std::min(first_column, view->minimum_column);
        last_column = std::max(last_column, view->maximum_column);
    }
    const int columns = last_column - first_column + 1, rows = last_row - first_row + 1;
    const auto width = static_cast<std::size_t>(columns) * 16U;
    const auto height = static_cast<std::size_t>(rows) * 16U;
    std::cout << "course=" << course_id << " origin=" << first_column * 16 << ',' << first_row * 16
              << " size=" << width << 'x' << height;
    const auto image = race::render_course_raster_at(
        course.payload, {first_column * 16, first_row * 16}, course.render_cache, width, height);
    std::cout << " covered=" << image.coverage.pixels_with_tiles / 1e6 << "Mpx\n";
    if (overview) {
        constexpr std::size_t step = 8U;
        std::vector<std::uint8_t> bytes;
        const auto w = width / step, h = height / step;
        for (std::size_t y = 0; y < h; ++y)
            for (std::size_t x = 0; x < w; ++x) {
                unsigned sum[3]{};
                for (std::size_t j = 0; j < step; ++j)
                    for (std::size_t i = 0; i < step; ++i) {
                        const auto p = image.pixels[(y * step + j) * width + x * step + i];
                        sum[0] += expand(p >> 11U, 31U);
                        sum[1] += expand((p >> 5U) & 63U, 63U);
                        sum[2] += expand(p & 31U, 31U);
                    }
                for (const auto s : sum) bytes.push_back(static_cast<std::uint8_t>(s / 64U));
            }
        write_pnm(out / ("course" + std::to_string(course_id) + ".ppm"), w, h, 3U, bytes);
        return;
    }
    write_rgb565(out / "map/original_rgb565.ppm", width, height, image.pixels);

    std::vector<std::uint16_t> luma(width * height, 0x80U);
    std::vector<std::uint16_t> chroma_i(width * height / 4U, 0x4080U), chroma_q = chroma_i;
    std::vector<std::uint8_t> coverage(static_cast<std::size_t>(columns * rows));
    for (int row = first_row; row <= last_row; ++row) {
        for (int column = first_column; column <= last_column; ++column) {
            const auto pattern = course.payload.tile_pattern(static_cast<std::size_t>(row), column);
            if (!pattern) continue;
            const auto &words = course.render_cache.working_colors.at(pattern->resource_offset);
            const auto sample = [&](std::size_t group, std::size_t index) {
                const auto word = words[group * 8U + index / 2U];
                return static_cast<std::uint16_t>(index % 2U ? word >> 16U : word);
            };
            const auto tile_x = static_cast<std::size_t>(column - first_column);
            const auto tile_y = static_cast<std::size_t>(row - first_row);
            coverage[tile_y * static_cast<std::size_t>(columns) + tile_x] = 255U;
            for (std::size_t y = 0; y < 16U; ++y)
                for (std::size_t x = 0; x < 16U; ++x)
                    luma[(tile_y * 16U + y) * width + tile_x * 16U + x] =
                        sample(y / 4U * 4U + x / 4U, y % 4U * 4U + x % 4U);
            for (std::size_t y = 0; y < 8U; ++y)
                for (std::size_t x = 0; x < 8U; ++x) {
                    const auto block = y / 4U * 2U + x / 4U;
                    const auto index = y % 4U * 4U + x % 4U;
                    const auto at = (tile_y * 8U + y) * (width / 2U) + tile_x * 8U + x;
                    chroma_i[at] = sample(16U + block, index);
                    chroma_q[at] = sample(20U + block, index);
                }
        }
    }
    auto planes = create(out / "map/working_yiq.u16");
    write_values(planes, luma);
    write_values(planes, chroma_i);
    write_values(planes, chroma_q);
    write_pnm(out / "map/coverage.pgm", static_cast<std::size_t>(columns),
              static_cast<std::size_t>(rows), 1U, coverage);

    // One visibility code per map pixel: 0 none, bit 0 shaded, bit 1 hides the
    // ground layer, bit 2 hides both layers.
    std::vector<std::uint8_t> mask(width * height);
    if (course.visibility) {
        const auto grid = course.visibility->grid();
        for (std::int32_t cell_y = 0; cell_y <= grid.row_index_limit; ++cell_y) {
            for (std::int32_t cell_x = grid.min_tile_x; cell_x <= grid.max_tile_x; ++cell_x) {
                const auto index = static_cast<std::size_t>(cell_y) * grid.row_stride +
                                   static_cast<std::size_t>(cell_x - grid.min_tile_x);
                if (index >= grid.cells.size() ||
                    static_cast<std::size_t>(cell_x - grid.min_tile_x) >= grid.row_stride)
                    continue;
                const auto &cell = grid.cells[index];
                const auto x0 = cell_x * 32 - first_column * 16;
                const auto y0 = (cell_y + grid.origin_tile_y) * 32 - first_row * 16;
                const auto fill = [&](int row, int from, int to, int code) {
                    const auto y = y0 + row;
                    if (y < 0 || y >= static_cast<int>(height)) return;
                    for (int x = std::max(0, x0 + from);
                         x < std::min(static_cast<int>(width), x0 + to); ++x)
                        mask[static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)] =
                            static_cast<std::uint8_t>(code);
                };
                if (cell.code == -1) {
                    for (const auto &span : cell.spans)
                        fill(span.row, span.start_and_code & 31, span.end_and_final & 127,
                             span.start_and_code >> 5);
                } else if (cell.code != 0) {
                    for (int row = 0; row < 32; ++row) fill(row, 0, 32, cell.code);
                }
            }
        }
    }
    write_pnm(out / "map/visibility.pgm", width, height, 1U, mask);
    auto info = create(out / "map/info.txt");
    info << first_column * 16 << ' ' << first_row * 16 << ' ' << width << ' ' << height << '\n';
}

void export_vehicle(race::DatFile &dat, std::size_t model, std::int32_t variant,
                    const race::Options &options, const fs::path &out) {
    const auto vehicle = race::load_vehicle(dat, model, variant, race::load_wheel_texture(options));
    const auto &material = vehicle.material;
    auto info = create(out / "vehicle/info.txt");
    info << "model " << model << " variant " << variant << " dat " << vehicle.dat_resource
         << " palette_words " << material.raw_palette_words.size() << '\n';
    std::vector<std::uint32_t> palette = material.raw_palette_words;
    auto palette_file = create(out / "vehicle/palette.u32");
    write_values(palette_file, palette);
    for (std::size_t i = 0; i < material.textures.size(); ++i) {
        const auto &texture = material.textures[i];
        write_pnm(out / ("vehicle/indices_" + std::to_string(i) + ".pgm"), texture.width,
                  texture.height, 1U, texture.sample_bytes);
        info << "texture " << i << ' ' << texture.width << ' ' << texture.height << " palette "
             << texture.palette_base << ' ' << texture.palette_count << '\n';
    }
}

void export_bank(const fs::path &directory, const std::optional<formats::Bm15SpriteBank> &bank) {
    if (!bank) return;
    auto info = create(directory / "frames.txt");
    for (std::size_t i = 0; i < bank->frames.size(); ++i) {
        const auto &frame = bank->frames[i];
        const std::size_t count = static_cast<std::size_t>(frame.width) * frame.height;
        info << i << ' ' << frame.width << ' ' << frame.height << ' ' << frame.x_offset << ' '
             << frame.y_offset << '\n';
        std::vector<std::uint8_t> bytes;
        for (std::size_t p = 0; p < count; ++p) {
            const auto index = std::to_integer<std::size_t>(frame.color_indices[p]);
            push_rgb565(bytes, index < bank->palette.size() ? bank->palette[index] : 0U);
            const auto packed = std::to_integer<unsigned>(frame.alpha_nibbles[p / 2U]);
            const auto nibble = p % 2U ? packed & 15U : packed >> 4U;
            bytes.push_back(static_cast<std::uint8_t>(std::min(nibble, 8U) * 255U / 8U));
        }
        char name[32];
        std::snprintf(name, sizeof name, "%03zu.pam", i);
        write_pnm(directory / name, frame.width, frame.height, 4U, bytes);
    }
}

void export_hud(race::DatFile &dat, const fs::path &out) {
    std::vector<std::size_t> resources;
    for (std::size_t id = 198U; id <= 226U; ++id) resources.push_back(id);
    for (std::size_t id = 229U; id <= 242U; ++id) resources.push_back(id);
    for (const auto id : resources) {
        try {
            const auto blob = dat.read(id, 1U << 20U, "HUD sprite");
            const auto sprite = formats::decode_hud_sprite(blob);
            if (!sprite) continue;
            std::vector<std::uint8_t> bytes;
            // Codes 1..7 count eighths of background, 8 is solid (hud_draw_sprite).
            for (const auto c : sprite->coverage)
                bytes.push_back(static_cast<std::uint8_t>(c == 0U   ? 0U
                                                          : c >= 8U ? 255U
                                                                    : (8U - c) * 255U / 8U));
            write_pnm(out / ("hud/" + std::to_string(id) + ".pgm"), sprite->width, sprite->height,
                      1U, bytes);
        } catch (const std::exception &) {
        }
    }
    if (const auto strip = formats::decode_hud_image(dat.read(227U, 1U << 20U, "status strip")))
        write_rgb565(out / "hud/227_strip.ppm", strip->width, strip->height, strip->pixels);
    if (const auto set = formats::decode_hud_image_set(dat.read(228U, 1U << 20U, "health")))
        for (std::size_t i = 0; i < set->size(); ++i)
            write_rgb565(out / ("hud/228_health_" + std::to_string(i) + ".ppm"), (*set)[i].width,
                         (*set)[i].height, (*set)[i].pixels);
}

} // namespace

int main(int argc, char **argv) try {
    if (argc < 3) {
        std::cerr << "usage: mcr_hd_export OUT COURSE [MODEL VARIANT] | OUT overview\n";
        return 2;
    }
    const race::Options options;
    race::DatFile dat(options.dat_path);
    const fs::path out = argv[1];
    if (std::string(argv[2]) == "overview") {
        for (std::size_t id = 0; id < 35U; ++id) export_map(dat, id, out, true);
        return 0;
    }
    export_map(dat, std::stoul(argv[2]), out, false);
    if (argc >= 5) export_vehicle(dat, std::stoul(argv[3]), std::stoi(argv[4]), options, out);
    const race::RaceSprites sprites(dat);
    export_bank(out / "sprites/fire24", sprites.fire_sprite_bank);
    export_bank(out / "sprites/spark", sprites.spark_sprite_bank);
    export_bank(out / "sprites/low_health", sprites.low_health_sprite_bank);
    export_bank(out / "sprites/lamp", sprites.lamp_sprite_bank);
    export_hud(dat, out);
} catch (const std::exception &error) {
    std::cerr << "mcr_hd_export: " << error.what() << '\n';
    return 1;
}
