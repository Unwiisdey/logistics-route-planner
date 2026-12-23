#pragma once
#include "logistics/structures/SequenceSize.h"
#include "logistics/model/OrderAction.h"
#include <initializer_list>
#include <memory>

namespace logistics {
struct ScheduledOrderAction {
    OrderAction action;
    std::size_t node_index{0};
    Minutes arrival{0};
    Minutes service_start{0};
    Minutes departure{0};
    double load_after{0};
};

class ActionList : public structures::SequenceSize {
public:
    ActionList() = default;
    ActionList(ActionList&&) noexcept = default;
    ActionList& operator=(ActionList&&) noexcept = default;
    ActionList(const ActionList& other);
    ActionList& operator=(const ActionList& other);
    ActionList(std::initializer_list<OrderAction> items) {
        for (const auto& item : items) { push_back(item); }
    }
    const OrderAction* begin() const noexcept { return data_.get(); }
    const OrderAction* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    const OrderAction& operator[](std::size_t i) const { return data_[checked(i)]; }
    const OrderAction& front() const { return (*this)[0]; }
    const OrderAction& back() const { return (*this)[size_ - 1]; }
    void clear() noexcept { data_.reset(); capacity_ = size_ = 0; }
    void push_back(OrderAction item);
    void insert(std::size_t index, OrderAction action);
    void relocate(std::size_t from, std::size_t to);
    void remove_order(const OrderId& id);
private:
    std::unique_ptr<OrderAction[]> data_;
};

class ScheduledStops : public structures::SequenceSize {
public:
    ScheduledStops() = default;
    ScheduledStops(ScheduledStops&&) noexcept = default;
    ScheduledStops& operator=(ScheduledStops&&) noexcept = default;
    ScheduledStops(const ScheduledStops& other);
    ScheduledStops& operator=(const ScheduledStops& other);
    const ScheduledOrderAction* begin() const noexcept { return data_.get(); }
    const ScheduledOrderAction* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    const ScheduledOrderAction& operator[](std::size_t i) const { return data_[checked(i)]; }
    const ScheduledOrderAction& front() const { return (*this)[0]; }
    const ScheduledOrderAction& back() const { return (*this)[size_ - 1]; }
    void push_back(ScheduledOrderAction item);
    void remove_order(const OrderId& id);
private:
    std::unique_ptr<ScheduledOrderAction[]> data_;
};
}  // namespace logistics
