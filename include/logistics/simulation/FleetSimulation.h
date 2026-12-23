#pragma once
#include "logistics/simulation/Simulation.h"
#include "logistics/simulation/FleetRecords.h"

namespace logistics {
// One logical timeline and one mutable road network, independently owned cargo/routes.
// Discrete-event execution is sequential and deterministic, not one thread per vehicle.
class FleetSimulation {
public:
    FleetSimulation(Graph graph, VehicleSpecs vehicles, OrderList initial_orders,
                    Minutes start = 480, SimulationOptions options = {},
                    RouteStrategy strategy = RouteStrategy::ShortestDistance);
    FleetAssignment insert_order(const Order& order);
    bool cancel_order(const OrderId& id, std::string& reason);
    std::string start_incident(const std::string& kind, Minutes duration, const RoadId& road = {}, double multiplier = 0);
    void end_incident(const std::string& id);
    const IncidentList& incidents() const noexcept { return incidents_; }
    const TrafficUpdate& background_traffic(const RoadId& id) const;
    void enable_traffic(TrafficOptions options = {});
    void apply_traffic(const TrafficUpdates& updates);
    void advance();
    void advance(Minutes minutes);
    bool finished() const noexcept;
    const Graph& network() const noexcept { return *graph_; }
    const SimClock& clock() const noexcept { return *clock_; }
    const Simulation& vehicle(const std::string& id) const;
    const VehicleSpecs& vehicle_specs() const noexcept { return specs_; }
    const Ownership& ownership() const noexcept { return ownership_; }
    const Assignments& assignments() const noexcept { return assignments_; }
    structures::IdList waiting_pickups(const NodeId& pickup_node) const;
    void write_log(std::ostream& output) const;
    void export_csv(const std::filesystem::path& directory) const;
private:
    void publish_traffic(const TrafficUpdates& updates);
    TrafficUpdate effective(const TrafficUpdate& update, const IncidentList& incidents) const;
    void replace_incidents(IncidentList incidents);
    void expire_incidents();
    structures::IdIndex road_index_;
    TrafficUpdates background_;
    IncidentList incidents_;
    std::shared_ptr<Graph> graph_;
    std::shared_ptr<SimClock> clock_;
    VehicleSpecs specs_;
    SimulationOptions options_;
    RouteStrategy strategy_;
    // Fleet size is fixed for one run. Each vehicle owns an independent simulation.
    struct Vehicles {
        using Slot = std::unique_ptr<Simulation>;
        explicit Vehicles(std::size_t n) : slots(std::make_unique<Slot[]>(n)), count(n) {}
        const Slot* begin() const noexcept { return slots.get(); }
        const Slot* end() const noexcept { return slots.get() + count; }
        Slot& operator[](std::size_t i) { return slots[i]; }
        std::unique_ptr<Slot[]> slots;
        std::size_t count;
    } vehicles_;
    Ownership ownership_;
    Assignments assignments_;
    std::optional<TrafficSimulator> traffic_;
    Minutes next_traffic_{0};
};
}  // namespace logistics
