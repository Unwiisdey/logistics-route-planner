#include "logistics/structures/IdList.h"
#include "Growth.h"
#include <utility>

namespace logistics::structures {
IdList::~IdList() { delete[] data_; }

IdList::IdList(const IdList& other) : IdList() {
    data_ = other.size_ ? new std::string[other.size_] : nullptr;
    capacity_ = size_ = other.size_;
    for (std::size_t i = 0; i < size_; ++i) { data_[i] = other.data_[i]; }
}

IdList::IdList(IdList&& other) noexcept
    : data_(other.data_), size_(other.size_), capacity_(other.capacity_) {
    other.data_ = nullptr;
    other.size_ = other.capacity_ = 0;
}

IdList& IdList::operator=(IdList other) noexcept {
    delete[] data_;
    data_ = other.data_;
    size_ = other.size_;
    capacity_ = other.capacity_;
    other.data_ = nullptr;
    return *this;
}

const std::string& IdList::at(std::size_t index) const {
    if (index >= size_) { throw std::out_of_range("IdList index"); }
    return data_[index];
}

IdList::IdList(std::initializer_list<std::string> ids) : IdList() {
    for (const auto& id : ids) { push_back(id); }
}

std::string& IdList::operator[](std::size_t index) {
    if (index >= size_) { throw std::out_of_range("IdList index"); }
    return data_[index];
}

bool IdList::operator==(const IdList& other) const noexcept {
    if (size_ != other.size_) { return false; }
    for (std::size_t i = 0; i < size_; ++i) {
        if (data_[i] != other.data_[i]) { return false; }
    }
    return true;
}

bool IdList::contains(const std::string& id) const noexcept {
    for (const auto& item : *this) { if (item == id) { return true; } }
    return false;
}

void IdList::append(const IdList& other, std::size_t first) {
    const auto count = other.size();
    if (first > count) { throw std::out_of_range("invalid ID range"); }
    for (auto i = first; i < count; ++i) { push_back(other[i]); }
}

void IdList::reverse() noexcept {
    for (std::size_t i = 0; i < size_ / 2; ++i) { data_[i].swap(data_[size_ - 1 - i]); }
}

void IdList::grow() {
    const auto capacity = detail::next_capacity(capacity_, sizeof(std::string));
    auto* expanded = new std::string[capacity];
    for (std::size_t i = 0; i < size_; ++i) { expanded[i].swap(data_[i]); }
    delete[] data_;
    data_ = expanded;
    capacity_ = capacity;
}

void IdList::push_back(std::string id) { insert(size_, std::move(id)); }

void IdList::insert(std::size_t index, std::string id) {
    if (index > size_) { throw std::out_of_range("IdList insert"); }
    // Capture id by value before growth: inserting at(i) into this same list is valid.
    if (size_ == capacity_) { grow(); }
    for (auto i = size_; i > index; --i) { data_[i].swap(data_[i - 1]); }
    data_[index].swap(id);
    ++size_;
}

void IdList::erase(std::size_t index) {
    if (index >= size_) { throw std::out_of_range("IdList erase"); }
    for (auto i = index + 1; i < size_; ++i) { data_[i - 1].swap(data_[i]); }
    data_[--size_].clear();
}

void IdList::clear() noexcept {
    while (size_ != 0) { data_[--size_].clear(); }
}
}  // namespace logistics::structures
