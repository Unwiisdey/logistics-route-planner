#pragma once
#include "logistics/model/common.hpp"
#include <cstddef>

namespace logistics::structures {
struct Candidate {
    double weight{0};
    NodeId node;
};

// Candidates may repeat. The search owns the best distances and rejects stale pops.
class MinHeap {
public:
    MinHeap() = default;
    ~MinHeap();
    MinHeap(const MinHeap& other);
    MinHeap(MinHeap&& other) noexcept;
    MinHeap& operator=(MinHeap other) noexcept;

    bool empty() const noexcept { return size_ == 0; }
    std::size_t size() const noexcept { return size_; }
    const Candidate& top() const;
    void push(double weight, NodeId node);
    void pop();
    void clear() noexcept;

private:
    static bool earlier(const Candidate& a, const Candidate& b) noexcept;
    static void exchange(Candidate& a, Candidate& b) noexcept;
    void grow();
    Candidate* data_{nullptr};
    std::size_t size_{0};
    std::size_t capacity_{0};
};
}  // namespace logistics::structures
