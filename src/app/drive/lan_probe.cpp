#include "lan_probe.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>

namespace mcr::app::drive {
namespace {

std::int64_t micros() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               LanProbe::Clock::now().time_since_epoch())
        .count();
}

} // namespace

LanProbe::LanProbe() {
    if (const char *text = std::getenv("MCR_LAN_FAULTS")) {
        constexpr std::array names{"window", "slow", "input", "service", "network", "freeze"};
        std::istringstream list(text);
        for (std::string item; std::getline(list, item, ',');) {
            std::ranges::replace(item, '@', ' ');
            std::ranges::replace(item, ':', ' ');
            std::istringstream fields(item);
            std::string name;
            std::uint32_t tick{}, length{}, value{};
            const bool complete = static_cast<bool>(fields >> name >> tick >> length);
            const auto kind = std::ranges::find(names, name);
            if (!complete || kind == names.end() || length > 60000)
                throw std::runtime_error("invalid LAN fault");
            fields >> value;
            faults_.push_back({static_cast<Kind>(kind - names.begin()), tick,
                               std::chrono::milliseconds(length),
                               std::chrono::milliseconds(value)});
        }
    }
    if (const char *path = std::getenv("MCR_LAN_TIMING")) {
        log_.open(path, std::ios::app | std::ios::binary);
        if (!log_)
            throw std::runtime_error("cannot create LAN timing file");
    }
}

LanProbe::Clock::time_point LanProbe::active(Kind kind) const {
    if (faults_.empty())
        return {};
    const std::scoped_lock lock(access_);
    const auto now = Clock::now();
    Clock::time_point until{};
    for (const auto &fault : faults_)
        if (fault.kind == kind && fault.begun && fault.until > now)
            until = std::max(until, fault.until);
    return until;
}

void LanProbe::reached(std::uint32_t tick) {
    if (faults_.empty())
        return;
    {
        const std::scoped_lock lock(access_);
        for (auto &fault : faults_) {
            if (fault.begun || tick < fault.tick)
                continue;
            fault.begun = true;
            fault.until = Clock::now() + fault.length;
            if (log_.is_open())
                log_ << "Q " << micros() << ' ' << static_cast<int>(fault.kind) << '\n';
        }
    }
    std::this_thread::sleep_until(std::max(active(Kind::window), active(Kind::freeze)));
}

void LanProbe::drawn() const {
    if (active(Kind::slow) == Clock::time_point{})
        return;
    std::chrono::milliseconds extra{};
    for (const auto &fault : faults_)
        if (fault.kind == Kind::slow && fault.begun)
            extra = std::max(extra, fault.value);
    std::this_thread::sleep_for(extra);
}

bool LanProbe::holds_input() const { return active(Kind::input) != Clock::time_point{}; }

void LanProbe::serviced() {
    std::this_thread::sleep_until(std::max(active(Kind::service), active(Kind::freeze)));
}

bool LanProbe::offline() { return active(Kind::network) != Clock::time_point{}; }

void LanProbe::picture(std::uint32_t shown, std::uint32_t confirmed, std::uint32_t published) {
    if (log_.is_open())
        log_ << "F " << micros() << ' ' << shown << ' ' << confirmed << ' ' << published << '\n';
}

void LanProbe::sampled(std::uint32_t tick) {
    if (log_.is_open())
        log_ << "I " << micros() << ' ' << tick << '\n';
}

void LanProbe::corrected(std::uint32_t shown, std::uint32_t confirmed, double own,
                         double others) {
    if (log_.is_open())
        log_ << "X " << micros() << ' ' << shown << ' ' << confirmed << ' ' << own << ' ' << others
             << '\n';
}

} // namespace mcr::app::drive
