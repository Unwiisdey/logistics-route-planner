#pragma once
#include "logistics/model/OrderAction.h"
#include <cstddef>

namespace logistics::structures {
struct QueuedTask {
    std::size_t node_index{0}; // Position along the route, not the node ID.
    OrderAction action;
};

// Logical position i lives at (head + i) modulo capacity.
class TaskDeque {
public:
    TaskDeque() = default;
    ~TaskDeque();
    TaskDeque(const TaskDeque& other);
    TaskDeque(TaskDeque&& other) noexcept;
    TaskDeque& operator=(TaskDeque other) noexcept;

    std::size_t size() const noexcept { return size_; }
    bool empty() const noexcept { return size_ == 0; }
    const QueuedTask& at(std::size_t index) const;
    const QueuedTask& front() const { return at(0); }
    const QueuedTask& back() const;
    void push_front(QueuedTask task);
    void push_back(QueuedTask task);
    void pop_front();
    void pop_back();
    void clear() noexcept;

private:
    std::size_t physical(std::size_t index) const noexcept { return (head_ + index) % capacity_; }
    void grow();
    QueuedTask* data_{nullptr};
    std::size_t head_{0};
    std::size_t size_{0};
    std::size_t capacity_{0};
};
}  // namespace logistics::structures
