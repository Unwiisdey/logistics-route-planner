#include "logistics/traffic/TrafficBatch.h"
#include "../structures/Growth.h"

namespace logistics {
TrafficUpdates::TrafficUpdates(const TrafficUpdates& other) {
    if (other.empty()) { return; }
    data_.reset(new TrafficUpdate[other.size_]);
    capacity_ = other.size_;
    for (; size_ < other.size_; ++size_) { data_[size_] = other[size_]; }
}

TrafficUpdates& TrafficUpdates::operator=(const TrafficUpdates& other) {
    if (this != &other) { *this = TrafficUpdates(other); }
    return *this;
}

void TrafficUpdates::push_back(TrafficUpdate item) {
    if (size_ == capacity_) {
        const auto next = structures::detail::next_capacity(capacity_, sizeof(TrafficUpdate));
        std::unique_ptr<TrafficUpdate[]> expanded(new TrafficUpdate[next]);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = next;
    }
    data_[size_++] = std::move(item);
}

void TrafficChanges::push_back(TrafficChange item) {
    if (size_ == capacity_) {
        const auto next = structures::detail::next_capacity(capacity_, sizeof(TrafficChange));
        std::unique_ptr<TrafficChange[]> expanded(new TrafficChange[next]);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = next;
    }
    data_[size_++] = std::move(item);
}
}  // namespace logistics
