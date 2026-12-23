#include "logistics/structures/IdSet.h"

namespace logistics::structures {
std::size_t IdSet::lower_bound(const std::string& id) const {
    std::size_t left = 0;
    auto right = ids_.size();
    while (left < right) {
        const auto mid = left + (right - left) / 2;
        if (ids_.at(mid) < id) { left = mid + 1; }
        else { right = mid; }
    }
    return left;
}

bool IdSet::contains(const std::string& id) const {
    const auto i = lower_bound(id);
    return i < size() && ids_.at(i) == id;
}

bool IdSet::insert(const std::string& id) {
    const auto i = lower_bound(id);
    if (i < size() && ids_.at(i) == id) { return false; }
    ids_.insert(i, id);
    return true;
}

bool IdSet::erase(const std::string& id) {
    const auto i = lower_bound(id);
    if (i == size() || ids_.at(i) != id) { return false; }
    ids_.erase(i);
    return true;
}
}  // namespace logistics::structures
