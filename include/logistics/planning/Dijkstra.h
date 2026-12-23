#pragma once

#include "logistics/graph/Graph.h"

#include <optional>
#include <string>
#include <memory>
#include <limits>

namespace logistics {

struct PathResult {
    bool reachable{false};
    structures::IdList node_sequence;
    structures::IdList road_sequence;
    double total_distance_km{0.0};
    Minutes total_travel_minutes{0.0};
    double total_cost_yuan{0.0};
};
struct DijkstraEvent {
    // Operation deltas from the real search; absent values serialize as null.
    std::string kind;
    NodeId node, from;
    RoadId road;
    std::optional<double> value, previous;
};
class SearchEvents {
public:
    SearchEvents() = default;
    SearchEvents(const SearchEvents& other);
    SearchEvents(SearchEvents&& other) noexcept;
    SearchEvents& operator=(SearchEvents other) noexcept;
    std::size_t size() const noexcept { return size_; }
    const DijkstraEvent* begin() const noexcept { return data_.get(); }
    const DijkstraEvent* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    const DijkstraEvent& operator[](std::size_t i) const { return data_[i]; }
    const DijkstraEvent& back() const { return data_[size_ - 1]; }
private:
    friend class Dijkstra;
    void push_back(DijkstraEvent event);
    std::unique_ptr<DijkstraEvent[]> data_;
    std::size_t size_{0}, capacity_{0};
};

struct DijkstraTrace {
    SearchEvents events;
    PathResult result;
};

// Immutable snapshot: reconstruction does not depend on the graph's lifetime.
class ShortestPaths {
public:
    std::optional<double> distance_to(const NodeId& target) const;
    PathResult path_to(const NodeId& target) const;

private:
    friend class Dijkstra;
    struct Label {
        double distance{std::numeric_limits<double>::infinity()};
        std::optional<Edge> predecessor;
    };
    ShortestPaths(const Graph& graph, const NodeId& source);
    std::size_t position(const NodeId& id) const;
    NodeId source_;
    structures::IdIndex index_;
    std::shared_ptr<Label[]> labels_;  // Only written while constructing the snapshot.
};

class Dijkstra {
public:
    // Read-only point-to-point search with events. Normal queries do not store events.
    static DijkstraTrace trace(const Graph& graph, const NodeId& source, const NodeId& target,
                               WeightMetric metric = WeightMetric::Distance);
    static ShortestPaths single_source(const Graph& graph, const NodeId& source,
                                      WeightMetric metric = WeightMetric::Distance);
    static PathResult shortest_path(const Graph& graph, const NodeId& source,
                                    const NodeId& target,
                                    WeightMetric metric = WeightMetric::Distance);
private:
    static ShortestPaths search(const Graph& graph, const NodeId& source, WeightMetric metric,
                                const std::optional<NodeId>& target, DijkstraTrace* trace = nullptr);
};

}  // namespace logistics
