#pragma once
#include <cstddef>
#include <string>

namespace logistics::structures {
// A contiguous sequence for node, road or order identifiers. Duplicates are valid.
class IdList {
public:
    IdList() = default;
    ~IdList();
    IdList(const IdList& other);
    IdList(IdList&& other) noexcept;
    IdList& operator=(IdList other) noexcept;

    std::size_t size() const noexcept { return size_; }
    std::size_t capacity() const noexcept { return capacity_; }
    bool empty() const noexcept { return size_ == 0; }
    const std::string& at(std::size_t index) const;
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
