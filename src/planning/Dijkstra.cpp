#include "logistics/planning/Dijkstra.h"
#include "logistics/detail/checked_math.hpp"

#include "logistics/structures/MinHeap.h"
#include "../structures/Growth.h"
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace logistics {

SearchEvents::SearchEvents(const SearchEvents& other)
    : data_(std::make_unique<DijkstraEvent[]>(other.size_)), size_(other.size_), capacity_(size_) {
    for (std::size_t i = 0; i < size_; ++i) { data_[i] = other.data_[i]; }
}

SearchEvents::SearchEvents(SearchEvents&& other) noexcept
    : data_(std::move(other.data_)), size_(std::exchange(other.size_, 0)),
      capacity_(std::exchange(other.capacity_, 0)) {}

SearchEvents& SearchEvents::operator=(SearchEvents other) noexcept {
    data_ = std::move(other.data_);
    size_ = other.size_;
    capacity_ = other.capacity_;
    return *this;
}

void SearchEvents::push_back(DijkstraEvent event) {
    if (size_ == capacity_) {
        const auto capacity = structures::detail::next_capacity(capacity_, sizeof(DijkstraEvent));
        auto expanded = std::make_unique<DijkstraEvent[]>(capacity);
        for (std::size_t i = 0; i < size_; ++i) { expanded[i] = std::move(data_[i]); }
        data_ = std::move(expanded);
        capacity_ = capacity;
    }
    data_[size_++] = std::move(event);
}

ShortestPaths::ShortestPaths(const Graph& graph, const NodeId& source)
    : source_(source), labels_(new Label[graph.node_count()]) {
    for (const auto& entry : graph.nodes()) { index_.insert(entry.first, index_.size()); }
    labels_[position(source)].distance = 0.0;
}

std::size_t ShortestPaths::position(const NodeId& id) const {
    const auto* index = index_.find(id);
    if (!index) { throw std::invalid_argument("unknown shortest-path target: " + id); }
    return *index;
}

std::optional<double> ShortestPaths::distance_to(const NodeId& target) const {
    const auto distance = labels_[position(target)].distance;
    return std::isfinite(distance) ? std::optional<double>(distance) : std::nullopt;
}

PathResult ShortestPaths::path_to(const NodeId& target) const {
    PathResult result;
    if (!distance_to(target)) {
        return result;
    }
    result.reachable = true;
    NodeId current = target;
    result.node_sequence.push_back(current);
    while (current != source_) {
        const auto& edge = labels_[position(current)].predecessor.value();
        result.road_sequence.push_back(edge.id());
        current = edge.from_id();
        result.node_sequence.push_back(current);
    }
    result.node_sequence.reverse();
    result.road_sequence.reverse();
    for (std::size_t index = 1; index < result.node_sequence.size(); ++index) {
        const auto& edge = labels_[position(result.node_sequence[index])].predecessor.value();
        result.total_distance_km = detail::checked_sum(result.total_distance_km, edge.distance());
        result.total_travel_minutes = detail::checked_sum(result.total_travel_minutes, edge.time());
        result.total_cost_yuan = detail::checked_sum(result.total_cost_yuan, edge.cost());
    }
    return result;
}

ShortestPaths Dijkstra::single_source(const Graph& graph, const NodeId& source, WeightMetric metric) {
    return search(graph, source, metric, std::nullopt);
}

ShortestPaths Dijkstra::search(const Graph& graph, const NodeId& source, WeightMetric metric,
                               const std::optional<NodeId>& target, DijkstraTrace* trace) {
    if (!graph.find_node(source)) {
        throw std::invalid_argument("unknown shortest-path source: " + source);
    }
    if (metric != WeightMetric::Distance && metric != WeightMetric::Cost && metric != WeightMetric::Time) {
        throw std::invalid_argument("invalid shortest-path weight metric");
    }
    ShortestPaths result(graph, source);
    structures::MinHeap queue;
    queue.push(0.0, source);
    const auto finite = [](double value) -> std::optional<double> {
        return std::isfinite(value) ? std::optional<double>(value) : std::nullopt;
    };
    if (trace) { trace->events.push_back({"initialize", source, {}, {}, 0.0, std::nullopt}); }
    while (!queue.empty()) {
        const auto [distance, node_id] = queue.top();
        queue.pop();
        if (trace) { trace->events.push_back({"pop", node_id, {}, {}, distance, std::nullopt}); }
        const double known = result.labels_[result.position(node_id)].distance;
        if (distance != known) {
            if (trace) { trace->events.push_back({"skip", node_id, {}, {}, distance, known}); }
            continue;  // Discard stale heap entries after a shorter relaxation.
        }
        if (trace) { trace->events.push_back({"settle", node_id, {}, {}, distance, std::nullopt}); }
        if (target && node_id == *target) { break; }  // Point-to-point queries stop at the settled target.
        // Adjacency links and heap ties both use NodeId order.
        for (const auto& edge : graph.outgoing_edges(node_id)) {
            if (edge.traffic_status() == TrafficStatus::Closed) { continue; }
            auto& label = result.labels_[result.position(edge.to_id())];
            auto& best = label.distance;
            const double weight = edge.weight(metric);
            // An overflowing detour must not invalidate other, finite shortest paths.
            if (weight > std::numeric_limits<double>::max() - distance) {
                if (trace) { trace->events.push_back({"overflow", edge.to_id(), node_id, edge.id(), std::nullopt, finite(best)}); }
                continue;
            }
            const double candidate = distance + weight;
            if (trace) { trace->events.push_back({"check", edge.to_id(), node_id, edge.id(), candidate, finite(best)}); }
            // Strict improvement is essential: zero-weight cycles must not rewrite parents.
            if (candidate < best) {
                const auto previous = trace ? finite(best) : std::nullopt;
                best = candidate;
                label.predecessor = edge;
                queue.push(candidate, edge.to_id());
                if (trace) { trace->events.push_back({"relax", edge.to_id(), node_id, edge.id(), candidate, previous}); }
            } else if (trace) {
                trace->events.push_back({"keep", edge.to_id(), node_id, edge.id(), candidate, finite(best)});
            }
        }
    }
    return result;
}
DijkstraTrace Dijkstra::trace(const Graph& graph, const NodeId& source, const NodeId& target, WeightMetric metric) {
    if (!graph.find_node(target)) { throw std::invalid_argument("unknown shortest-path target: " + target); }
    DijkstraTrace trace;
    trace.result = search(graph, source, metric, target, &trace).path_to(target);
    trace.events.push_back({trace.result.reachable ? "finish" : "unreachable", target, {}, {}, std::nullopt, std::nullopt});
    return trace;
}

PathResult Dijkstra::shortest_path(const Graph& graph, const NodeId& source,
                                   const NodeId& target, WeightMetric metric) {
    if (!graph.find_node(target)) {
        throw std::invalid_argument("unknown shortest-path target: " + target);
    }
    return search(graph, source, metric, target).path_to(target);
}

}  // namespace logistics
