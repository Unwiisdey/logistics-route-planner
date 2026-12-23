#pragma once
#include <cstddef>
#include <stdexcept>
#include <utility>

namespace logistics::structures {
// Shared bounds only. Each concrete list owns an array of its actual record type.
class SequenceSize {
public:
    std::size_t size() const noexcept { return size_; }
    bool empty() const noexcept { return size_ == 0; }

protected:
    SequenceSize() = default;
    ~SequenceSize() = default;
    SequenceSize(SequenceSize&& other) noexcept
        : size_(std::exchange(other.size_, 0)), capacity_(std::exchange(other.capacity_, 0)) {}
    SequenceSize& operator=(SequenceSize&& other) noexcept {
        size_ = std::exchange(other.size_, 0);
        capacity_ = std::exchange(other.capacity_, 0);
        return *this;
    }
    std::size_t checked(std::size_t index) const {
        if (index >= size_) { throw std::out_of_range("record index"); }
        return index;
    }
    std::size_t size_{0};
    std::size_t capacity_{0};
};
}  // namespace logistics::structures
