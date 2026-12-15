#include "mcr/formats/asphalt_duell_profile.hpp"

#include "mcr/core/vehicle_catalog.hpp"

#include <algorithm>

namespace mcr::formats {
namespace {

[[nodiscard]] std::uint32_t read_u32_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    const auto b0 = std::to_integer<std::uint32_t>(bytes[offset]);
    const auto b1 = std::to_integer<std::uint32_t>(bytes[offset + 1]);
    const auto b2 = std::to_integer<std::uint32_t>(bytes[offset + 2]);
    const auto b3 = std::to_integer<std::uint32_t>(bytes[offset + 3]);
    return b0 | (b1 << 8U) | (b2 << 16U) | (b3 << 24U);
}

[[nodiscard]] std::int32_t read_i32_le(std::span<const std::byte> bytes,
                                       std::size_t offset) noexcept {
    return static_cast<std::int32_t>(read_u32_le(bytes, offset));
}

void write_u32_le(std::span<std::byte> bytes, std::size_t offset,
                  std::uint32_t value) noexcept {
    for (std::size_t i = 0U; i < 4U; ++i)
        bytes[offset + i] =
            static_cast<std::byte>((value >> (8U * i)) & 0xffU);
}

constexpr std::size_t volume_offset = 0x0aU;
constexpr std::size_t pilot_offset = 0x0bU;
constexpr std::size_t binding_offset = 0x11U;
constexpr std::size_t binding_stride = 12U;
constexpr std::size_t record_emblem_offset = 0x7dU;
constexpr std::size_t record_league_offset = 0x7eU;
constexpr std::size_t record_difficulty_offset = 0x7fU;
constexpr std::size_t record_next_driver_offset = 0x80U;
constexpr std::size_t record_money_offset = 0x84U;
constexpr std::size_t record_driver_id_offset = 0xa4U;
constexpr std::size_t record_car_offset = 0xc4U;
constexpr std::size_t record_car_size = 0x40U;
constexpr std::size_t record_order_offset = 0x2c4U;
static_assert(record_order_offset + 8U * 4U ==
              asphalt_duell_profile_record_size);

[[nodiscard]] constexpr bool in_range(std::int32_t value, std::int32_t low,
                                      std::int32_t high) noexcept {
    return value >= low && value <= high;
}

[[nodiscard]] bool valid_item(const AsphaltDuellSavedItem& item,
                              std::int32_t last_id, std::int32_t max_level = 5) noexcept {
    return in_range(item.id, -1, last_id) && in_range(item.level, 0, max_level);
}

[[nodiscard]] bool valid_car(const AsphaltDuellSavedCar& car, bool cpu) noexcept {
    const auto rear_limit = cpu ? vehicle_catalog::cpu_rear_limit(car.back.id) : 5U;
    return in_range(car.model, 0, 7) && in_range(car.emblem, 0, 12) &&
           in_range(car.armor, 0, 5) && in_range(car.special, -1, 1) &&
           in_range(car.tires, 0, 5) && in_range(car.motor, 0, 5) &&
           std::all_of(car.front.begin(), car.front.end(),
                       [](const auto& item) { return valid_item(item, 8); }) &&
           valid_item(car.back, 4, static_cast<std::int32_t>(rear_limit)) &&
           valid_item(car.extra, 1);
}

[[nodiscard]] bool valid_championship(
    const AsphaltDuellSavedChampionship& save) noexcept {
    if (save.league == 0U || save.league > 7U || save.difficulty > 2U ||
        save.next_driver > 64U)
        return false;
    for (std::size_t i = 0; i < save.cars.size(); ++i) {
        if (save.money[i] < 0 || !in_range(save.driver_ids[i], -1, 63) ||
            !in_range(save.order[i], 0, 7) ||
            !valid_car(save.cars[i], i != 0 && save.driver_ids[i] >= 0))
            return false;
    }
    return true;
}

[[nodiscard]] constexpr std::size_t record_start(std::size_t slot) noexcept {
    return asphalt_duell_profile_record_offset +
           slot * asphalt_duell_profile_record_size;
}

[[nodiscard]] constexpr std::size_t holder_start(std::size_t course) noexcept {
    return asphalt_duell_profile_tick_table_offset +
           course * asphalt_duell_profile_holder_size;
}

[[nodiscard]] std::size_t tick_start(std::size_t course) noexcept {
    const auto index = asphalt_duell_profile_tick_index(
        asphalt_duell_profile_course_selector(course));
    return asphalt_duell_profile_tick_table_offset +
           static_cast<std::size_t>(index) * 4U;
}

[[nodiscard]] std::string read_name(std::span<const std::byte> field) {
    std::string name;
    for (const auto byte : field) {
        if (byte == std::byte{0}) break;
        name.push_back(static_cast<char>(byte));
    }
    return name;
}

// Copies at most size-1 characters and zero-fills the rest of the field.
void write_name(std::span<std::byte> field, std::string_view name) noexcept {
    std::fill(field.begin(), field.end(), std::byte{0});
    const auto count = std::min(name.size(), field.size() - 1U);
    for (std::size_t i = 0U; i < count; ++i)
        field[i] = static_cast<std::byte>(name[i]);
}

} // namespace

