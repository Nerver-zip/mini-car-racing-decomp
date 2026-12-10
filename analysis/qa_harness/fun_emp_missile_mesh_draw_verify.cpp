// Compare native mode-1 mesh projection with isolated r152 Original EMP Missile draws.
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/destruction_effect.hpp"
#include "mcr/render/material_diagnostic.hpp"
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

static std::vector<char> read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read " + path.string());
    return {std::istreambuf_iterator<char>(in), {}};
}
template <typename T> static T at(const std::vector<char>& data, std::size_t off) {
    if (off + sizeof(T) > data.size()) throw std::runtime_error("truncated capture");
    T v; std::memcpy(&v, data.data() + off, sizeof v); return v;
}
int main(int argc, char** argv) try {
    if (argc != 2) throw std::runtime_error("usage: verifier <r156 qa-io>");
    const std::filesystem::path root(argv[1]);
    const auto draws = read(root / "fun_emp_missile_mesh_pixels.bin");
    constexpr std::size_t stride = 20 + 0x2e8 + 640 * 220 * 4;
    if (draws.size() != 4 * stride) throw std::runtime_error("invalid draw data");
    unsigned pixel_mismatch = 0, changed = 0;
    unsigned compared = 0, normal_mismatch = 0, visible_count = 0, depth_mismatch = 0, light_mismatch = 0, color_mismatch = 0, visible_mismatch = 0;
    for (std::size_t draw = 0; draw < 4; ++draw) {
        const auto offset = draw * stride;
        const auto tick = at<std::uint32_t>(draws, offset);
        const auto object = offset + 20;
        const auto name = std::string("destruction_geometry_000") + std::to_string(tick) +
            "_4_" + std::to_string(draw % 2) + ".bin";
        const auto geo = read(root / name);
        if ((tick != 504 && tick != 510) || at<std::uint32_t>(geo, 0) != 0x3147444d ||
            at<std::uint32_t>(geo, 20) != 33) throw std::runtime_error("invalid geometry");
        std::array<std::int32_t, 12> matrix{};
        for (std::size_t row = 0; row < 3; ++row)
            for (std::size_t col = 0; col < 4; ++col)
                matrix[row * 4 + col] = mcr::render::native_projection_coefficient_to_8_8(
                    at<float>(draws, object + 0x204 + 4 * (row * 4 + col)));
        std::array<std::array<std::int32_t, 3>, 33> points{};
        for (std::size_t i = 0; i < points.size(); ++i)
            for (std::size_t j = 0; j < 3; ++j)
                points[i][j] = at<std::int32_t>(geo, 36 + i * 28 + j * 4);
        const auto projected = mcr::render::project_original_weapon_mesh_mode1(points, matrix);
        if (!projected) throw std::runtime_error("projection rejected");
        const auto screen_x = at<std::int32_t>(draws, object + 0xc);
        const auto screen_y = at<std::int32_t>(draws, object + 0x10);
        if (screen_x + projected->bounds_origin[0] / 2 != at<std::int32_t>(draws, object + 0x144) ||
            screen_y + projected->bounds_origin[1] != at<std::int32_t>(draws, object + 0x148))
            throw std::runtime_error("bounds mismatch draw " + std::to_string(draw));
        std::array<std::int32_t, 12> orient{};
        for (std::size_t j = 0; j < 12; ++j)
            orient[j] = mcr::render::native_projection_coefficient_to_8_8(at<float>(draws, object + 0x244 + 4*j));
        std::array<std::int32_t, 3> light{};
        for (std::size_t j = 0; j < 3; ++j) light[j] = at<std::int32_t>(draws, object + 0x128 + 4*j);
        auto base = at<std::uint32_t>(draws, object + 0x40);
        std::vector<mcr::render::OriginalWeaponMeshFace> native_faces;
        unsigned visible = 0;
        for (std::size_t f=0; f<46; ++f) {
            const std::size_t o=36+33*28+f*52;
            const auto n = at<std::uint8_t>(geo,o+43);
            std::array<std::size_t, 4> indices{};
            for (std::size_t j=0;j<n;++j) {auto ptr=at<std::uint32_t>(geo,o+j*4); if(ptr<base || (ptr-base)%28 || (ptr-base)/28>=33) throw std::runtime_error("bad vertex ref"); indices[j]=(ptr-base)/28;}
            mcr::render::OriginalWeaponMeshFace native_face;
            native_face.corner_count=n;
            for (std::size_t j=0;j<n;++j) native_face.vertices[j]=static_cast<std::uint16_t>(indices[j]);
            native_face.color={std::uint8_t(at<std::uint8_t>(geo,o+40)<<3),std::uint8_t(at<std::uint8_t>(geo,o+41)<<2),std::uint8_t(at<std::uint8_t>(geo,o+42)<<3)};
            native_face.flags=at<std::uint8_t>(geo,36+33*28+46*52+f);
            native_faces.push_back(native_face);
            auto normal = mcr::render::destruction_mesh_face_normal(points[indices[0]],points[indices[1]],points[indices[2]]);
            std::array<std::int8_t,3> observed{};
            for (std::size_t j=0;j<3;++j) observed[j]=at<std::int8_t>(geo,o+46+j);
            if(normal!=observed) ++normal_mismatch;
            auto facing=std::int64_t(normal[0])*orient[8]+std::int64_t(normal[1])*orient[9]+std::int64_t(normal[2])*orient[10];
            if(facing<0) continue;
            ++visible; ++visible_count;
            std::array<std::int32_t,4> depths{};for(std::size_t j=0;j<n;++j) depths[j]=projected->vertices[indices[j]][2];
            if(mcr::render::destruction_face_depth_average(depths,n)!=at<std::int32_t>(geo,o+16)) ++depth_mismatch;
            auto level=mcr::render::native_face_light_level(normal,orient,light);
            if(level!=at<std::uint8_t>(geo,o+45)) ++light_mismatch;
            auto fmt=mcr::render::observed_wine_rgb565_pixel_format();
            std::array<std::uint8_t,3> rgb{std::uint8_t(at<std::uint8_t>(geo,o+40)<<3),std::uint8_t(at<std::uint8_t>(geo,o+41)<<2),std::uint8_t(at<std::uint8_t>(geo,o+42)<<3)};
            auto color=mcr::render::pack_native_rgb_to_16(fmt,mcr::render::expand_native_face_color(fmt,rgb,level));
            if(color!=at<std::uint16_t>(geo,o+36)) ++color_mismatch;
        }
        if(visible!=at<std::uint32_t>(geo,24)) ++visible_mismatch;
        const auto records=read(root/(std::string("scene_records_000")+std::to_string(tick)+".bin"));
        std::array<std::int16_t,3> angles{}; for(int j=0;j<3;++j) angles[j]=at<std::int16_t>(records,2*44+24+j*2);
        std::array<float,16> base_projection{}, base_orientation{};
        constexpr std::array<std::uint32_t, 16> view_bits{{
            0x41c71f0cU, 0x41c71f0cU, 0U, 0U, 0xc0752c2cU, 0x40752c2cU, 0x416e27dcU, 0U,
            0x413b1cdfU, 0xc13b1cdfU, 0x40c0a031U, 0U, 0U, 0U, 0U, 0x3f800000U}};
        constexpr std::array<std::uint32_t, 16> orientation_bits{{
            0x3f3504f3U, 0x3f3504f3U, 0U, 0U, 0xbe77a627U, 0x3e77a627U, 0x3f708fb2U, 0U,
            0x3f2a1a3fU, 0xbf2a1a3fU, 0x3eaf1d44U, 0U, 0U, 0U, 0U, 0x3f800000U}};
        std::array<float, 16> native_view{};
        for (std::size_t j = 0; j < 16; ++j) {
            native_view[j] = std::bit_cast<float>(view_bits[j]);
            base_orientation[j] = std::bit_cast<float>(orientation_bits[j]);
        }
        base_projection = mcr::render::original_weapon_mesh_view_basis(native_view, 1.4F);
        const auto composed=mcr::render::destruction_mesh_instance_matrix(base_projection,1.,angles);
        const auto oriented=mcr::render::destruction_mesh_instance_matrix(base_orientation,1.,angles);
        for(int j=0;j<12;++j){matrix[j]=mcr::render::native_projection_coefficient_to_8_8(static_cast<float>(composed[j]));orient[j]=mcr::render::native_projection_coefficient_to_8_8(static_cast<float>(oriented[j]));}
        std::vector<std::uint16_t> result(640*220);
        for(std::size_t i=0;i<result.size();++i) result[i]=at<std::uint16_t>(draws,object+0x2e8+i*2);
        if(!mcr::render::rasterize_original_flat_weapon_mesh_mode1(result,640,220,points,native_faces,matrix,orient,light,{screen_x,screen_y}))
            throw std::runtime_error("native raster rejected captured draw");
        const auto after=object+0x2e8+640*220*2;
        for(std::size_t i=0;i<result.size();++i) {
            const auto before=at<std::uint16_t>(draws,object+0x2e8+i*2);
            const auto original=at<std::uint16_t>(draws,after+i*2);
            changed+=before!=original; pixel_mismatch+=result[i]!=original;
        }

        for (std::size_t i = 0; i < points.size(); ++i)
            for (std::size_t j = 0; j < 3; ++j) {
                if (projected->vertices[i][j] != at<std::int32_t>(geo, 36 + i * 28 + 12 + j * 4))
                    throw std::runtime_error("vertex mismatch draw " + std::to_string(draw) + " vertex " + std::to_string(i));
                ++compared;
            }
    }
    std::cout << "draws=4 vertices=132 coordinate_words=" << compared << " mismatches=0\n";
    std::cout << "normals_mismatch=" << normal_mismatch << " visible=" << visible_count << " visible_count_mismatch=" << visible_mismatch << " depth_mismatch=" << depth_mismatch << " light_mismatch=" << light_mismatch << " color_mismatch=" << color_mismatch << "\n";
    std::cout << "changed_original_pixels=" << changed << " framebuffer_pixel_mismatches=" << pixel_mismatch << "\n";
    if (normal_mismatch || visible_mismatch || depth_mismatch || light_mismatch || color_mismatch || pixel_mismatch || changed != 166) return 1;
    return 0;
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
