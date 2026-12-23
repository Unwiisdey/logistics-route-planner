#pragma once
#include <cstddef>
#include <initializer_list>
#include <string>

namespace logistics::structures {
// A contiguous sequence for node, road or order identifiers. Duplicates are valid.
class IdList {
public:
    IdList() = default;
    IdList(std::initializer_list<std::string> ids);
    ~IdList();
    IdList(const IdList& other);
    IdList(IdList&& other) noexcept;
    IdList& operator=(IdList other) noexcept;

    std::size_t size() const noexcept { return size_; }
    std::size_t capacity() const noexcept { return capacity_; }
    bool empty() const noexcept { return size_ == 0; }
    const std::string& at(std::size_t index) const;
    const std::string* begin() const noexcept { return data_; }
    const std::string* end() const noexcept { return size_ ? data_ + size_ : data_; }
    const std::string& operator[](std::size_t i) const { return at(i); }
    std::string& operator[](std::size_t i);
    const std::string& front() const { return at(0); }
    const std::string& back() const { return at(size_ - 1); }
    bool operator==(const IdList& other) const noexcept;
    bool operator!=(const IdList& other) const noexcept { return !(*this == other); }
    bool contains(const std::string& id) const noexcept;
    void append(const IdList& other, std::size_t first = 0);
    void reverse() noexcept;
    void push_back(std::string id);
    void insert(std::size_t index, std::string id);
    void erase(std::size_t index);
    void clear() noexcept;

private:
    void grow();
    std::string* data_{nullptr};
    std::size_t size_{0};
    std::size_t capacity_{0};
};
}  // namespace logistics::structures
