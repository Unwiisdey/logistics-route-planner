#include "logistics/structures/IdIndex.h"
#include "Growth.h"

namespace logistics::structures {
IdIndex::~IdIndex() {
    clear();
    delete[] buckets_;
}

IdIndex::IdIndex(const IdIndex& other) : IdIndex() {
    for (std::size_t i = 0; i < other.count_; ++i) {
        for (auto* e = other.buckets_[i]; e; e = e->next) { insert(e->id, e->value); }
    }
}

IdIndex::IdIndex(IdIndex&& other) noexcept
    : buckets_(other.buckets_), count_(other.count_), size_(other.size_) {
    other.buckets_ = nullptr;
    other.count_ = other.size_ = 0;
}

IdIndex& IdIndex::operator=(IdIndex other) noexcept {
    clear();
    delete[] buckets_;
    buckets_ = other.buckets_;
    count_ = other.count_;
    size_ = other.size_;
    other.buckets_ = nullptr;
    other.count_ = other.size_ = 0;
    return *this;
}

std::size_t IdIndex::bucket(const std::string& id, std::size_t count) noexcept {
    std::size_t hash = 0;
    for (unsigned char byte : id) { hash = hash * 131 + byte; }
    return hash % count;
}

void IdIndex::grow() {
    const auto next = detail::next_capacity(count_, sizeof(Entry*));
    auto** expanded = new Entry*[next]{};
    // Relink existing nodes, preserving their values and addresses.
    for (std::size_t i = 0; i < count_; ++i) {
        auto* entry = buckets_[i];
        while (entry) {
            auto* following = entry->next;
            const auto slot = bucket(entry->id, next);
            entry->next = expanded[slot];
            expanded[slot] = entry;
            entry = following;
        }
    }
    delete[] buckets_;
    buckets_ = expanded;
    count_ = next;
}

const std::size_t* IdIndex::find(const std::string& id) const noexcept {
    if (!count_) { return nullptr; }
    for (auto* e = buckets_[bucket(id, count_)]; e; e = e->next) {
        if (e->id == id) { return &e->value; }
    }
    return nullptr;
}

bool IdIndex::insert(const std::string& id, std::size_t value) {
    if (find(id)) { return false; }
    if (size_ >= count_ - count_ / 4) { grow(); }
    const auto slot = bucket(id, count_);
    buckets_[slot] = new Entry{id, value, buckets_[slot]};
    ++size_;
    return true;
}

// The incoming link is either a bucket head or the preceding entry's next field.
IdIndex::Entry** IdIndex::locate(const std::string& id) noexcept {
    if (!count_) { return nullptr; }
    auto** link = &buckets_[bucket(id, count_)];
    while (*link && (*link)->id != id) { link = &(*link)->next; }
    return *link ? link : nullptr;
}

bool IdIndex::update(const std::string& id, std::size_t value) noexcept {
    auto** link = locate(id);
    if (!link) { return false; }
    (*link)->value = value;
    return true;
}

bool IdIndex::erase(const std::string& id) noexcept {
    auto** link = locate(id);
    if (!link) { return false; }
    auto* removed = *link;
    *link = removed->next;
    delete removed;
    --size_;
    return true;
}

void IdIndex::clear() noexcept {
    for (std::size_t i = 0; i < count_; ++i) {
        while (buckets_[i]) {
            auto* removed = buckets_[i];
            buckets_[i] = removed->next;
            delete removed;
        }
    }
    size_ = 0;
}
}  // namespace logistics::structures
