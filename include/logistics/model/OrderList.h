#pragma once
#include "logistics/structures/SequenceSize.h"
#include "logistics/model/Order.h"
#include <initializer_list>
#include <memory>

namespace logistics {

class OrderList : public structures::SequenceSize {
public:
    OrderList() = default;
    OrderList(OrderList&&) noexcept = default;
    OrderList& operator=(OrderList&&) noexcept = default;
    OrderList(const OrderList& other);
    OrderList& operator=(const OrderList& other);
    OrderList(std::initializer_list<Order> items) {
        for (const auto& item : items) { push_back(item); }
    }
    const Order* begin() const noexcept { return data_.get(); }
    const Order* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    Order& operator[](std::size_t i) { return data_[checked(i)]; }
    const Order& operator[](std::size_t i) const { return data_[checked(i)]; }
    const Order& front() const { return (*this)[0]; }
    const Order& back() const { return (*this)[size_ - 1]; }
    void clear() noexcept { data_.reset(); capacity_ = size_ = 0; }
    void push_back(Order item);
    void remove_order(const OrderId& id);
    void sort_by_release();
    void sort_for_dispatch();
private:
    void stable_sort(bool by_release);
    std::unique_ptr<Order[]> data_;
};
}  // namespace logistics
