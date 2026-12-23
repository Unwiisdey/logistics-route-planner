#include "logistics/planning/OrderSequence.h"
#include "../structures/Growth.h"

namespace logistics {
ActionList::ActionList(const ActionList& other) {
    if (other.empty()) { return; }
    data_.reset(new OrderAction[other.size_]);
    capacity_ = other.size_;
    for (; size_ < other.size_; ++size_) { data_[size_] = other[size_]; }
}

ActionList& ActionList::operator=(const ActionList& other) {
    if (this != &other) { *this = ActionList(other); }
    return *this;
}

void ActionList::push_back(OrderAction item) {
    if (size_ == capacity_) {
        const auto next = structures::detail::next_capacity(capacity_, sizeof(OrderAction));
        std::unique_ptr<OrderAction[]> expanded(new OrderAction[next]);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = next;
    }
    data_[size_++] = std::move(item);
}

ScheduledStops::ScheduledStops(const ScheduledStops& other) {
    if (other.empty()) { return; }
    data_.reset(new ScheduledOrderAction[other.size_]);
    capacity_ = other.size_;
    for (; size_ < other.size_; ++size_) { data_[size_] = other[size_]; }
}

ScheduledStops& ScheduledStops::operator=(const ScheduledStops& other) {
    if (this != &other) { *this = ScheduledStops(other); }
    return *this;
}

void ScheduledStops::push_back(ScheduledOrderAction item) {
    if (size_ == capacity_) {
        const auto next = structures::detail::next_capacity(capacity_, sizeof(ScheduledOrderAction));
        std::unique_ptr<ScheduledOrderAction[]> expanded(new ScheduledOrderAction[next]);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = next;
    }
    data_[size_++] = std::move(item);
}
void ActionList::insert(std::size_t index, OrderAction action) {
    if (index > size_) { throw std::out_of_range("action insert"); }
    push_back(std::move(action));
    relocate(size_ - 1, index);
}

void ActionList::relocate(std::size_t from, std::size_t to) {
    checked(from);
    checked(to);
    if (from == to) { return; }
    auto item = std::move(data_[from]);
    for (auto i = from; i < to; ++i) { data_[i] = std::move(data_[i + 1]); }
    for (auto i = from; i > to; --i) { data_[i] = std::move(data_[i - 1]); }
    data_[to] = std::move(item);
}

// A cancellation removes both pickup and delivery, preserving all other actions.
void ActionList::remove_order(const OrderId& id) {
    const auto key = id;
    std::size_t kept = 0;
    for (std::size_t i = 0; i < size_; ++i) {
        if (data_[i].order_id == key) { continue; }
        if (kept != i) { data_[kept] = std::move(data_[i]); }
        ++kept;
    }
    while (size_ > kept) { data_[--size_] = {}; }
}

void ScheduledStops::remove_order(const OrderId& id) {
    const auto key = id;
    std::size_t kept = 0;
    for (std::size_t i = 0; i < size_; ++i) {
        if (data_[i].action.order_id == key) { continue; }
        if (kept != i) { data_[kept] = std::move(data_[i]); }
        ++kept;
    }
    while (size_ > kept) { data_[--size_] = {}; }
}
}  // namespace logistics
