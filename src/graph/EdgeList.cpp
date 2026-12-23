#include "logistics/graph/EdgeList.h"
#include <utility>

namespace logistics {
EdgeList::EdgeList(const EdgeList& other) : EdgeList() {
    auto** tail = &head_;
    for (const auto& edge : other) {
        *tail = new Link{edge, nullptr};
        tail = &(*tail)->next;
        ++size_;
    }
}

EdgeList::~EdgeList() {
    while (head_) {
        auto* old = head_;
        head_ = old->next;
        delete old;
    }
}

const Edge* EdgeList::find(const NodeId& target) const noexcept {
    for (const auto& edge : *this) {
        if (edge.to_id() == target) { return &edge; }
        if (edge.to_id() > target) { break; }
    }
    return nullptr;
}

// Return the link slot itself, so the first edge needs no special case.
EdgeList::Link** EdgeList::locate(const NodeId& target) noexcept {
    auto** slot = &head_;
    while (*slot && (*slot)->edge.to_id() < target) { slot = &(*slot)->next; }
    return slot;
}

void EdgeList::insert(Edge edge) {
    auto** slot = locate(edge.to_id());
    *slot = new Link{std::move(edge), *slot};
    ++size_;
}

bool EdgeList::erase(const NodeId& target) noexcept {
    auto** slot = locate(target);
    auto* old = *slot;
    if (!old || old->edge.to_id() != target) { return false; }
    *slot = old->next;
    delete old;
    --size_;
    return true;
}
}  // namespace logistics
