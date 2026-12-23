#include "logistics/structures/MinHeap.h"
#include "Growth.h"
#include <cmath>

namespace logistics::structures {
MinHeap::~MinHeap() { delete[] data_; }

MinHeap::MinHeap(const MinHeap& other) : MinHeap() {
    data_ = other.size_ ? new Candidate[other.size_] : nullptr;
    capacity_ = size_ = other.size_;
    for (std::size_t i = 0; i < size_; ++i) { data_[i] = other.data_[i]; }
}

MinHeap::MinHeap(MinHeap&& other) noexcept
    : data_(other.data_), size_(other.size_), capacity_(other.capacity_) {
    other.data_ = nullptr;
    other.size_ = other.capacity_ = 0;
}

MinHeap& MinHeap::operator=(MinHeap other) noexcept {
    delete[] data_;
    data_ = other.data_;
    size_ = other.size_;
    capacity_ = other.capacity_;
    other.data_ = nullptr;
    return *this;
}

bool MinHeap::earlier(const Candidate& a, const Candidate& b) noexcept {
    return a.weight < b.weight || (a.weight == b.weight && a.node < b.node);
}

void MinHeap::exchange(Candidate& a, Candidate& b) noexcept {
    const double weight = a.weight;
    a.weight = b.weight;
    b.weight = weight;
    a.node.swap(b.node);
}

void MinHeap::grow() {
    const auto next = detail::next_capacity(capacity_, sizeof(Candidate));
    auto* expanded = new Candidate[next];
    for (std::size_t i = 0; i < size_; ++i) { exchange(expanded[i], data_[i]); }
    delete[] data_;
    data_ = expanded;
    capacity_ = next;
}

const Candidate& MinHeap::top() const {
    if (empty()) { throw std::out_of_range("MinHeap top on empty heap"); }
    return data_[0];
}

void MinHeap::push(double weight, NodeId node) {
    if (!std::isfinite(weight)) { throw std::invalid_argument("non-finite heap weight"); }
    if (size_ == capacity_) { grow(); }
    auto child = size_++;
    data_[child].weight = weight;
    data_[child].node.swap(node);
    // Sift up until the parent is no larger than the new candidate.
    while (child > 0) {
        const auto parent = (child - 1) / 2;
        if (!earlier(data_[child], data_[parent])) { break; }
        exchange(data_[child], data_[parent]);
        child = parent;
    }
}

void MinHeap::pop() {
    if (empty()) { throw std::out_of_range("MinHeap pop on empty heap"); }
    --size_;
    if (size_ > 0) { exchange(data_[0], data_[size_]); }
    data_[size_].node.clear();
    // Only internal nodes can have a smaller child. Always choose the smaller one.
    std::size_t parent = 0;
    while (parent < size_ / 2) {
        auto child = parent * 2 + 1;
        if (child + 1 < size_ && earlier(data_[child + 1], data_[child])) { ++child; }
        if (!earlier(data_[child], data_[parent])) { break; }
        exchange(data_[child], data_[parent]);
        parent = child;
    }
}

void MinHeap::clear() noexcept {
    while (size_ != 0) { data_[--size_].node.clear(); }
}
}  // namespace logistics::structures
