#pragma once
#include <cstddef>
#include <string>

namespace logistics::structures {
// Separate chaining maps external IDs to dense array indices. Zero is a valid index.
class IdIndex {
public:
    IdIndex() = default;
    ~IdIndex();
    IdIndex(const IdIndex& other);
    IdIndex(IdIndex&& other) noexcept;
    IdIndex& operator=(IdIndex other) noexcept;

    bool empty() const noexcept { return size_ == 0; }
    std::size_t size() const noexcept { return size_; }
    std::size_t bucket_count() const noexcept { return count_; }
    const std::size_t* find(const std::string& id) const noexcept;
    bool insert(const std::string& id, std::size_t value); // Duplicate leaves old value intact.
    bool update(const std::string& id, std::size_t value) noexcept;
    bool erase(const std::string& id) noexcept;
    void clear() noexcept;

private:
    struct Entry {
        std::string id;
        std::size_t value;
        Entry* next;
    };
    static std::size_t bucket(const std::string& id, std::size_t count) noexcept;
    Entry** locate(const std::string& id) noexcept;
    void grow();
    Entry** buckets_{nullptr};
    std::size_t count_{0};
    std::size_t size_{0};
};
}  // namespace logistics::structures