AsphaltDuellSaveFile AsphaltDuellSaveFile::defaults(
    std::uint8_t language) noexcept {
    AsphaltDuellSaveFile file;
    std::span<std::byte> bytes{file.bytes_};
    write_u32_le(bytes, 0U, 1U);
    write_u32_le(bytes, 4U, 1U);
    bytes[8U] = std::byte{1};
    bytes[9U] = std::byte{language};
    bytes[volume_offset] = std::byte{100};
    for (std::size_t i = 0U; i < 4U; ++i)
        bytes[pilot_offset + i] = std::byte{0xff};
    // FUN_004507c0: 160 zeroed holder dwords followed by forty -1 ticks.
    for (std::size_t i = 160U; i < asphalt_duell_profile_tick_count; ++i)
        write_u32_le(bytes, asphalt_duell_profile_tick_table_offset + i * 4U,
                     0xffffffffU);
    for (std::size_t slot = 0U; slot < asphalt_duell_profile_record_count;
         ++slot)
        bytes[record_start(slot) + record_emblem_offset] = std::byte{0xff};
    write_u32_le(bytes, asphalt_duell_profile_version_offset,
                 asphalt_duell_profile_version);
    return file;
}

std::optional<AsphaltDuellSaveFile> AsphaltDuellSaveFile::load(
    std::span<const std::byte> bytes) noexcept {
    if (bytes.size() != asphalt_duell_profile_size ||
        read_u32_le(bytes, asphalt_duell_profile_version_offset) !=
            asphalt_duell_profile_version)
        return std::nullopt;
    AsphaltDuellSaveFile file;
    std::copy(bytes.begin(), bytes.end(), file.bytes_.begin());
    return file;
}

std::uint32_t AsphaltDuellSaveFile::antialiasing() const noexcept {
    return read_u32_le(bytes_, 0U);
}

void AsphaltDuellSaveFile::set_antialiasing(std::uint32_t level) noexcept {
    write_u32_le(bytes_, 0U, std::min(level, 2U));
}

bool AsphaltDuellSaveFile::alpha_shadows() const noexcept {
    return read_u32_le(bytes_, 4U) != 1U;
}

void AsphaltDuellSaveFile::set_alpha_shadows(bool enabled) noexcept {
    write_u32_le(bytes_, 4U, enabled ? 2U : 1U);
}

std::uint8_t AsphaltDuellSaveFile::volume() const noexcept {
    return std::to_integer<std::uint8_t>(bytes_[volume_offset]);
}

void AsphaltDuellSaveFile::set_volume(std::uint8_t volume) noexcept {
    bytes_[volume_offset] =
        static_cast<std::byte>(std::min<std::uint8_t>(volume, 100U));
}

std::optional<std::size_t>
AsphaltDuellSaveFile::pilot_index() const noexcept {
    const auto slot = std::to_integer<std::size_t>(bytes_[pilot_offset]);
    if (slot >= asphalt_duell_profile_record_count) return std::nullopt;
    return slot;
}

std::optional<std::size_t>
AsphaltDuellSaveFile::selected_driver() const noexcept {
    const auto slot = pilot_index();
    if (!slot || *slot >= driver_count()) return std::nullopt;
    return slot;
}

void AsphaltDuellSaveFile::select_driver(
    std::optional<std::size_t> slot) noexcept {
    bytes_[pilot_offset] = slot && *slot < asphalt_duell_profile_record_count
                               ? static_cast<std::byte>(*slot)
                               : std::byte{0xff};
}

