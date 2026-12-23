#pragma once
#include "logistics/planning/Dijkstra.h"
#include <memory>

namespace logistics {
struct PathCacheStats {
    std::size_t hits{0};
    std::size_t misses{0};  // Actual Dijkstra requests, including unreachable results.
    std::size_t invalidations{0};
    std::size_t evictions{0};
};
class ShortestPathCache {
public:
    // Zero disables caching, useful for correctness/performance comparisons.
    explicit ShortestPathCache(std::size_t capacity = 256) : capacity_(capacity) {}
    ShortestPathCache(const ShortestPathCache& other);
    ShortestPathCache(ShortestPathCache&& other) noexcept = default;
    ShortestPathCache& operator=(ShortestPathCache other) noexcept;
    PathResult query(const Graph& graph, const NodeId& source, const NodeId& target,
                     WeightMetric metric = WeightMetric::Distance);
    const PathCacheStats& stats() const noexcept { return stats_; }
    std::size_t size() const noexcept { return index_.size(); }
    std::size_t capacity() const noexcept { return capacity_; }
    void clear();  // Discard entries/version and reset statistics.
private:
    // Array indices survive storage growth. oldest_ is the head of the LRU ring.
    struct Entry {
        std::string key;
        PathResult path;
        std::size_t previous{0}, next{0};
    };
    void discard() noexcept;
    void touch(std::size_t i) noexcept;
    void store(std::string key, const PathResult& path);
    std::size_t capacity_;
    std::shared_ptr<const GraphRevision> revision_;
    structures::IdIndex index_;
    std::unique_ptr<Entry[]> entries_;
    std::size_t allocated_{0}, oldest_{0};
    PathCacheStats stats_;
};
}  // namespace logistics
