#pragma once

#include "logistics/model/types.hpp"

#include <optional>
#include <cstddef>
#include <string>
#include "logistics/structures/IdList.h"
#include <memory>
#include <utility>

namespace logistics {

enum class RouteStrategy { ShortestDistance, LowestCost };
enum class PlanStatus { NotPlanned, Feasible, NoFeasiblePlanFound };
enum class StopRole { Start, Delivery, Return };

struct PlannedStop {
    NodeId node_id;
    std::optional<OrderId> order_id;  // No order for a warehouse stop.
    Minutes estimated_arrival{0.0};
    Minutes estimated_delivery{0.0};
    std::size_t route_node_index{0};
    StopRole role{StopRole::Delivery};
};

// A successful tour has one stop per requested delivery plus start and return.
class StopList {
public:
    StopList() = default;
    explicit StopList(std::size_t size);
    StopList(const StopList& other);
    StopList(StopList&& other) noexcept
        : data_(std::move(other.data_)), size_(std::exchange(other.size_, 0)) {}
    StopList& operator=(StopList other) noexcept;
    void clear() noexcept { data_.reset(); size_ = 0; }
    std::size_t size() const noexcept { return size_; }
    const PlannedStop* begin() const noexcept { return data_.get(); }
    const PlannedStop* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    PlannedStop& operator[](std::size_t i) { return data_[i]; }
    const PlannedStop& operator[](std::size_t i) const { return data_[i]; }
    PlannedStop& front() { return data_[0]; }
    const PlannedStop& front() const { return data_[0]; }
    const PlannedStop& back() const { return data_[size_ - 1]; }
private:
    std::unique_ptr<PlannedStop[]> data_;
    std::size_t size_{0};
};

// An uncomputed plan must not be reported as a successful empty route.
struct RoutePlan {
    RouteStrategy strategy{RouteStrategy::ShortestDistance};
    PlanStatus status{PlanStatus::NotPlanned};
    NodeId start_node_id;
    NodeId warehouse_id;
    Minutes departure_time{0.0};
    structures::IdList requested_delivery_node_ids;
    structures::IdList unassigned_delivery_node_ids;
    structures::IdList node_sequence;  // Every traversed road endpoint, including transit nodes.
    StopList stops;
    structures::IdList road_sequence;
    double total_distance_km{0.0};
    double total_cost_yuan{0.0};
    Minutes total_travel_minutes{0.0};
    structures::IdList unassigned_order_ids;
    std::string diagnostic;
};

}  // namespace logistics