std::optional<std::size_t> AsphaltDuellSaveFile::local_player(
    std::size_t player) const noexcept {
    if (player == 0U || player > 3U) return std::nullopt;
    const auto slot =
        std::to_integer<std::size_t>(bytes_[pilot_offset + player]);
    if (slot >= asphalt_duell_profile_record_count) return std::nullopt;
    return slot;
}

void AsphaltDuellSaveFile::set_local_player(
    std::size_t player, std::optional<std::size_t> slot) noexcept {
    if (player == 0U || player > 3U) return;
    bytes_[pilot_offset + player] =
        slot && *slot < asphalt_duell_profile_record_count
            ? static_cast<std::byte>(*slot)
            : std::byte{0xff};
}

std::size_t AsphaltDuellSaveFile::driver_count() const noexcept {
    std::size_t count = 0U;
    while (count < asphalt_duell_profile_record_count &&
           bytes_[record_start(count)] != std::byte{0})
        ++count;
    return count;
}

std::string AsphaltDuellSaveFile::driver_name(std::size_t slot) const {
    if (slot >= driver_count()) return {};
    return read_name(std::span<const std::byte>{bytes_}.subspan(
        record_start(slot), asphalt_duell_profile_name_capacity));
}

std::uint8_t AsphaltDuellSaveFile::emblem(std::size_t slot) const noexcept {
    if (slot >= driver_count()) return 0xffU;
    return std::to_integer<std::uint8_t>(
        bytes_[record_start(slot) + record_emblem_offset]);
}

bool AsphaltDuellSaveFile::set_emblem(std::size_t slot,
                                      std::uint8_t value) noexcept {
    if (slot >= driver_count()) return false;
    bytes_[record_start(slot) + record_emblem_offset] =
        static_cast<std::byte>(value);
    return true;
}

bool AsphaltDuellSaveFile::has_championship(std::size_t slot) const noexcept {
    return slot < driver_count() &&
           bytes_[record_start(slot) + record_league_offset] != std::byte{0};
}

std::optional<AsphaltDuellSavedChampionship>
AsphaltDuellSaveFile::championship(std::size_t slot) const noexcept {
    if (!has_championship(slot)) return std::nullopt;
    const auto record = std::span<const std::byte>{bytes_}.subspan(
        record_start(slot), asphalt_duell_profile_record_size);
    AsphaltDuellSavedChampionship save;
    save.league =
        std::to_integer<std::uint8_t>(record[record_league_offset]);
    save.difficulty =
        std::to_integer<std::uint8_t>(record[record_difficulty_offset]);
    save.next_driver = read_u32_le(record, record_next_driver_offset);
    for (std::size_t i = 0U; i < save.cars.size(); ++i) {
        save.money[i] = read_i32_le(record, record_money_offset + 4U * i);
        save.driver_ids[i] =
            read_i32_le(record, record_driver_id_offset + 4U * i);
        save.order[i] = read_i32_le(record, record_order_offset + 4U * i);
        const auto start = record_car_offset + record_car_size * i;
        const auto word = [&](std::size_t index) {
            return read_i32_le(record, start + 4U * index);
        };
        const auto item = [&](std::size_t index) {
            return AsphaltDuellSavedItem{word(index), word(index + 1U)};
        };
        save.cars[i] = {word(0U), word(1U), word(2U), word(3U), word(4U),
                        word(5U), {item(6U), item(8U), item(10U)}, item(12U),
                        item(14U)};
    }
    if (!valid_championship(save)) return std::nullopt;
    return save;
}

bool AsphaltDuellSavedChampionship::valid() const noexcept {
    return valid_championship(*this);
}

