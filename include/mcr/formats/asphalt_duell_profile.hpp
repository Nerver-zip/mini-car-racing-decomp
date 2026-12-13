#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>

namespace mcr::formats {

// The pinned game loads %WindowsDirectory%\AsphaltDuell.ini as a single
// 0x1a54-byte buffer (FUN_0044fdf0). FUN_0044ed20 returns the buffer base
// DAT_0046f1f8; FUN_0044ed30 returns DAT_0046f208, i.e. base + 0x10. The HUD
// best-time lookup therefore indexes a 200-entry signed tick table starting at
// file offset 0x10, not offset 0.
inline constexpr std::size_t asphalt_duell_profile_size = 0x1a54U;
inline constexpr std::size_t asphalt_duell_profile_tick_table_offset = 0x10U;
inline constexpr std::size_t asphalt_duell_profile_tick_count = 200U;
inline constexpr std::size_t asphalt_duell_profile_version_offset = 0x1a50U;
inline constexpr std::uint32_t asphalt_duell_profile_version = 2U;
inline constexpr std::size_t asphalt_duell_profile_record_offset = 0x330U;
inline constexpr std::size_t asphalt_duell_profile_record_size = 0x2e4U;
inline constexpr std::size_t asphalt_duell_profile_record_count = 8U;
inline constexpr std::size_t asphalt_duell_profile_course_count = 35U;

struct AsphaltDuellProfile {
    std::array<std::int32_t, asphalt_duell_profile_tick_count> ticks{};
    std::uint32_t version{};

    // Negative entries mean "no record" in the original (FUN_0043bc50).
    [[nodiscard]] std::optional<std::int32_t> tick(
        std::size_t index) const noexcept;
};

enum class AsphaltDuellProfileErrorCode {
    too_small,
    unsupported_version,
};

struct AsphaltDuellProfileError {
    AsphaltDuellProfileErrorCode code{};
    std::uint32_t version{};
};

using AsphaltDuellProfileParseResult =
    std::variant<AsphaltDuellProfile, AsphaltDuellProfileError>;

// Exact HUD record index from FUN_0043bc50:
//   (selector / 10 + 0x20) * 5 + selector % 10
// where the caller supplies selector = 10 * league_row + stage_slot.
[[nodiscard]] std::int64_t asphalt_duell_profile_tick_index(
    std::int32_t selector) noexcept;

// Selector value computed by FUN_0041ac40 as 10*[+0x3054] + [+0x3058].
// The ordinary selector table maps league row 0..6 and stage slot 0..4 onto
// course IDs row*5+slot.
[[nodiscard]] std::int32_t asphalt_duell_profile_course_selector(
    std::size_t course_id) noexcept;

[[nodiscard]] std::optional<std::int32_t> asphalt_duell_profile_course_tick(
    const AsphaltDuellProfile& profile, std::size_t course_id) noexcept;

// FUN_0043bc50 converts the signed tick entry to centiseconds with
// entry * 100 / 120 and treats a negative entry as "no record".
[[nodiscard]] std::optional<int> asphalt_duell_profile_best_centis(
    const AsphaltDuellProfile& profile, std::size_t course_id) noexcept;

[[nodiscard]] AsphaltDuellProfileParseResult parse_asphalt_duell_profile(
    std::span<const std::byte> bytes) noexcept;

inline constexpr std::size_t asphalt_duell_profile_holder_size = 16U;
inline constexpr std::size_t asphalt_duell_profile_name_capacity = 17U;
inline constexpr std::size_t asphalt_duell_profile_binding_count = 9U;

// Keyboard codes (DirectInput scan codes) in file order.
using AsphaltDuellBindings =
    std::array<std::uint32_t, asphalt_duell_profile_binding_count>;

// Bindings found in every captured new driver record: right, up, left and down
// arrows, left Ctrl, left Shift, Caps Lock, Space and left Alt.
inline constexpr AsphaltDuellBindings asphalt_duell_default_bindings{
    0xcdU, 0xc8U, 0xcbU, 0xd0U, 0x1dU, 0x2aU, 0x3aU, 0x39U, 0x38U};

// Saved championship in a driver record, offsets +0x7e..+0x2e3
// (formats/ASPHALT-DUELL-PROFILE.md; written at RVA 0x1c130, read at 0x1c220).
inline constexpr std::size_t asphalt_duell_championship_participants = 8U;

// Installed item: id -1 is an empty slot.
struct AsphaltDuellSavedItem {
    std::int32_t id{-1};
    std::int32_t level{};
    bool operator==(const AsphaltDuellSavedItem&) const = default;
};

// One 0x40-byte car block.
struct AsphaltDuellSavedCar {
    std::int32_t model{};       // 0..7
    std::int32_t emblem{};      // 0..12
    std::int32_t armor{};       // level 0..5
    std::int32_t special{-1};   // -1, 0 Ram-Booster, 1 Active armor
    std::int32_t tires{};       // level 0..5
    std::int32_t motor{};       // level 0..5
    std::array<AsphaltDuellSavedItem, 3U> front{};  // weapon ids 0..8
    AsphaltDuellSavedItem back{};   // defense ids 0..4
    AsphaltDuellSavedItem extra{};  // 0 Jumpjets, 1 Nitro
    bool operator==(const AsphaltDuellSavedCar&) const = default;
};

struct AsphaltDuellSavedChampionship {
    std::uint8_t league{};      // 1..7; 0 means no saved championship
    std::uint8_t difficulty{};  // 0 Easy, 1 Medium, 2 Hard
    std::uint32_t next_driver{};  // cursor into the computer driver names
    // Participant 0 is the human driver (driver id -1).
    std::array<std::int32_t, asphalt_duell_championship_participants> money{};
    std::array<std::int32_t, asphalt_duell_championship_participants>
        driver_ids{};
    std::array<AsphaltDuellSavedCar, asphalt_duell_championship_participants>
        cars{};
    // Start-slot index per participant (copied to +0x337c).
    std::array<std::int32_t, asphalt_duell_championship_participants> order{};
    [[nodiscard]] bool valid() const noexcept;
    bool operator==(const AsphaltDuellSavedChampionship&) const = default;
};

// Read-modify-write view of the complete profile file. Bytes whose meaning has
// not been recovered are preserved exactly.
class AsphaltDuellSaveFile {
public:
    using Bytes = std::array<std::byte, asphalt_duell_profile_size>;

