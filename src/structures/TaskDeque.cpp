#include "logistics/structures/TaskDeque.h"
#include "Growth.h"
#include <utility>

namespace logistics::structures {
TaskDeque::~TaskDeque() { delete[] data_; }

TaskDeque::TaskDeque(const TaskDeque& other) : TaskDeque() {
    data_ = other.size_ ? new QueuedTask[other.size_] : nullptr;
    capacity_ = size_ = other.size_;
    for (std::size_t i = 0; i < size_; ++i) { data_[i] = other.at(i); }
}

TaskDeque::TaskDeque(TaskDeque&& other) noexcept
    : data_(other.data_), head_(other.head_), size_(other.size_), capacity_(other.capacity_) {
    other.data_ = nullptr;
    other.head_ = other.size_ = other.capacity_ = 0;
}

TaskDeque& TaskDeque::operator=(TaskDeque other) noexcept {
    delete[] data_;
    data_ = other.data_;
    head_ = other.head_;
    size_ = other.size_;
    capacity_ = other.capacity_;
    other.data_ = nullptr;
    return *this;
}

const QueuedTask& TaskDeque::at(std::size_t index) const {
    if (index >= size_) { throw std::out_of_range("TaskDeque index"); }
    return data_[physical(index)];
}

const QueuedTask& TaskDeque::back() const {
    if (empty()) { throw std::out_of_range("TaskDeque back on empty queue"); }
    return at(size_ - 1);
}

void TaskDeque::grow() {
    const auto next = detail::next_capacity(capacity_, sizeof(QueuedTask));
    auto* expanded = new QueuedTask[next];
    // Unwrap the two physical spans into one logical sequence.
    for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[physical(i)]); }
    delete[] data_;
    data_ = expanded;
    capacity_ = next;
    head_ = 0;
}

void TaskDeque::push_front(QueuedTask task) {
    if (size_ == capacity_) { grow(); }
    head_ = head_ == 0 ? capacity_ - 1 : head_ - 1;
    data_[head_] = std::move(task);
    ++size_;
}

void TaskDeque::push_back(QueuedTask task) {
    if (size_ == capacity_) { grow(); }
    data_[physical(size_)] = std::move(task);
    ++size_;
}

void TaskDeque::pop_front() {
    if (empty()) { throw std::out_of_range("TaskDeque pop_front on empty queue"); }
    data_[head_].action.order_id.clear();
    head_ = physical(1);
    --size_;
}

void TaskDeque::pop_back() {
    if (empty()) { throw std::out_of_range("TaskDeque pop_back on empty queue"); }
    data_[physical(--size_)].action.order_id.clear();
}

void TaskDeque::clear() noexcept {
    while (size_ != 0) { data_[physical(--size_)].action.order_id.clear(); }
    head_ = 0;
}
}  // namespace logistics::structures