bool AsphaltDuellSaveFile::set_championship(
    std::size_t slot, const AsphaltDuellSavedChampionship& save) noexcept {
    if (slot >= driver_count() || !valid_championship(save)) return false;
    auto record = std::span{bytes_}.subspan(record_start(slot),
                                           asphalt_duell_profile_record_size);
    record[record_league_offset] = static_cast<std::byte>(save.league);
    record[record_difficulty_offset] = static_cast<std::byte>(save.difficulty);
    write_u32_le(record, record_next_driver_offset, save.next_driver);
    // 0x41c1cc..0x41c1ff transposes 8 participant rows into separate
    // arrays. The 16 car words are contiguous within each row.
    for (std::size_t i = 0; i < save.cars.size(); ++i) {
        write_u32_le(record, record_money_offset + 4U * i,
                     static_cast<std::uint32_t>(save.money[i]));
        write_u32_le(record, record_driver_id_offset + 4U * i,
                     static_cast<std::uint32_t>(save.driver_ids[i]));
        write_u32_le(record, record_order_offset + 4U * i,
                     static_cast<std::uint32_t>(save.order[i]));
        const auto& c = save.cars[i];
        const std::array words{
            c.model, c.emblem, c.armor, c.special, c.tires, c.motor,
            c.front[0].id, c.front[0].level, c.front[1].id, c.front[1].level,
            c.front[2].id, c.front[2].level, c.back.id, c.back.level,
            c.extra.id, c.extra.level};
        static_assert(words.size() * 4U == record_car_size);
        const auto start = record_car_offset + record_car_size * i;
        for (std::size_t j = 0; j < words.size(); ++j)
            write_u32_le(record, start + 4U * j, static_cast<std::uint32_t>(words[j]));
    }
    return true;
}

bool AsphaltDuellSaveFile::erase_championship(std::size_t slot) noexcept {
    if (!has_championship(slot)) return false;
    bytes_[record_start(slot) + record_league_offset] = std::byte{0};
    return true;
}

std::optional<std::size_t> AsphaltDuellSaveFile::add_driver(
    std::string_view name) noexcept {
    const auto slot = driver_count();
    if (slot >= asphalt_duell_profile_record_count || name.empty() ||
        name.front() == '\0')
        return std::nullopt;
    const auto record = std::span<std::byte>{bytes_}.subspan(
        record_start(slot), asphalt_duell_profile_record_size);
    std::fill(record.begin(), record.end(), std::byte{0});
    write_name(record.first(asphalt_duell_profile_name_capacity), name);
    record[record_emblem_offset] = std::byte{0xff};
    set_bindings(slot, asphalt_duell_default_bindings);
    return slot;
}

bool AsphaltDuellSaveFile::rename_driver(std::size_t slot,
                                         std::string_view name) noexcept {
    if (slot >= driver_count() || name.empty() || name.front() == '\0')
        return false;
    write_name(std::span<std::byte>{bytes_}.subspan(
                   record_start(slot), asphalt_duell_profile_name_capacity),
               name);
    return true;
}

bool AsphaltDuellSaveFile::blank_record(std::size_t slot) noexcept {
    if (slot < driver_count() || slot >= asphalt_duell_profile_record_count)
        return false;
    const auto record = std::span<std::byte>{bytes_}.subspan(
        record_start(slot), asphalt_duell_profile_record_size);
    std::fill(record.begin(), record.end(), std::byte{0});
    return true;
}

bool AsphaltDuellSaveFile::delete_driver(std::size_t slot) noexcept {
    const auto count = driver_count();
    if (slot >= count) return false;
    const auto begin = bytes_.begin();
    const auto at = [begin](std::size_t offset) {
        return begin + static_cast<std::ptrdiff_t>(offset);
    };
    std::copy(at(record_start(slot + 1U)), at(record_start(count)),
              at(record_start(slot)));
    // The vacated record is zeroed completely, emblem byte included
    // (FUN_00440200/00440230); only the default buffer holds 0xff there.
    const auto last = record_start(count - 1U);
    std::fill(at(last), at(last + asphalt_duell_profile_record_size),
              std::byte{0});
    // The pilot byte is left alone, even when it now names an empty record
    // (0x440200..0x44029e does not touch +0xb; observed after a deletion).
    return true;
}

std::optional<AsphaltDuellBindings> AsphaltDuellSaveFile::bindings(
    std::size_t slot) const noexcept {
    if (slot >= driver_count()) return std::nullopt;
    AsphaltDuellBindings codes{};
    for (std::size_t i = 0U; i < codes.size(); ++i)
        codes[i] = read_u32_le(bytes_, record_start(slot) + binding_offset +
                                           i * binding_stride + 4U);
    return codes;
}

