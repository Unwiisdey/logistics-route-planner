#pragma once

#include "logistics/graph/Graph.h"
#include "logistics/planning/route_plan.hpp"

#include <optional>

namespace logistics {

struct PlanningRequest {
    NodeId warehouse_id;
    RouteStrategy strategy{RouteStrategy::ShortestDistance};
    // nullopt means all delivery points; an explicit empty list means no deliveries.
    std::optional<structures::IdList> delivery_node_ids;
    // Future replanning can start at a node other than the return warehouse.
    std::optional<NodeId> start_node_id;
    Minutes departure_time{0.0};
    std::optional<double> capacity_kg;
};

class TimeSeries {
public:
    explicit TimeSeries(std::size_t size);
    TimeSeries(const TimeSeries& other);
    TimeSeries(TimeSeries&& other) noexcept
        : data_(std::move(other.data_)), size_(std::exchange(other.size_, 0)) {}
    TimeSeries& operator=(TimeSeries other) noexcept;
    std::size_t size() const noexcept { return size_; }
    Minutes& operator[](std::size_t i) { return data_[i]; }
    Minutes operator[](std::size_t i) const { return data_[i]; }
    Minutes back() const { return data_[size_ - 1]; }
private:
    std::unique_ptr<Minutes[]> data_;
    std::size_t size_;
};

struct RouteTiming {
    RouteTiming() : RouteTiming(0) {}
    explicit RouteTiming(std::size_t size) : arrivals(size), departures(size) {}
    TimeSeries arrivals;    // One entry per road endpoint, including repeated nodes.
    TimeSeries departures;  // Includes waiting and unloading at delivery stops.
    Minutes total_wait_minutes{0.0};
    Minutes total_unload_minutes{0.0};
};

class Planner {
public:
    static RoutePlan plan(const Graph& graph, const PlanningRequest& request);
    // Evaluate a fixed route against windows; does not claim a window-feasible ordering.
    static RouteTiming schedule(const Graph& graph, const RoutePlan& plan, Minutes unload_minutes);
};

}  // namespace logistics
