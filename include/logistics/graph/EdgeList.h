#pragma once
#include "logistics/model/Edge.h"
#include <cstddef>

namespace logistics {
// One list per vertex. Only Graph can change links or road weights.
class EdgeList {
    struct Link {
        Edge edge;
        Link* next;
    };
public:
    EdgeList() = default;
    EdgeList(const EdgeList& other);
    ~EdgeList();
    EdgeList& operator=(const EdgeList&) = delete;

    class Iterator {
    public:
        explicit Iterator(const Link* link) : link_(link) {}
        const Edge& operator*() const { return link_->edge; }
        Iterator& operator++() { link_ = link_->next; return *this; }
        bool operator!=(Iterator other) const { return link_ != other.link_; }
    private:
        const Link* link_;
    };
    Iterator begin() const { return Iterator(head_); }
    Iterator end() const { return Iterator(nullptr); }
    bool empty() const noexcept { return !head_; }
    std::size_t size() const noexcept { return size_; }
    const Edge* find(const NodeId& target) const noexcept;

private:
    friend class Graph;
    Link** locate(const NodeId& target) noexcept;
    void insert(Edge edge);
    bool erase(const NodeId& target) noexcept;
    Link* head_{nullptr};
    std::size_t size_{0};
};
}  // namespace logistics