bool AsphaltDuellSaveFile::set_bindings(
    std::size_t slot, const AsphaltDuellBindings& codes) noexcept {
    if (slot >= driver_count()) return false;
    for (std::size_t i = 0U; i < codes.size(); ++i) {
        const auto entry =
            record_start(slot) + binding_offset + i * binding_stride;
        // Each captured entry is {4 (keyboard device), code, 1}.
        write_u32_le(bytes_, entry, 4U);
        write_u32_le(bytes_, entry + 4U, codes[i]);
        write_u32_le(bytes_, entry + 8U, 1U);
    }
    return true;
}

std::int32_t AsphaltDuellSaveFile::course_ticks(
    std::size_t course) const noexcept {
    if (course >= asphalt_duell_profile_course_count) return -1;
    return read_i32_le(bytes_, tick_start(course));
}

std::string AsphaltDuellSaveFile::course_holder(std::size_t course) const {
    if (course >= asphalt_duell_profile_course_count) return {};
    return read_name(std::span<const std::byte>{bytes_}.subspan(
        holder_start(course), asphalt_duell_profile_holder_size));
}

bool AsphaltDuellSaveFile::record_course_time(
    std::size_t course, std::int32_t ticks, std::string_view driver) noexcept {
    if (course >= asphalt_duell_profile_course_count) return false;
    const auto previous = course_ticks(course);
    if (ticks >= previous && previous > 0) return false;
    write_u32_le(bytes_, tick_start(course), static_cast<std::uint32_t>(ticks));
    write_name(std::span<std::byte>{bytes_}.subspan(
                   holder_start(course), asphalt_duell_profile_holder_size),
               driver);
    return true;
}

std::optional<std::int32_t> AsphaltDuellProfile::tick(
    std::size_t index) const noexcept {
    if (index >= ticks.size()) return std::nullopt;
    return ticks[index];
}

std::int64_t asphalt_duell_profile_tick_index(
    std::int32_t selector) noexcept {
    // x86 IDIV truncates toward zero; the original adds the sign bit after
    // the magic-number shift to reproduce that truncation.
    const auto quotient = static_cast<std::int64_t>(selector) / 10;
    const auto remainder = static_cast<std::int64_t>(selector) % 10;
    return (quotient + 0x20) * 5 + remainder;
}

std::int32_t asphalt_duell_profile_course_selector(
    std::size_t course_id) noexcept {
    const auto row = course_id / 5U;
    const auto slot = course_id % 5U;
    return static_cast<std::int32_t>(10U * row + slot);
}

std::optional<std::int32_t> asphalt_duell_profile_course_tick(
    const AsphaltDuellProfile& profile, std::size_t course_id) noexcept {
    if (course_id >= asphalt_duell_profile_course_count) return std::nullopt;
    const auto selector = asphalt_duell_profile_course_selector(course_id);
    const auto index = asphalt_duell_profile_tick_index(selector);
    if (index < 0 ||
        static_cast<std::uint64_t>(index) >= profile.ticks.size()) {
        return std::nullopt;
    }
    return profile.ticks[static_cast<std::size_t>(index)];
}

std::optional<int> asphalt_duell_profile_best_centis(
    const AsphaltDuellProfile& profile, std::size_t course_id) noexcept {
    const auto tick = asphalt_duell_profile_course_tick(profile, course_id);
    if (!tick || *tick < 0) return std::nullopt;
    return static_cast<int>(static_cast<std::int64_t>(*tick) * 100 / 120);
}

AsphaltDuellProfileParseResult parse_asphalt_duell_profile(
    std::span<const std::byte> bytes) noexcept {
    if (bytes.size() < asphalt_duell_profile_size) {
        return AsphaltDuellProfileError{
            AsphaltDuellProfileErrorCode::too_small, 0U};
    }
    const auto version =
        read_u32_le(bytes, asphalt_duell_profile_version_offset);
    if (version != asphalt_duell_profile_version) {
        return AsphaltDuellProfileError{
            AsphaltDuellProfileErrorCode::unsupported_version, version};
    }

    AsphaltDuellProfile profile;
    profile.version = version;
    for (std::size_t i = 0; i < asphalt_duell_profile_tick_count; ++i) {
        profile.ticks[i] = read_i32_le(
            bytes, asphalt_duell_profile_tick_table_offset + i * 4U);
    }
    return profile;
}

} // namespace mcr::formats
