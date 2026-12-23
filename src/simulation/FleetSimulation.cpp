#include "logistics/simulation/FleetSimulation.h"
#include "logistics/detail/checked_math.hpp"
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <stdexcept>
#include <utility>

namespace logistics {
namespace {
double score(const OrderRoute& route, RouteStrategy strategy) {
    return strategy == RouteStrategy::ShortestDistance ? route.distance : route.cost;
}
double delivery_start(const OrderRoute& route, const OrderId& id) {
    for (const auto& stop : route.stops) {
        if (stop.action.order_id == id && stop.action.kind == OrderActionKind::Delivery) { return stop.service_start; }
    }
    throw std::logic_error("accepted route omits assigned order");
}
bool safe_id(const std::string& id) {
    for (unsigned char c : id) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-')) { return false; }
    }
    return !id.empty();
}
struct AssignmentRank {
    double primary, secondary;
    std::string vehicle;
    bool operator<(const AssignmentRank& other) const {
        if (primary != other.primary) { return primary < other.primary; }
        if (secondary != other.secondary) { return secondary < other.secondary; }
        return vehicle < other.vehicle;
    }
};
AssignmentRank rank(const Order& order, const OrderRoute& route, double extra, const std::string& id) {
    if (order.priority() == OrderPriority::Urgent) { return {delivery_start(route, order.id()), extra, id}; }
    return {extra, route.finish_time, id};
}
std::string csv(const std::string& value) {
    std::string out = "\"";
    for (const auto c : value) { if (c == '"') { out += c; } out += c; }
    return out + '"';
}
}  // namespace