    // The buffer FUN_0044fdf0 builds when the file is missing or has another
    // version. `language` is header byte +9 (0 for the /s:0 launch).
    [[nodiscard]] static AsphaltDuellSaveFile defaults(
        std::uint8_t language = 1U) noexcept;
    // Requires the exact size and version 2.
    [[nodiscard]] static std::optional<AsphaltDuellSaveFile> load(
        std::span<const std::byte> bytes) noexcept;

    [[nodiscard]] const Bytes& bytes() const noexcept { return bytes_; }

    // Header dword +0: the anti-aliasing radio group, 0..2.
    [[nodiscard]] std::uint32_t antialiasing() const noexcept;
    void set_antialiasing(std::uint32_t level) noexcept;
    // Header dword +4: 2 when the alpha-shadow box is checked, otherwise 1.
    [[nodiscard]] bool alpha_shadows() const noexcept;
    void set_alpha_shadows(bool enabled) noexcept;
    // Header byte +0xa, 0..100.
    [[nodiscard]] std::uint8_t volume() const noexcept;
    void set_volume(std::uint8_t volume) noexcept;
    // Header byte +0xb: the single-player pilot and local player 1; -1 means
    // none.
    // Header byte +0xb as stored; it may name an empty record after a deletion.
    [[nodiscard]] std::optional<std::size_t> pilot_index() const noexcept;
    // The stored pilot, only when it names an existing driver.
    [[nodiscard]] std::optional<std::size_t> selected_driver() const noexcept;
    void select_driver(std::optional<std::size_t> slot) noexcept;
    // Header bytes +0xc..+0xe: local players 2..4 as signed record indices
    // (written at RVA 0x30b6c..0x30bae). `player` is 1..3; -1 reads as none.
    // The index is not changed when drivers are deleted.
    [[nodiscard]] std::optional<std::size_t> local_player(
        std::size_t player) const noexcept;
    void set_local_player(std::size_t player,
                          std::optional<std::size_t> slot) noexcept;

    // Drivers occupy the leading records; an empty name ends the list.
    [[nodiscard]] std::size_t driver_count() const noexcept;
    [[nodiscard]] std::string driver_name(std::size_t slot) const;
    // Appends a driver with default bindings (FUN_004402b0). Fails when all
    // eight records are used or the name is empty.
    [[nodiscard]] std::optional<std::size_t> add_driver(
        std::string_view name) noexcept;
    bool rename_driver(std::size_t slot, std::string_view name) noexcept;
    // Record byte +0x7d: the driver's emblem / car paint 0..12, 0xff when never
    // chosen (written at RVA 0x2faba..0x2fae6, read at 0x2e3cc).
    [[nodiscard]] std::uint8_t emblem(std::size_t slot) const noexcept;
    bool set_emblem(std::size_t slot, std::uint8_t value) noexcept;
    // Record byte +0x7e is nonzero: the original offers Load Championship and
    // warns before New Championship (RVA 0x2e4f0, 0x2f92b).
    [[nodiscard]] bool has_championship(std::size_t slot) const noexcept;
    // The decoded save, or nullopt when there is none or any field is outside
    // its range.
    [[nodiscard]] std::optional<AsphaltDuellSavedChampionship> championship(
        std::size_t slot) const noexcept;
    // Encode a complete league-boundary snapshot (RVA 0x1c130).
    // A missing driver or invalid snapshot leaves the entire file unchanged.
    [[nodiscard]] bool set_championship(
        std::size_t slot, const AsphaltDuellSavedChampionship& save) noexcept;
    // "Yes" on "Savegame will be lost!": only byte +0x7e is cleared
    // (RVA 0x2f9b8).
    bool erase_championship(std::size_t slot) noexcept;
    // Removes a record and moves later records down (FUN_00440200/00440230).
    // Keeping the pilot selection on the same driver is a native choice; the
    // original's behaviour for the selection byte is unverified.
    bool delete_driver(std::size_t slot) noexcept;
    // Zeroes an unused record, as confirming an empty name does.
    bool blank_record(std::size_t slot) noexcept;

    [[nodiscard]] std::optional<AsphaltDuellBindings> bindings(
        std::size_t slot) const noexcept;
    bool set_bindings(std::size_t slot,
                      const AsphaltDuellBindings& codes) noexcept;

    // Signed tick entry; values of zero or below do not block a new record.
    [[nodiscard]] std::int32_t course_ticks(std::size_t course) const noexcept;
    [[nodiscard]] std::string course_holder(std::size_t course) const;
    // The record update at RVA 0x22530..0x22689: store ticks and driver name
    // when the time is smaller or no positive record exists.
    bool record_course_time(std::size_t course, std::int32_t ticks,
                            std::string_view driver) noexcept;

private:
    Bytes bytes_{};
};

} // namespace mcr::formats
