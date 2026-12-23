#include "logistics/planning/ShortestPathCache.h"
#include "../structures/Growth.h"
#include <utility>
#include <stdexcept>

namespace logistics {
ShortestPathCache::ShortestPathCache(const ShortestPathCache& other)
    : capacity_(other.capacity_), revision_(other.revision_), index_(other.index_),
      entries_(std::make_unique<Entry[]>(other.size())), allocated_(other.size()),
      oldest_(other.oldest_), stats_(other.stats_) {
    for (std::size_t i = 0; i < size(); ++i) { entries_[i] = other.entries_[i]; }
}

ShortestPathCache& ShortestPathCache::operator=(ShortestPathCache other) noexcept {
    capacity_ = other.capacity_;
    revision_ = std::move(other.revision_);
    index_ = std::move(other.index_);
    entries_ = std::move(other.entries_);
    allocated_ = other.allocated_;
    oldest_ = other.oldest_;
    stats_ = other.stats_;
    return *this;
}

void ShortestPathCache::discard() noexcept {
    index_.clear();
    entries_.reset();
    allocated_ = oldest_ = 0;
}

void ShortestPathCache::touch(std::size_t i) noexcept {
    auto& entry = entries_[i];
    if (i == oldest_) {
        oldest_ = entry.next;  // Rotating the ring makes i the newest.
        return;
    }
    entries_[entry.previous].next = entry.next;
    entries_[entry.next].previous = entry.previous;
    entry.previous = entries_[oldest_].previous;
    entry.next = oldest_;
    entries_[entry.previous].next = i;
    entries_[oldest_].previous = i;
}

void ShortestPathCache::store(std::string key, const PathResult& path) {
    const auto n = size();
    if (n == capacity_) {
        // Reuse the oldest slot. Prepare the snapshot and index entry before evicting anything.
        auto& slot = entries_[oldest_];
        PathResult snapshot = path;
        index_.insert(key, oldest_);
        index_.erase(slot.key);
        slot.key = std::move(key);
        slot.path = std::move(snapshot);
        oldest_ = slot.next;
        ++stats_.evictions;
        return;
    }
    if (!entries_ || n == allocated_) {
        const auto grown = structures::detail::next_capacity(n, sizeof(Entry));
        const auto capacity = grown < capacity_ ? grown : capacity_;
        auto expanded = std::make_unique<Entry[]>(capacity);
        for (std::size_t i = 0; i < n; ++i) { expanded[i] = std::move(entries_[i]); }
        entries_ = std::move(expanded);
        allocated_ = capacity;
    }
    const auto newest = n ? entries_[oldest_].previous : 0;
    entries_[n] = Entry{std::move(key), path, newest, oldest_};
    index_.insert(entries_[n].key, n);
    entries_[newest].next = n;
    entries_[oldest_].previous = n;
}

PathResult ShortestPathCache::query(const Graph& graph, const NodeId& source, const NodeId& target, WeightMetric metric) {
    if (!graph.find_node(source) || !graph.find_node(target) ||
        (metric != WeightMetric::Distance && metric != WeightMetric::Time && metric != WeightMetric::Cost)) {
        throw std::invalid_argument("invalid shortest-path cache query");
    }
    if (revision_ != graph.revision()) {
        if (revision_) { ++stats_.invalidations; }
        discard();
        revision_ = graph.revision();
    }
    // Length prefix disambiguates arbitrary source/target IDs. The metric is one byte.
    std::string key;
    if (capacity_) {
        key = std::to_string(source.size()) + ":" + source + target + static_cast<char>(metric);
        if (const auto* found = index_.find(key)) {
            ++stats_.hits;
            touch(*found);
            return entries_[*found].path;
        }
    }
    ++stats_.misses;
    auto result = Dijkstra::shortest_path(graph, source, target, metric);
    if (capacity_) { store(std::move(key), result); }
    return result;
}

void ShortestPathCache::clear() {
    discard();
    revision_.reset();
    stats_ = {};
}
}  // namespace logistics