FleetSimulation::FleetSimulation(Graph graph, VehicleSpecs vehicles, OrderList orders,
                                 Minutes start, SimulationOptions options, RouteStrategy strategy)
    : graph_(std::make_shared<Graph>(std::move(graph))), clock_(std::make_shared<SimClock>(start, options.step_minutes)),
      specs_(std::move(vehicles)), options_(std::move(options)), strategy_(strategy), vehicles_(specs_.size()) {
    if (specs_.empty()) { throw std::invalid_argument("fleet requires at least one vehicle"); }
    const auto roads = graph_->roads_by_id();
    const auto count = graph_->edge_count();
    for (std::size_t i = 0; i < count; ++i) {
        const auto& edge = *roads[i];
        road_index_.insert(edge.id(), i);
        background_.push_back({edge.id(), edge.time(), edge.traffic_status()});
    }
    structures::IdSet ids;
    for (const auto& spec : specs_) {
        const auto* warehouse = graph_->find_node(spec.warehouse);
        if (!safe_id(spec.id) || !ids.insert(spec.id) || !warehouse || warehouse->type() != NodeType::Warehouse ||
            !std::isfinite(spec.capacity_kg) || spec.capacity_kg < 0) {
            throw std::invalid_argument("invalid/duplicate fleet vehicle, warehouse or capacity");
        }
    }
    structures::IdSet order_ids;
    for (const auto& order : orders) {
        if (!order_ids.insert(order.id())) { throw std::invalid_argument("duplicate initial order ID"); }
        if (order.release_time() > start) { throw std::invalid_argument("initial order has not been released"); }
    }
    // Urgency, then deadline, then ID: no input-container iteration-order dependence.
    orders.sort_for_dispatch();
    auto allocated = std::make_unique<OrderList[]>(specs_.size());
    auto plans = std::make_unique<OrderRoute[]>(specs_.size());
    for (const auto& order : orders) {
        std::optional<std::size_t> selected;
        InsertionResult best;
        AssignmentRank best_key{};
        std::string failures;
        for (std::size_t i = 0; i < specs_.size(); ++i) {
            if (order.pickup_node_id() != specs_[i].warehouse) { failures += specs_[i].id + ": initial cargo at a different warehouse; "; continue; }
            auto candidate_orders = allocated[i]; candidate_orders.push_back(order);
            OrderPlanningContext ctx;
            ctx.start_node = ctx.warehouse = specs_[i].warehouse; ctx.start_time = start;
            ctx.capacity = specs_[i].capacity_kg; ctx.unload_minutes = options_.unload_minutes; ctx.strategy = strategy_;
            ctx.orders = candidate_orders;
            for (const auto& cargo : candidate_orders) { ctx.current_load = detail::checked_sum(ctx.current_load, cargo.quantity()); }
            ShortestPathCache cache(options_.path_cache_capacity);
            auto candidate = DynamicOrder::initial(*graph_, ctx, &cache);
            if (!candidate.accepted) { failures += specs_[i].id + ": " + candidate.reason + "; "; continue; }
            const auto extra = score(candidate.route, strategy_) - score(plans[i], strategy_);
            const auto key = rank(order, candidate.route, extra, specs_[i].id);
            if (!selected || key < best_key) { selected = i; best_key = key; best = std::move(candidate); }
        }
        if (selected) {
            allocated[*selected].push_back(order); plans[*selected] = best.route;
            ownership_.assign(order.id(), specs_[*selected].id);
            assignments_.push_back({start, order.id(), specs_[*selected].id, true, "initial assignment: " + best.reason, best.route.nodes});
        } else { assignments_.push_back({start, order.id(), std::nullopt, false, failures, {}}); }
    }
    for (std::size_t i = 0; i < specs_.size(); ++i) {
        auto vehicle_options = options_; vehicle_options.vehicle_id = specs_[i].id; vehicle_options.capacity_kg = specs_[i].capacity_kg;
        vehicles_[i].reset(new Simulation(graph_, clock_, specs_[i].warehouse, std::move(allocated[i]), vehicle_options, strategy_));
        vehicles_[i]->prepare_traffic();  // Expose remaining paths even before traffic is enabled.
    }
}
const Simulation& FleetSimulation::vehicle(const std::string& id) const {
    for (const auto& vehicle : vehicles_) { if (vehicle->vehicle().id() == id) { return *vehicle; } }
    throw std::invalid_argument("unknown fleet vehicle: " + id);
}
bool FleetSimulation::finished() const noexcept {
    for (const auto& vehicle : vehicles_) { if (!vehicle->finished()) { return false; } }
    return true;
}
FleetAssignment FleetSimulation::insert_order(const Order& order) {
    FleetAssignment assignment{clock_->now(), order.id(), std::nullopt, false, "", {}};
    if (ownership_.find(order.id())) { assignment.reason = "duplicate assigned order ID (including completed orders)"; }
    else {
        std::optional<std::size_t> selected;
        AssignmentRank best_key{};
        for (std::size_t i = 0; i < specs_.size(); ++i) {
            const auto& vehicle = *vehicles_[i];
            const auto candidate = vehicle.preview_order(order);
            if (!candidate.accepted) { assignment.reason += specs_[i].id + ": " + candidate.reason + "; "; continue; }
            const auto extra = score(candidate.route, strategy_) - score(vehicle.remaining_order_route(), strategy_);
            const auto key = rank(order, candidate.route, extra, specs_[i].id);
            if (!selected || key < best_key) { selected = i; best_key = key; }
        }
        if (selected) {
            auto accepted = vehicles_[*selected]->insert_order(order);
            if (!accepted.accepted) { throw std::logic_error("fleet insertion changed after read-only feasibility check"); }
            assignment.accepted = true; assignment.vehicle_id = specs_[*selected].id;
            assignment.reason = accepted.reason; assignment.path = std::move(accepted.route.nodes);
            ownership_.assign(order.id(), *assignment.vehicle_id);
        }
    }
    assignments_.push_back(assignment);
    return assignment;
}
void FleetSimulation::enable_traffic(TrafficOptions options) {
    TrafficSimulator candidate(options);
    const auto next = detail::checked_sum(clock_->now(), options.interval_minutes);
    if (next <= clock_->now()) { throw std::invalid_argument("traffic interval below clock precision"); }
    traffic_ = std::move(candidate); next_traffic_ = next;
}
bool FleetSimulation::cancel_order(const OrderId& id, std::string& reason) {
    const auto owner = ownership_.find(id);
    if (!owner) { reason = "unknown accepted order"; return false; }
    for (const auto& vehicle : vehicles_) {
        if (vehicle->vehicle().id() == *owner) { return vehicle->cancel_order(id, reason); }
    }
    throw std::logic_error("missing order owner");
}
TrafficUpdate FleetSimulation::effective(const TrafficUpdate& update, const IncidentList& incidents) const {
    auto result = update;
    if (update.status == TrafficStatus::Closed) { return result; }
    for (const auto& event : incidents) {
        if (event.active && (event.kind == "rain" || event.road_id == update.road_id)) {
            result.time *= event.multiplier;
            if (!std::isfinite(result.time)) { throw std::overflow_error("incident travel time overflow"); }
            result.status = TrafficStatus::Congested;
        }
    }
    return result;
}
const TrafficUpdate& FleetSimulation::background_traffic(const RoadId& id) const {
    const auto* slot = road_index_.find(id);
    if (!slot) { throw std::out_of_range("unknown road"); }
    return background_[*slot];
}
void FleetSimulation::apply_traffic(const TrafficUpdates& updates) {
    TrafficSimulator::validate(*graph_, clock_->now(), updates);
    TrafficUpdates composed;
    for (const auto& update : updates) {
        composed.push_back(effective(update, incidents_));
    }
    publish_traffic(composed);
    for (const auto& update : updates) {
        auto& stored = background_[*road_index_.find(update.road_id)];
        stored.time = update.time;
        stored.status = update.status;
    }
}
void FleetSimulation::replace_incidents(IncidentList incidents) {
    TrafficUpdates updates;
    for (const auto& entry : background_) {
        const auto value = effective(entry, incidents);
        const auto* edge = graph_->find_edge_by_id(entry.road_id);
        if (edge->time() != value.time || edge->traffic_status() != value.status) { updates.push_back(value); }
    }
    publish_traffic(updates); incidents_ = std::move(incidents);
}
std::string FleetSimulation::start_incident(const std::string& kind, Minutes duration, const RoadId& road, double multiplier) {
    if ((kind != "rain" && kind != "accident") || !std::isfinite(duration) || duration <= 0 || duration > 1440 || incidents_.size() >= 1000) {
        throw std::invalid_argument("invalid event kind/duration or event limit reached");
    }
    if (kind == "rain" && !road.empty()) { throw std::invalid_argument("rain applies to the whole network"); }
    if (kind == "accident") {
        const auto* e = graph_->find_edge_by_id(road);
        if (!e || e->traffic_status() == TrafficStatus::Closed) { throw std::invalid_argument("accident requires an open road"); }
    }
    for (const auto& event : incidents_) {
        if (event.active && event.kind == kind && (kind == "rain" || event.road_id == road)) { throw std::invalid_argument("event already active"); }
    }
    if (multiplier == 0) { multiplier = kind == "rain" ? 1.5 : 3; }
    if (!std::isfinite(multiplier) || multiplier < 1.2 || multiplier > 5) { throw std::invalid_argument("event multiplier must be in [1.2,5]"); }
    const auto end = detail::checked_sum(clock_->now(), duration);
    if (end <= clock_->now()) { throw std::invalid_argument("event duration below clock precision"); }
    const auto id = "EV" + std::to_string(incidents_.size() + 1);
    auto next = incidents_; next.push_back({id, kind, road, clock_->now(), end, multiplier, true, std::nullopt, {}});
    replace_incidents(std::move(next)); return id;
}
void FleetSimulation::end_incident(const std::string& id) {
    auto next = incidents_;
    Incident* found = nullptr;
    for (std::size_t i = 0; i < next.size(); ++i) {
        if (next[i].id == id) { found = &next[i]; break; }
    }
    if (!found || !found->active) { throw std::invalid_argument("event is not active"); }
    found->active = false; found->ended_at = clock_->now(); found->end_reason = "manual";
    replace_incidents(std::move(next));
}
void FleetSimulation::expire_incidents() {
    auto next = incidents_; bool changed = false;
    for (std::size_t i = 0; i < next.size(); ++i) {
        auto& event = next[i];
        if (event.active && event.end <= clock_->now()) {
            event.active = false; event.ended_at = clock_->now(); event.end_reason = "expired"; changed = true;
        }
    }
    if (changed) { replace_incidents(std::move(next)); }
}
void FleetSimulation::publish_traffic(const TrafficUpdates& updates) {
    const auto changes = TrafficSimulator::validate(*graph_, clock_->now(), updates);
    structures::IdSet triggers;
    for (const auto& change : changes) { if (change.triggers_replan) { triggers.insert(change.road_id); } }
    auto candidate = *graph_;
    TrafficSimulator::apply(candidate, clock_->now(), updates);
    struct PendingRepair {
        OrderPlanningContext context;
        OrderRoute old;
        ReplanResult result;
    };
    auto pending = std::make_unique<PendingRepair[]>(specs_.size());
    for (std::size_t i = 0; i < specs_.size(); ++i) {
        auto& repair = pending[i];
        repair.context = vehicles_[i]->order_context();
        repair.old = vehicles_[i]->remaining_order_route();
        repair.result = Replanner::repair(candidate, repair.context, repair.old, triggers, &vehicles_[i]->path_cache_);
    }
    // All routes have been checked before publishing a single shared graph update.
    *graph_ = std::move(candidate);
    for (std::size_t i = 0; i < specs_.size(); ++i) {
        auto& repair = pending[i];
        vehicles_[i]->commit_traffic(changes, std::move(repair.result), repair.old, repair.context);
    }
}
void FleetSimulation::advance() { advance(clock_->step()); }
void FleetSimulation::advance(Minutes minutes) {
    if (!std::isfinite(minutes) || minutes <= 0) { throw std::invalid_argument("advance must be finite and positive"); }
    const auto target = detail::checked_sum(clock_->now(), minutes);
    if (target <= clock_->now()) { throw std::overflow_error("step is below clock precision"); }
    // Idle vehicles remain on this timeline and can accept later released orders.
    while (clock_->now() < target) {
        auto next = traffic_ ? detail::smaller(target, next_traffic_) : target;
        for (const auto& vehicle : vehicles_) { if (!vehicle->finished_) { next = detail::smaller(next, vehicle->phase_end_); } }
        for (const auto& event : incidents_) { if (event.active) { next = detail::smaller(next, event.end); } }
        clock_->advance(next - clock_->now());
        for (const auto& vehicle : vehicles_) {
            vehicle->update_travel_remaining();
        }
        expire_incidents();
        if (traffic_ && next == next_traffic_) {
            auto background_graph = *graph_;
            for (const auto& entry : background_) {
                const auto* e = background_graph.find_edge_by_id(entry.road_id);
                if (e->traffic_status() != TrafficStatus::Closed) { background_graph.update_edge_traffic(e->from_id(), e->to_id(), entry.time, entry.status); }
            }
            apply_traffic(traffic_->sample(background_graph));
            next_traffic_ = detail::checked_sum(next_traffic_, traffic_->options().interval_minutes);
            if (next_traffic_ <= next) { throw std::overflow_error("traffic interval below clock precision"); }
        }
        // Every vehicle observes road changes before departing at the same timestamp.
        for (const auto& vehicle : vehicles_) {
            if (!vehicle->finished_ && next == vehicle->phase_end_) { vehicle->finish_phase(); vehicle->settle_instant_events(); }
        }
    }
    for (const auto& vehicle : vehicles_) { vehicle->record("fleet_tick"); vehicle->history_.push_back(vehicle->snapshot()); }
}
structures::IdList FleetSimulation::waiting_pickups(const NodeId& pickup_node) const {
    structures::IdList result;
    for (const auto& vehicle : vehicles_) {
        const auto waiting = vehicle->waiting_pickups(pickup_node);
        result.append(waiting);
    }
    return result;
}
void FleetSimulation::write_log(std::ostream& out) const {
    for (const auto& event : incidents_) {
        out << '[' << SimClock::format(event.start) << "] incident=" << event.id << " kind=" << event.kind
            << " road=" << event.road_id << " multiplier=" << event.multiplier << " active=" << event.active;
        if (event.ended_at) { out << " ended=" << SimClock::format(*event.ended_at) << " reason=" << event.end_reason; }
        out << '\n';
    }
    for (const auto& assignment : assignments_) {
        out << '[' << SimClock::format(assignment.time) << "] order=" << assignment.order_id
            << " accepted=" << assignment.accepted << " vehicle=" << assignment.vehicle_id.value_or("none")
            << " reason=" << assignment.reason << " path=";
        for (const auto& node : assignment.path) { out << node << ' '; }
        out << '\n';
    }
    std::size_t delivered = 0, late = 0; double penalty = 0;
    for (const auto& vehicle : vehicles_) {
        out << "--- Fleet vehicle " << vehicle->vehicle().id() << " ---\n";
        vehicle->write_log(out);
        const auto snapshot = vehicle->snapshot();
        delivered += snapshot.delivered_count; late += snapshot.late_count;
        penalty = detail::checked_sum(penalty, snapshot.penalty_points);
    }
    out << "Fleet complete: delivered=" << delivered << " late=" << late << " penalty=" << penalty << '\n';
}
void FleetSimulation::export_csv(const std::filesystem::path& directory) const {
    std::filesystem::create_directories(directory);
    for (const auto& vehicle : vehicles_) { vehicle->export_csv(directory / vehicle->vehicle().id()); }
    std::ofstream settings(directory / "traffic_options.csv", std::ios::binary);
    if (!settings) { throw std::runtime_error("cannot create fleet traffic options CSV"); }
    settings.exceptions(std::ios::badbit | std::ios::failbit); settings.imbue(std::locale::classic());
    settings << std::setprecision(std::numeric_limits<double>::max_digits10);
    settings << "random_enabled,interval_minutes,fraction,min_multiplier,max_multiplier,seed\n";
    if (traffic_) {
        const auto& o = traffic_->options();
        settings << "1," << o.interval_minutes << ',' << o.fraction << ',' << o.min_multiplier << ',' << o.max_multiplier << ',' << o.seed << '\n';
    } else { settings << "0,,,,,\n"; }
    settings.flush();
    std::ofstream out(directory / "assignments.csv", std::ios::binary);
    if (!out) { throw std::runtime_error("cannot create fleet assignments CSV"); }
    out.exceptions(std::ios::badbit | std::ios::failbit); out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<double>::max_digits10);
    out << "time,order_id,vehicle_id,accepted,reason,path\n";
    for (const auto& assignment : assignments_) {
        std::string path;
        for (const auto& node : assignment.path) { if (!path.empty()) { path += " -> "; } path += node; }
        out << assignment.time << ',' << csv(assignment.order_id) << ',' << csv(assignment.vehicle_id.value_or(""))
            << ',' << assignment.accepted << ',' << csv(assignment.reason) << ',' << csv(path) << '\n';
    }
    out.flush();
    std::ofstream incident_file(directory / "incidents.csv", std::ios::binary);
    if (!incident_file) { throw std::runtime_error("cannot create incidents CSV"); }
    incident_file.exceptions(std::ios::badbit | std::ios::failbit);
    incident_file.imbue(std::locale::classic());
    incident_file << std::setprecision(std::numeric_limits<double>::max_digits10);
    incident_file << "id,kind,road_id,start,end,multiplier,active,ended_at,end_reason\n";
    for (const auto& e : incidents_) {
        incident_file << csv(e.id) << ',' << csv(e.kind) << ',' << csv(e.road_id) << ',' << e.start << ',' << e.end
            << ',' << e.multiplier << ',' << e.active << ',';
        if (e.ended_at) { incident_file << *e.ended_at; }
        incident_file << ',' << csv(e.end_reason) << '\n';
    }
    incident_file.flush();
}
}  // namespace logistics
