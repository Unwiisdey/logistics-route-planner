#include "logistics/model/OrderList.h"
#include "../structures/Growth.h"
#include <limits>

namespace logistics {
OrderList::OrderList(const OrderList& other) {
    if (other.empty()) { return; }
    data_.reset(new Order[other.size_]);
    capacity_ = other.size_;
    for (; size_ < other.size_; ++size_) { data_[size_] = other[size_]; }
}

OrderList& OrderList::operator=(const OrderList& other) {
    if (this != &other) { *this = OrderList(other); }
    return *this;
}

void OrderList::push_back(Order item) {
    if (size_ == capacity_) {
        const auto next = structures::detail::next_capacity(capacity_, sizeof(Order));
        std::unique_ptr<Order[]> expanded(new Order[next]);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = next;
    }
    data_[size_++] = std::move(item);
}
void OrderList::remove_order(const OrderId& id) {
    for (std::size_t i = 0; i < size_; ++i) {
        if (data_[i].id() != id) { continue; }
        for (auto j = i + 1; j < size_; ++j) { data_[j - 1] = std::move(data_[j]); }
        data_[--size_] = Order();
        return;
    }
}

void OrderList::sort_by_release() { stable_sort(true); }
void OrderList::sort_for_dispatch() { stable_sort(false); }

void OrderList::stable_sort(bool by_release) {
    const auto earlier = [by_release](const Order& a, const Order& b) {
        if (by_release) { return a.release_time() < b.release_time(); }
        if (a.priority() != b.priority()) { return a.priority() == OrderPriority::Urgent; }
        const auto infinity = std::numeric_limits<double>::infinity();
        const double left = a.time_window() ? a.time_window()->latest : infinity;
        const double right = b.time_window() ? b.time_window()->latest : infinity;
        return left != right ? left < right : a.id() < b.id();
    };
    // Bottom-up merges. Taking the left element on ties retains file order.
    if (size_ < 2) { return; }
    std::unique_ptr<Order[]> scratch(new Order[size_]);
    for (std::size_t width = 1; width < size_; width *= 2) {
        for (std::size_t first = 0; first < size_; first += 2 * width) {
            const auto mid = first + width < size_ ? first + width : size_;
            const auto last = mid + width < size_ ? mid + width : size_;
            auto left = first, right = mid;
            for (auto out = first; out < last; ++out) {
                const bool take_right = right < last && (left == mid || earlier(data_[right], data_[left]));
                scratch[out] = std::move(data_[take_right ? right++ : left++]);
            }
        }
        data_.swap(scratch);
    }
    capacity_ = size_; // Both buffers have at least this many slots.
}
}  // namespace logistics
