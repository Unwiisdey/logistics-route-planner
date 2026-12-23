#include "logistics/simulation/SimulationRecords.h"
#include "../structures/Growth.h"

namespace logistics {
void Deliveries::push_back(DeliveryRecord item) {
    if (size_ == capacity_) {
        const auto next = structures::detail::next_capacity(capacity_, sizeof(DeliveryRecord));
        std::unique_ptr<DeliveryRecord[]> expanded(new DeliveryRecord[next]);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = next;
    }
    data_[size_++] = std::move(item);
}

void EventLog::push_back(SimulationEvent item) {
    if (size_ == capacity_) {
        const auto next = structures::detail::next_capacity(capacity_, sizeof(SimulationEvent));
        std::unique_ptr<SimulationEvent[]> expanded(new SimulationEvent[next]);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = next;
    }
    data_[size_++] = std::move(item);
}

void SnapshotLog::push_back(SimulationSnapshot item) {
    if (size_ == capacity_) {
        const auto next = structures::detail::next_capacity(capacity_, sizeof(SimulationSnapshot));
        std::unique_ptr<SimulationSnapshot[]> expanded(new SimulationSnapshot[next]);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = next;
    }
    data_[size_++] = std::move(item);
}

void InsertionLog::push_back(OrderInsertionRecord item) {
    if (size_ == capacity_) {
        const auto next = structures::detail::next_capacity(capacity_, sizeof(OrderInsertionRecord));
        std::unique_ptr<OrderInsertionRecord[]> expanded(new OrderInsertionRecord[next]);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = next;
    }
    data_[size_++] = std::move(item);
}

void RevisionLog::push_back(RouteRevision item) {
    if (size_ == capacity_) {
        const auto next = structures::detail::next_capacity(capacity_, sizeof(RouteRevision));
        std::unique_ptr<RouteRevision[]> expanded(new RouteRevision[next]);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = next;
    }
    data_[size_++] = std::move(item);
}

void ReplanLog::push_back(ReplanningRecord item) {
    if (size_ == capacity_) {
        const auto next = structures::detail::next_capacity(capacity_, sizeof(ReplanningRecord));
        std::unique_ptr<ReplanningRecord[]> expanded(new ReplanningRecord[next]);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = next;
    }
    data_[size_++] = std::move(item);
}

void TraversalLog::push_back(Traversal item) {
    if (size_ == capacity_) {
        const auto next = structures::detail::next_capacity(capacity_, sizeof(Traversal));
        std::unique_ptr<Traversal[]> expanded(new Traversal[next]);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = next;
    }
    data_[size_++] = std::move(item);
}
}  // namespace logistics
