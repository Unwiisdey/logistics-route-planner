#pragma once
#include "logistics/planning/Planner.h"
#include "logistics/simulation/SimClock.h"
#include "logistics/planning/DynamicOrder.h"
#include "logistics/planning/Replanner.h"
#include "logistics/traffic/TrafficSimulator.h"
#include "logistics/simulation/SimulationRecords.h"
#include "logistics/structures/TaskDeque.h"
#include <filesystem>
#include <iosfwd>
#include <memory>

namespace logistics {
struct SimulationOptions {
    Minutes step_minutes{5.0};
    Minutes unload_minutes{2.0};
    double late_penalty_per_minute{1.0};  // Ceil(actual late minutes) times this rate.
    std::string vehicle_id{"V01"};
    double capacity_kg{1000.0};
    std::size_t path_cache_capacity{256};
};
class Simulation {
public:
    // Own a network/route copy; later traffic changes enter only through Simulation.
    Simulation(Graph graph, RoutePlan route, SimulationOptions options = {});
    // Strict initial planning with independent order IDs (including several orders at one node).
    Simulation(Graph graph, const NodeId& warehouse, OrderList orders, Minutes start,
               SimulationOptions options = {}, RouteStrategy strategy = RouteStrategy::ShortestDistance);
    Simulation(const Simulation&) = delete;
    Simulation& operator=(const Simulation&) = delete;
    Simulation(Simulation&&) noexcept = default;
    Simulation& operator=(Simulation&&) noexcept = default;
    InsertionResult preview_order(const Order& order) const;
    InsertionResult insert_order(const Order& order);
    bool cancel_order(const OrderId& id, std::string& reason);
    void enable_traffic(TrafficOptions options = {});
    void apply_traffic(const TrafficUpdates& updates);
    const Graph& network() const noexcept { return *graph_; }
    const PathCacheStats& path_cache_stats() const noexcept { return path_cache_.stats(); }
    const TrafficChanges& traffic_changes() const noexcept { return traffic_changes_; }
    const ReplanLog& replanning_records() const noexcept { return replanning_records_; }
    void advance();
    void advance(Minutes minutes);
    void wait_until(Minutes time);  // Only after returning, for future released orders.
    bool finished() const noexcept { return finished_; }
    std::optional<Minutes> completed_at() const noexcept { return returned_at_; }
    const SimClock& clock() const noexcept { return *clock_; }
    const Vehicle& vehicle() const noexcept { return vehicle_; }
    const RouteTiming& expected_timing() const noexcept { return timing_; }
    const DeliveryRecord& delivery(const OrderId& id) const { return deliveries_[order_index(id)]; }
    const Deliveries& deliveries() const noexcept { return deliveries_; }
    const EventLog& events() const noexcept { return events_; }
    const SnapshotLog& history() const noexcept { return history_; }
    const InsertionLog& insertions() const noexcept { return insertions_; }
    const RevisionLog& route_revisions() const noexcept { return revisions_; }
    SimulationSnapshot snapshot() const;
    structures::IdList remaining_deliveries() const;
    ActionList remaining_actions() const;
    structures::IdList waiting_pickups(const NodeId& pickup_node) const;
    std::optional<Minutes> estimated_service(const OrderId& id) const;
    void write_log(std::ostream& output) const;
    // Also exports the static route/network CSVs understood by plot_network.py.
    void export_csv(const std::filesystem::path& directory) const;
private:
    friend class FleetSimulation;
    Simulation(std::shared_ptr<Graph> graph, std::shared_ptr<SimClock> clock, const NodeId& warehouse,
               OrderList orders, SimulationOptions options, RouteStrategy strategy);
    InsertionResult plan_insertion(const Order& order, ShortestPathCache* cache) const;
    void commit_traffic(const TrafficChanges& changes, ReplanResult repaired,
                        const OrderRoute& old, const OrderPlanningContext& ctx);
    void enter_node();
    void leave_node();
    void begin_unloading();
    void finish_phase();
    void update_travel_remaining();
    void settle_instant_events();
    void record(const std::string& kind, const std::string& detail = "");
    OrderPlanningContext order_context() const;
    void apply_order_route(OrderRoute route);
    bool apply_pending_route();
    std::size_t order_index(const OrderId& id) const;
    void add_order_record(const Order& order, bool loaded);
    void prepare_traffic();
    void traffic_tick();
    OrderRoute remaining_order_route() const;
    void export_traffic(const std::filesystem::path& directory) const;
    std::shared_ptr<Graph> graph_;
    RoutePlan route_;
    SimulationOptions options_;
    ShortestPathCache path_cache_;
    RouteTiming timing_;
    std::shared_ptr<SimClock> clock_;
    Vehicle vehicle_;
    Deliveries deliveries_;
    std::size_t next_static_delivery_{0};
    structures::IdIndex delivery_index_;
    std::optional<std::size_t> active_delivery_;
    std::size_t route_index_{0};
    Minutes phase_end_{0.0};
    bool finished_{false};
    std::optional<Minutes> returned_at_;
    EventLog events_;
    SnapshotLog history_;
    OrderList orders_;
    bool order_mode_{false};
    structures::TaskDeque order_actions_;
    std::optional<OrderRoute> pending_route_;
    std::size_t revision_{0};
    RevisionLog revisions_;
    InsertionLog insertions_;
    std::optional<TrafficSimulator> traffic_;
    Minutes next_traffic_{0};
    std::optional<Graph> initial_traffic_graph_;
    std::optional<OrderRoute> forecast_;
    TrafficChanges traffic_changes_;
    ReplanLog replanning_records_;
    TraversalLog traversals_;
};
}  // namespace logistics
