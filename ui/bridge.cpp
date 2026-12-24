#include "logistics/config/ConfigLoader.h"
#include "logistics/config/OrderConfigLoader.h"
#include "logistics/simulation/FleetSimulation.h"
#include "BridgeSupport.h"
#include <cmath>
#include <iostream>
#include <sstream>

using namespace logistics;
using ui::Json;
using ui::read_editor_network;
Json identifiers(const structures::IdList& ids) {
    auto result = Json::array();
    for (const auto& id : ids) { result.push_back(id); }
    return result;
}
Json nullable(const std::optional<double>& v) { return v ? Json(*v) : Json(nullptr); }
Json nullable(const std::optional<std::string>& v) { return v ? Json(*v) : Json(nullptr); }
Json action_json(const OrderAction& action, const DeliveryRecord& record) {
    const bool pickup = action.kind == OrderActionKind::Pickup;
    return {{"kind", pickup ? "pickup" : "delivery"}, {"order_id", record.order_id},
            {"node_id", pickup ? record.pickup_node_id : record.node_id}};
}
class FleetSession {
    Graph initial_graph_;
    OrderList initial_orders_;
    std::unique_ptr<FleetSimulation> fleet_;
    Json rejected_ = Json::array();
    Json customer_rejections_ = Json::array();
    structures::IdSet requested_;
    std::size_t generated_{0}, run_id_{0};
    structures::IdIndex customer_orders_; // Order ID -> index in the assignment log.
    ui::Settings settings_;
public:
    FleetSession(const std::filesystem::path& network, const std::filesystem::path& orders)
        : initial_graph_(ConfigLoader::load_network(network)), initial_orders_(OrderConfigLoader::load(orders).initial_orders) { reset(); }
    void reset() { configure(settings_); }
    void configure(ui::Settings settings, const Graph* replacement = nullptr, bool commit = true) {
        TrafficOptions traffic;
        traffic.interval_minutes = settings.interval_seconds / 60;
        traffic.fraction = settings.fraction_percent / 100;
        traffic.seed = settings.seed;
        SimulationOptions o; o.step_minutes = 1;
        const auto& graph = replacement ? *replacement : initial_graph_;
        auto candidate = std::make_unique<FleetSimulation>(graph,
            VehicleSpecs{{"V01", "W01", settings.first_capacity}, {"V02", "W01", settings.second_capacity}},
            initial_orders_, settings.start, o,
            settings.strategy == "distance" ? RouteStrategy::ShortestDistance : RouteStrategy::LowestCost);
        for (const auto& assignment : candidate->assignments()) {
            if (!assignment.accepted) { throw std::invalid_argument("initial order cannot be assigned: " + assignment.order_id + ": " + assignment.reason); }
        }
        if (settings.traffic_enabled) { candidate->enable_traffic(traffic); }
        if (!commit) { return; }
        if (replacement) { initial_graph_ = *replacement; }
        fleet_ = std::move(candidate); settings_ = std::move(settings);
        ++run_id_;
        latest_insertion_ = nullptr;
        rejected_ = Json::array();
        customer_rejections_ = Json::array();
        requested_.clear();
        generated_ = 0;
        customer_orders_.clear();
        for (const auto& order : initial_orders_) { requested_.insert(order.id()); }
    }
    Json network() const {
        Json nodes = Json::array(), edges = Json::array();
        const auto ids = initial_graph_.sorted_node_ids();
        for (const auto& id : ids) {
            const auto& n = *initial_graph_.find_node(id);
            Json window = n.time_window() ? Json{{"earliest", n.time_window()->earliest}, {"latest", n.time_window()->latest}} : Json(nullptr);
            nodes.push_back({{"id", id}, {"type", to_string(n.type())}, {"x", n.x()}, {"y", n.y()}, {"demand", n.demand()}, {"time_window", window}});
            for (const auto& e : initial_graph_.outgoing_edges(id)) {
                edges.push_back({{"id", e.id()}, {"from_id", e.from_id()}, {"to_id", e.to_id()}, {"distance", e.distance()},
                    {"time", e.base_time()}, {"cost", e.cost()}, {"traffic_status", to_string(e.traffic_status())}});
            }
        }
        return {{"schema_version", 1}, {"nodes", nodes}, {"edges", edges}};
    }
    Json state(bool customer = false) const {
        auto nodes = Json::array(), edges = Json::array(), vehicles = Json::array(), orders = Json::array();
        ui::RecentEvents events;
        const auto sorted = fleet_->network().sorted_node_ids();
        for (const auto& id : sorted) {
            const auto& n = *fleet_->network().find_node(id);
            nodes.push_back({{"id", id}, {"type", to_string(n.type())}, {"x", n.x()}, {"y", n.y()}});
            for (const auto& e : fleet_->network().outgoing_edges(id)) {
                edges.push_back({{"id", e.id()}, {"from_id", e.from_id()}, {"to_id", e.to_id()}, {"time", e.time()},
                    {"base_time", e.base_time()}, {"distance", e.distance()}, {"cost", e.cost()}, {"traffic_status", to_string(e.traffic_status())}});
            }
        }
        for (const auto& spec : fleet_->vehicle_specs()) {
            const auto& sim = fleet_->vehicle(spec.id); const auto f = sim.snapshot();
            std::size_t total_orders = 0;
            bool tracking = false;
            for (const auto& d : sim.deliveries()) {
                if (!d.cancelled_at) { ++total_orders; }
                const auto* assignment = customer_orders_.find(d.order_id);
                if (customer && !assignment) { continue; }
                if (assignment && !d.delivered_at && !d.cancelled_at) { tracking = true; }
                Json window = d.window ? Json{{"earliest", d.window->earliest}, {"latest", d.window->latest}} : Json(nullptr);
                orders.push_back({{"id", d.order_id}, {"vehicle_id", spec.id}, {"destination", d.node_id}, {"warehouse", d.pickup_node_id}, {"pickup_node_id", d.pickup_node_id},
                    {"quantity", d.quantity}, {"priority", d.priority == OrderPriority::Urgent ? "urgent" : "normal"}, {"accepted", true},
                    {"window", window}, {"completed", nullable(d.delivered_at)}, {"pickup", nullable(d.picked_up_at)},
                    {"arrival", nullable(d.arrival)}, {"service", nullable(d.service_start)}, {"late_minutes", d.late_minutes}, {"penalty", d.penalty_points}, {"cancelled", nullable(d.cancelled_at)},
                    {"source", assignment ? "customer" : "dispatch"},
                    {"submitted_at", assignment ? Json(fleet_->assignments()[*assignment].time) : Json(nullptr)},
                    {"estimated_service", nullable(sim.estimated_service(d.order_id))}});
            }
            if (customer) {
                if (tracking) {
                    vehicles.push_back({{"id", spec.id}, {"x", f.x}, {"y", f.y}, {"status", to_string(f.status)},
                        {"from_id", f.from_id}, {"to_id", f.to_id}, {"node_id", f.node_id.value_or("")}});
                }
                continue;
            }
            Json tasks = Json::array(), traversals = Json::array(), replan = nullptr, current = nullptr;
            const auto add_task = [&](const Json& task) {
                if (tasks.empty()) { current = task; }
                tasks.push_back(task);
            };
            for (const auto& action : sim.remaining_actions()) {
                const auto& record = sim.delivery(action.order_id);
                if (record.delivered_at || record.cancelled_at ||
                    (action.kind == OrderActionKind::Pickup && record.picked_up_at)) { continue; }
                add_task(action_json(action, record));
            }
            if (!f.finished) { add_task({{"kind", "return"}, {"order_id", nullptr}, {"node_id", spec.warehouse}}); }
            for (const auto& e : sim.events()) {
                if (e.kind == "arrive") { traversals.push_back(e.detail); }
                if (e.kind == "pickup" || e.kind == "delivered_on_time" || e.kind == "delivered_late" || e.kind == "returned" || e.kind == "window_risk" || e.kind == "order_cancelled") {
                    events.add(e.state.time, {{"time", e.state.time}, {"vehicle_id", spec.id}, {"kind", e.kind}, {"detail", e.detail}});
                }
            }
            for (auto n = sim.replanning_records().size(); n > 0; --n) {
                const auto* i = &sim.replanning_records()[n - 1];
                if (i->searched_legs) {
                    replan = {{"time", i->time}, {"before", identifiers(i->before)}, {"after", identifiers(i->after)}, {"searched", i->searched_legs}, {"reason", i->reason}};
                    break;
                }
            }
            Json segment = nullptr;
            if (sim.vehicle().segment()) {
                const auto& s = *sim.vehicle().segment();
                segment = {{"id", s.road_id}, {"total", s.duration}, {"remaining", s.remaining}, {"arrival", f.time + s.remaining}};
            }
            vehicles.push_back({{"id", spec.id}, {"capacity", spec.capacity_kg}, {"load", f.load}, {"status", to_string(f.status)},
                {"node_id", f.node_id.value_or("")}, {"from_id", f.from_id}, {"to_id", f.to_id}, {"edge_id", nullable(f.edge_id)},
                {"x", f.x}, {"y", f.y}, {"progress", f.progress}, {"remaining", f.remaining_minutes}, {"segment", segment},
                {"finished", f.finished}, {"completed_at", nullable(sim.completed_at())}, {"next_order", f.next_order}, {"next_arrival", nullable(f.next_arrival)},
                {"return_eta", nullable(f.estimated_return)}, {"delivered", f.delivered_count}, {"late", f.late_count}, {"penalty", f.penalty_points},
                {"total_orders", total_orders}, {"future_nodes", identifiers(f.future_nodes)}, {"future_roads", identifiers(f.future_roads)},
                {"traversals", traversals}, {"tasks", tasks}, {"current_task", current},
                {"replan", replan}, {"revision", f.route_revision}});
        }
        orders.extend(customer ? customer_rejections_ : rejected_);
        if (customer) {
            return {{"ok", true}, {"run_id", run_id_}, {"time", fleet_->clock().now()}, {"nodes", nodes},
                    {"edges", edges}, {"orders", orders}, {"vehicles", vehicles}, {"mode", "local-demo"}};
        }
        for (const auto& a : fleet_->assignments()) {
            events.add(a.time, {{"time", a.time}, {"vehicle_id", a.vehicle_id.value_or("")}, {"kind", a.accepted ? "assigned" : "rejected"},
                {"order_id", a.order_id}, {"detail", a.reason}, {"path", identifiers(a.path)}});
        }
        const auto& reference = fleet_->vehicle("V01").traffic_changes();
        // Traffic changes are chronological, including multiple batches at the same instant.
        for (auto end = reference.size(); end > 0;) {
            const auto time = reference[end - 1].at;
            std::size_t count = 0;
            do {
                const auto& change = reference[--end];
                if (change.before != change.after) { ++count; }
            } while (end > 0 && reference[end - 1].at == time);
            if (count) {
                events.add(time, {{"time", time}, {"vehicle_id", ""}, {"kind", "traffic"},
                                  {"count", count}, {"detail", "shared road update"}});
            }
        }
        Json incidents = Json::array();
        for (const auto& e : fleet_->incidents()) {
            incidents.push_back({{"id", e.id}, {"kind", e.kind}, {"road_id", e.road_id}, {"start", e.start}, {"end", e.end},
                {"multiplier", e.multiplier}, {"active", e.active}, {"ended_at", nullable(e.ended_at)}, {"end_reason", e.end_reason}});
            events.add(e.start, {{"time", e.start}, {"vehicle_id", ""}, {"kind", "incident_start"}, {"detail", e.id + " " + e.kind + " " + e.road_id}});
            if (e.ended_at) { events.add(*e.ended_at, {{"time", *e.ended_at}, {"vehicle_id", ""}, {"kind", "incident_end"}, {"detail", e.id + " " + e.end_reason}}); }
        }
        Json pickup_points = Json::array();
        for (const auto& id : sorted) {
            if (fleet_->network().find_node(id)->type() == NodeType::TransferStation) {
                pickup_points.push_back({{"node_id", id}, {"waiting_orders", identifiers(fleet_->waiting_pickups(id))}});
            }
        }
        return {{"ok", true}, {"run_id", run_id_}, {"incidents", incidents}, {"settings", settings_.response()}, {"time", fleet_->clock().now()}, {"finished", fleet_->finished()}, {"nodes", nodes}, {"edges", edges},
            {"vehicles", vehicles}, {"orders", orders}, {"events", events.response()}, {"traffic_version", reference.size()},
            {"app", "logistics-route-planner"}, {"ui_version", 2}, {"demo", false}, {"engine", "C++17 FleetSimulation"},
            {"latest_insertion", latest_insertion_}, {"pickup_points", pickup_points},
            {"penalty_rule", {{"rate_per_minute", SimulationOptions{}.late_penalty_per_minute}, {"rounding", "ceil"}, {"based_on", "service_start"}}}};
    }
    Json command(const config::JsonValue& input) {
        const auto cmd = input.string_field("cmd", "request");
        Json insertion = nullptr;
        if (cmd == "client_state") { return state(true); }
        if (cmd == "reset") { reset(); }
        else if (cmd == "dijkstra_trace") {
            const auto graph = input.contains("network") ? read_editor_network(input.at("network"), false) : fleet_->network();
            if (graph.node_count() > 80 || graph.edge_count() > 400) { throw std::invalid_argument("单步演示支持至多 80 节点 / 400 道路，请使用较小的路网草稿"); }
            const auto metric = input.string_or("metric", std::string("distance"));
            if (metric != "distance" && metric != "time" && metric != "cost") { throw std::invalid_argument("invalid trace metric"); }
            const auto source = input.string_field("source", "request"), target = input.string_field("target", "request");
            const auto trace = Dijkstra::trace(graph, source, target, metric == "distance" ? WeightMetric::Distance : metric == "time" ? WeightMetric::Time : WeightMetric::Cost);
            Json nodes = Json::array(), edges = Json::array(), events = Json::array();
            const auto ids = graph.sorted_node_ids();
            for (const auto& id : ids) {
                const auto& node = *graph.find_node(id);
                nodes.push_back({{"id", id}, {"type", to_string(node.type())}, {"x", node.x()}, {"y", node.y()}});
                for (const auto& edge : graph.outgoing_edges(id)) {
                    edges.push_back({{"id", edge.id()}, {"from_id", edge.from_id()}, {"to_id", edge.to_id()},
                        {"distance", edge.distance()}, {"time", edge.time()}, {"cost", edge.cost()}, {"traffic_status", to_string(edge.traffic_status())}});
                }
            }
            for (const auto& e : trace.events) {
                events.push_back({{"kind", e.kind}, {"node", e.node}, {"from", e.from}, {"road", e.road}, {"value", nullable(e.value)}, {"previous", nullable(e.previous)}});
            }
            return {{"ok", true}, {"trace", {{"source", source}, {"target", target}, {"metric", metric},
                {"source_kind", input.contains("network") ? "draft" : "live"}, {"snapshot_time", fleet_->clock().now()},
                {"nodes", nodes}, {"edges", edges}, {"events", events}, {"result", {{"reachable", trace.result.reachable},
                {"nodes", identifiers(trace.result.node_sequence)}, {"roads", identifiers(trace.result.road_sequence)}, {"distance", trace.result.total_distance_km},
                {"time", trace.result.total_travel_minutes}, {"cost", trace.result.total_cost_yuan}}}}}};
        }
        else if (cmd == "inspect") {
            const auto metric = input.string_or("metric", std::string("distance"));
            if (metric != "distance" && metric != "time" && metric != "cost") { throw std::invalid_argument("invalid inspection metric"); }
            const auto draft = input.contains("network");
            const auto graph = draft ? read_editor_network(input.at("network"), false) : fleet_->network();
            const auto matrix = graph.adjacency_matrix(metric == "time" ? WeightMetric::Time : metric == "cost" ? WeightMetric::Cost : WeightMetric::Distance);
            Json rows = Json::array(), weights = Json::array();
            for (std::size_t i = 0; i < matrix.node_ids.size(); ++i) {
                const auto& id = matrix.node_ids[i];
                Json edges = Json::array(), cells = Json::array();
                for (const auto& edge : graph.outgoing_edges(id)) {
                    edges.push_back({{"id", edge.id()}, {"to_id", edge.to_id()}, {"distance", edge.distance()},
                        {"time", edge.time()}, {"cost", edge.cost()}, {"traffic_status", to_string(edge.traffic_status())}});
                }
                for (std::size_t j = 0; j < matrix.node_ids.size(); ++j) {
                    cells.push_back(nullable(matrix.weights[i][j]));
                }
                rows.push_back({{"from_id", id}, {"edges", edges}}); weights.push_back(cells);
            }
            auto output = state();
            output.add("inspection", {{"source", draft ? "draft" : "live"}, {"metric", metric},
                {"node_ids", identifiers(matrix.node_ids)}, {"adjacency", rows}, {"matrix", weights}});
            return output;
        }
        else if (cmd == "network") {
            auto output = state(); output.add("network", network()); return output;
        } else if (cmd == "network_check" || cmd == "network_apply") {
            const auto graph = read_editor_network(input.at("network"));
            configure(settings_, &graph, cmd == "network_apply");
            auto output = state(); output.add("network_valid", true);
            output.add("network", cmd == "network_apply" ? network() : Json::encode(input.at("network")));
            return output;
        }
        else if (cmd == "incident_start") {
            fleet_->start_incident(input.string_field("kind", "request"), input.number_field("duration", "request"),
                input.string_or("road_id", std::string{}), input.number_or("multiplier", 0.0));
            latest_insertion_ = nullptr;
        } else if (cmd == "incident_end") {
            fleet_->end_incident(input.string_field("id", "request"));
            latest_insertion_ = nullptr;
        } else if (cmd == "cancel_order" || cmd == "client_cancel") {
            std::string reason;
            const auto id = input.string_field("id", "request");
            const auto allowed = cmd != "client_cancel" || customer_orders_.find(id);
            const auto accepted = allowed && fleet_->cancel_order(id, reason);
            if (!allowed) { reason = "not a customer order"; }
            if (accepted) { latest_insertion_ = nullptr; }
            auto output = state();
            output.add("cancellation", {{"accepted", accepted}, {"reason", reason}});
            return output;
        }
        else if (cmd == "configure") {
            if (!input.at("settings").is_object()) { throw std::invalid_argument("settings must be an object"); }
            configure(settings_.updated(input.at("settings")));
        }
        else if (cmd == "advance") {
            const auto minutes = input.number_field("minutes", "request");
            if (!std::isfinite(minutes) || minutes <= 0 || minutes > 10) { throw std::invalid_argument("advance must be in (0,10]"); }
            fleet_->advance(minutes);
        } else if (cmd == "traffic") {
            const auto road = input.string_field("road_id", "request");
            const auto* edge = fleet_->network().find_edge_by_id(road);
            if (!edge) { throw std::invalid_argument("unknown road"); }
            const auto duration = input.contains("minutes") ? input.number_field("minutes", "request") : fleet_->background_traffic(road).time * 1.8;
            fleet_->apply_traffic({{road, duration, TrafficStatus::Congested}});
        } else if (cmd == "insert" || cmd == "client_insert") {
            const auto& o = input.at("order");
            auto id = o.string_or("id", std::string{});
            if (cmd == "client_insert" && !id.empty()) { throw std::invalid_argument("customer order ID is generated automatically"); }
            if (id.empty()) { do { id = (cmd == "client_insert" ? "CLIENT" : "MANUAL") + std::to_string(++generated_); } while (requested_.contains(id)); }
            if (id.size() > 40) { throw std::invalid_argument("order ID too long"); }
            const auto quantity = o.number_field("quantity", "request");
            if (!std::isfinite(quantity) || quantity <= 0) { throw std::invalid_argument("quantity must be positive"); }
            const auto priority = o.string_or("priority", "urgent");
            if (priority != "urgent" && priority != "normal") { throw std::invalid_argument("invalid priority"); }
            const auto now = fleet_->clock().now();
            const auto deadline = cmd == "client_insert" ? o.number_field("deadline_after", "request") : 0;
            if (cmd == "client_insert" && (!std::isfinite(deadline) || deadline <= 0 || deadline > 1440 || now + deadline <= now)) {
                throw std::invalid_argument("delivery deadline must be in (0,1440] minutes");
            }
            const TimeWindow window = cmd == "client_insert" ? TimeWindow{now, now + deadline}
                : TimeWindow{o.number_field("earliest", "request"), o.number_field("latest", "request")};
            if (o.contains("pickup_node_id") && o.contains("warehouse")) { throw std::invalid_argument("ambiguous pickup source"); }
            const Order order(id, o.string_field(o.contains("pickup_node_id") ? "pickup_node_id" : "warehouse", "order"), o.string_field("destination", "request"), quantity, window,
                priority == "urgent" ? OrderPriority::Urgent : OrderPriority::Normal, fleet_->clock().now());
            const auto& specs = fleet_->vehicle_specs();
            auto before = std::make_unique<structures::IdList[]>(specs.size());
            for (std::size_t i = 0; i < specs.size(); ++i) {
                before[i] = fleet_->vehicle(specs[i].id).snapshot().future_nodes;
            }
            const auto result = fleet_->insert_order(order); requested_.insert(id);
            if (result.accepted) {
                if (cmd == "client_insert") { customer_orders_.insert(id, fleet_->assignments().size() - 1); }
                std::size_t owner = 0;
                while (owner < specs.size() && specs[owner].id != *result.vehicle_id) { ++owner; }
                if (owner == specs.size()) { throw std::logic_error("unknown assigned vehicle"); }
                latest_insertion_ = {{"time", fleet_->clock().now()}, {"id", id}, {"vehicle", *result.vehicle_id},
                    {"before", identifiers(before[owner])}, {"after", identifiers(result.path)}};
            } else {
                const Json rejection = {{"id", id}, {"vehicle_id", nullptr}, {"destination", order.delivery_node_id()}, {"warehouse", order.pickup_node_id()}, {"pickup_node_id", order.pickup_node_id()},
                    {"quantity", quantity}, {"priority", priority}, {"window", {{"earliest", window.earliest}, {"latest", window.latest}}},
                    {"accepted", false}, {"reason", result.reason}, {"completed", nullptr}, {"pickup", nullptr}, {"late_minutes", 0}, {"penalty", 0},
                    {"source", cmd == "client_insert" ? "customer" : "dispatch"}, {"submitted_at", fleet_->clock().now()}};
                rejected_.push_back(rejection);
                if (cmd == "client_insert") { customer_rejections_.push_back(rejection); }
            }
            insertion = {{"accepted", result.accepted}, {"id", id}, {"vehicle_id", nullable(result.vehicle_id)}, {"reason", result.reason}, {"path", identifiers(result.path)}};
        } else if (cmd != "state") { throw std::invalid_argument("unknown command"); }
        auto output = state(); output.add("insertion", insertion); return output;
    }
private:
    Json latest_insertion_ = nullptr;
};
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    if (argc != 3) { return 2; }
    try {
        FleetSession session(argv[1], argv[2]); std::string line;
        while (std::getline(std::cin, line)) {
            try {
                std::istringstream input(line);
                const auto request = config::read_json(input);
                std::cout << session.command(*request).dump() << '\n' << std::flush;
            }
            catch (const std::exception& error) { std::cout << Json{{"ok", false}, {"error", error.what()}}.dump() << '\n' << std::flush; }
        }
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
