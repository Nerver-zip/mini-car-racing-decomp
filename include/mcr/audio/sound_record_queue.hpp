#pragma once

// Live sound-record queue of the original's sound request queue (MCR-13, round 14).
// Portable: no SDL, no clock. Static decode (MCR-13-OPEN-ITEMS-ROUND13.md section 1.3):
// FUN_00443e10 enqueues into a queue of at most 100 records (count at manager +0x3c,
// record stride 40 from +0x40) and returns the record handle, or -1 when the queue is
// full (the caller then skips the sound). FUN_00443fc0 finds the record by handle and
// stores the low byte of its value as the record's volume byte (+0x10).
//
// Release is not decoded. The native caller releases a one-shot when its clip has
// played out (release_tick) and a loop when it stops it; that policy is an inference.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace mcr::audio {

class SoundRecordQueue {
public:
    static constexpr std::size_t capacity = 100U;

    // Returns a positive handle, or -1 when `capacity` records are live.
    // `release_tick` is the tick at which release_finished() drops the record.
    [[nodiscard]] std::int32_t enqueue(std::uint64_t release_tick) noexcept {
        for (auto& record : records_) {
            if (record.used) continue;
            record = {next_handle_, release_tick, 0U, true};
            if (++next_handle_ <= 0) next_handle_ = 1;
            ++live_;
            return record.handle;
        }
        return -1;
    }

    // FUN_00443fc0: stores the low byte of `value` on the live record with `handle`.
    // Returns false when no live record has the handle (the original stores nothing).
    bool set_volume(std::int32_t handle, std::uint32_t value) noexcept {
        if (Record* record = find(handle)) {
            record->volume = static_cast<std::uint8_t>(value & 0xFFU);
            return true;
        }
        return false;
    }

    [[nodiscard]] std::optional<std::uint8_t> volume(std::int32_t handle) const noexcept {
        for (const auto& record : records_)
            if (record.used && record.handle == handle) return record.volume;
        return std::nullopt;
    }

    // Drops one live record. Returns false when the handle is not live.
    bool release(std::int32_t handle) noexcept {
        if (Record* record = find(handle)) {
            *record = {};
            --live_;
            return true;
        }
        return false;
    }

    // Drops every record whose release tick is at or before `tick`.
    void release_finished(std::uint64_t tick) noexcept {
        for (auto& record : records_) {
            if (record.used && record.release_tick <= tick) {
                record = {};
                --live_;
            }
        }
    }

    void clear() noexcept {
        records_.fill({});
        live_ = 0U;
    }

    [[nodiscard]] std::size_t live() const noexcept { return live_; }

private:
    struct Record {
        std::int32_t handle{-1};
        std::uint64_t release_tick{};
        std::uint8_t volume{};
        bool used{};
    };

    Record* find(std::int32_t handle) noexcept {
        for (auto& record : records_)
            if (record.used && record.handle == handle) return &record;
        return nullptr;
    }

    std::array<Record, capacity> records_{};
    std::size_t live_{};
    std::int32_t next_handle_{1};
};

} // namespace mcr::audio
