#pragma once
#include "logistics/structures/IdList.h"

namespace logistics::structures {
// Sorted, unique identifiers. Iteration by index is deterministic for route ties.
class IdSet {
public:
    IdSet() = default;
    IdSet(std::initializer_list<std::string> ids) {
        for (const auto& id : ids) { insert(id); }
    }
    std::size_t size() const noexcept { return ids_.size(); }
    bool empty() const noexcept { return ids_.empty(); }
    const std::string& at(std::size_t index) const { return ids_.at(index); }
    const IdList& ids() const noexcept { return ids_; }
    bool contains(const std::string& id) const;
    bool insert(const std::string& id);
    bool erase(const std::string& id);
    void clear() noexcept { ids_.clear(); }

private:
    std::size_t lower_bound(const std::string& id) const;
    IdList ids_;
};
}  // namespace logistics::structures
