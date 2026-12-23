#pragma once
#include "logistics/structures/SequenceSize.h"
#include "logistics/model/common.hpp"
#include <initializer_list>
#include <memory>

namespace logistics {
struct TrafficUpdate {
    RoadId road_id;
    Minutes time;
    TrafficStatus status;
};
struct TrafficChange {
    Minutes at;
    RoadId road_id;
    Minutes before;
    Minutes after;
    TrafficStatus before_status;
    TrafficStatus after_status;
    bool triggers_replan;
};

class TrafficUpdates : public structures::SequenceSize {
public:
    TrafficUpdates() = default;
    TrafficUpdates(TrafficUpdates&&) noexcept = default;
    TrafficUpdates& operator=(TrafficUpdates&&) noexcept = default;
    TrafficUpdates(const TrafficUpdates& other);
    TrafficUpdates& operator=(const TrafficUpdates& other);
    TrafficUpdates(std::initializer_list<TrafficUpdate> items) {
        for (const auto& item : items) { push_back(item); }
    }
    const TrafficUpdate* begin() const noexcept { return data_.get(); }
    const TrafficUpdate* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    const TrafficUpdate& operator[](std::size_t i) const { return data_[checked(i)]; }
    TrafficUpdate& operator[](std::size_t i) { return data_[checked(i)]; }
    const TrafficUpdate& front() const { return (*this)[0]; }
    const TrafficUpdate& back() const { return (*this)[size_ - 1]; }
    void push_back(TrafficUpdate item);
private:
    std::unique_ptr<TrafficUpdate[]> data_;
};

class TrafficChanges : public structures::SequenceSize {
public:
    const TrafficChange* begin() const noexcept { return data_.get(); }
    const TrafficChange* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    const TrafficChange& operator[](std::size_t i) const { return data_[checked(i)]; }
    const TrafficChange& front() const { return (*this)[0]; }
    const TrafficChange& back() const { return (*this)[size_ - 1]; }
    void push_back(TrafficChange item);
private:
    std::unique_ptr<TrafficChange[]> data_;
};
}  // namespace logistics
