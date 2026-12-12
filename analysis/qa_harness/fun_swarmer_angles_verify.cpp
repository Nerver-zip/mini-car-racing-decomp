// Compare native subtype-0 angle words with the captured Original scene.
#include "mcr/render/fun_projectile_visual.hpp"
#include <bit>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>

static std::vector<char> read(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("missing capture");
    return {std::istreambuf_iterator<char>(file), {}};
}
static std::uint32_t u32(const std::vector<char>& data, std::size_t offset) {
    if (offset + 4U > data.size()) throw std::runtime_error("truncated capture");
    std::uint32_t value; std::memcpy(&value, data.data() + offset, 4U); return value;
}
static std::int16_t i16(const std::vector<char>& data, std::size_t offset) {
    if (offset + 2U > data.size()) throw std::runtime_error("truncated record");
    std::int16_t value; std::memcpy(&value, data.data() + offset, 2U); return value;
}
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    try {
        const std::filesystem::path root(argv[1]);
        std::size_t compared = 0, mismatch = 0;
        for (const auto tick : {504U, 510U, 516U, 522U, 528U}) {
            const std::string suffix = "000" + std::to_string(tick) + ".bin";
            const auto scene = read(root / ("scene_sprites_" + suffix));
            const auto records = read(root / ("scene_records_" + suffix));
            const auto count = u32(scene, 4U), base = u32(scene, 8U);
            const std::size_t manager = 12U + count * 28U;
            if (u32(scene, 0U) != tick || u32(scene, manager + 0x60b8U) != 6U ||
                scene.size() != manager + 0x60bcU || records.size() < 8U * 44U)
                throw std::runtime_error("unexpected scene");
            if (static_cast<unsigned char>(scene[manager + 5U * 56U + 5U]) != 1U)
                throw std::runtime_error("Swarmer is not ground following");
            for (std::size_t i = 0; i < 6U; ++i) {
                const auto record = (i + 2U) * 44U;
                if (u32(records, record) != base + i * 48U) throw std::runtime_error("slot mismatch");
                const auto shot = manager + 0x2f8U + i * 48U;
                const auto f = [&](std::size_t offset) { return std::bit_cast<float>(u32(scene, shot + offset)); };
                const auto result = mcr::render::original_weapon_mesh_angles(
                    {f(12U), f(16U), f(20U)}, true, f(32U));
                if (!result) throw std::runtime_error("angle calculation rejected input");
                for (std::size_t axis = 0; axis < 3U; ++axis)
                    mismatch += (*result)[axis] != i16(records, record + 24U + 2U * axis);
                ++compared;
            }
        }
        std::cout << "records=" << compared << " angle_words=" << compared * 3U
                  << " mismatches=" << mismatch << '\n';
        return compared == 30U && mismatch == 0U ? 0 : 1;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 2; }
}
