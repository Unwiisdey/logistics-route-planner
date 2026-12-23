#pragma once
#include "logistics/structures/SequenceSize.h"
#include "logistics/planning/DynamicOrder.h"
#include <initializer_list>
#include <memory>

namespace logistics {
struct DeliveryRecord {
    OrderId order_id;
    NodeId node_id;
    double quantity{0.0};
    std::optional<TimeWindow> window;
    std::optional<Minutes> arrival;
    std::optional<Minutes> service_start;
    std::optional<Minutes> delivered_at;
    Minutes late_minutes{0.0};
    double penalty_points{0.0};
    NodeId pickup_node_id;
    NodeId warehouse_id;  // Legacy read-only result alias of pickup_node_id.
    OrderPriority priority{OrderPriority::Normal};
    bool loaded{true};
    std::optional<Minutes> picked_up_at;
    std::optional<Minutes> cancelled_at;
};
struct SimulationSnapshot {
    Minutes time{0.0};
    VehicleStatus status{VehicleStatus::Idle};
    std::optional<NodeId> node_id;
    std::optional<RoadId> edge_id;
    NodeId from_id;
    NodeId to_id;
    Minutes remaining_minutes{0.0};  // Current travel, waiting or unloading phase.
    double progress{0.0};
    double x{0.0};
    double y{0.0};
    double load{0.0};
    std::size_t completed_edges{0};
    std::size_t delivered_count{0};
    std::size_t late_count{0};
    double penalty_points{0.0};
    bool finished{false};
    std::size_t route_revision{0};
    std::optional<Minutes> estimated_return;
    std::optional<Minutes> next_arrival;
    OrderId next_order;
    std::size_t traffic_version{0};
    std::size_t completed_traversals{0};
    structures::IdList future_nodes;
    structures::IdList future_roads;
};
struct SimulationEvent {
    SimulationSnapshot state;
    std::string kind;
    std::string detail;
};
struct OrderInsertionRecord {
    Minutes time;
    OrderId order_id;
    bool accepted;
    std::string reason;
    Minutes anchor_time;
    structures::IdList new_path;
};
struct RouteRevision {
    std::size_t id;
    OrderRoute route;
};
struct ReplanningRecord {
    Minutes time;
    Minutes anchor_time;
    std::string reason;
    structures::IdList before;
    structures::IdList after;
    std::size_t searched_legs;
    Minutes estimated_return;
    structures::IdList predicted_late;
};

struct Traversal {
    Minutes time;
    RoadId road;
};

class Deliveries : public structures::SequenceSize {
public:
    const DeliveryRecord* begin() const noexcept { return data_.get(); }
    const DeliveryRecord* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    const DeliveryRecord& operator[](std::size_t i) const { return data_[checked(i)]; }
    DeliveryRecord& operator[](std::size_t i) { return data_[checked(i)]; }
    const DeliveryRecord& front() const { return (*this)[0]; }
    const DeliveryRecord& back() const { return (*this)[size_ - 1]; }
    void push_back(DeliveryRecord item);
private:
    std::unique_ptr<DeliveryRecord[]> data_;
};

class EventLog : public structures::SequenceSize {
public:
    const SimulationEvent* begin() const noexcept { return data_.get(); }
    const SimulationEvent* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    const SimulationEvent& operator[](std::size_t i) const { return data_[checked(i)]; }
    const SimulationEvent& front() const { return (*this)[0]; }
    const SimulationEvent& back() const { return (*this)[size_ - 1]; }
    void push_back(SimulationEvent item);
private:
    std::unique_ptr<SimulationEvent[]> data_;
};

class SnapshotLog : public structures::SequenceSize {
public:
    const SimulationSnapshot* begin() const noexcept { return data_.get(); }
    const SimulationSnapshot* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    const SimulationSnapshot& operator[](std::size_t i) const { return data_[checked(i)]; }
    const SimulationSnapshot& front() const { return (*this)[0]; }
    const SimulationSnapshot& back() const { return (*this)[size_ - 1]; }
    void push_back(SimulationSnapshot item);
private:
    std::unique_ptr<SimulationSnapshot[]> data_;
};

class InsertionLog : public structures::SequenceSize {
public:
    const OrderInsertionRecord* begin() const noexcept { return data_.get(); }
    const OrderInsertionRecord* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    const OrderInsertionRecord& operator[](std::size_t i) const { return data_[checked(i)]; }
    const OrderInsertionRecord& front() const { return (*this)[0]; }
    const OrderInsertionRecord& back() const { return (*this)[size_ - 1]; }
    void push_back(OrderInsertionRecord item);
private:
    std::unique_ptr<OrderInsertionRecord[]> data_;
};

class RevisionLog : public structures::SequenceSize {
public:
    const RouteRevision* begin() const noexcept { return data_.get(); }
    const RouteRevision* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    const RouteRevision& operator[](std::size_t i) const { return data_[checked(i)]; }
    const RouteRevision& front() const { return (*this)[0]; }
    const RouteRevision& back() const { return (*this)[size_ - 1]; }
    void push_back(RouteRevision item);
private:
    std::unique_ptr<RouteRevision[]> data_;
};

class ReplanLog : public structures::SequenceSize {
public:
    const ReplanningRecord* begin() const noexcept { return data_.get(); }
    const ReplanningRecord* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    const ReplanningRecord& operator[](std::size_t i) const { return data_[checked(i)]; }
    const ReplanningRecord& front() const { return (*this)[0]; }
    const ReplanningRecord& back() const { return (*this)[size_ - 1]; }
    void push_back(ReplanningRecord item);
private:
    std::unique_ptr<ReplanningRecord[]> data_;
};

class TraversalLog : public structures::SequenceSize {
public:
    const Traversal* begin() const noexcept { return data_.get(); }
    const Traversal* end() const noexcept { return size_ ? begin() + size_ : begin(); }
    const Traversal& operator[](std::size_t i) const { return data_[checked(i)]; }
    void push_back(Traversal item);
private:
    std::unique_ptr<Traversal[]> data_;
};
}  // namespace logistics
