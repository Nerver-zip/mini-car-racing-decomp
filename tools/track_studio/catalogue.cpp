#include "catalogue.hpp"

#include <algorithm>

namespace studio {
namespace {

std::vector<Entry> &entries() {
    static std::vector<Entry> all;
    return all;
}

} // namespace

Register::Register(Entry entry) {
    auto &all = entries();
    const auto next = std::find_if(all.begin(), all.end(),
                                   [&](const Entry &e) { return e.number > entry.number; });
    all.insert(next, std::move(entry));
}

const std::vector<Entry> &catalogue() { return entries(); }

} // namespace studio
