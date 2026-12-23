#include "logistics/config/ConfigLoader.h"
#include "logistics/config/OrderConfigLoader.h"
#include "logistics/simulation/FleetSimulation.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <set>
#include <sstream>

using namespace logistics;
using json = nlohmann::json;
template<class T> json nullable(const std::optional<T>& v) { return v ? json(*v) : json(nullptr); }
json action_json(const OrderAction& action, const DeliveryRecord& record) {
    const bool pickup = action.kind == OrderActionKind::Pickup;
    return {{"kind", pickup ? "pickup" : "delivery"}, {"order_id", record.order_id},
            {"node_id", pickup ? record.pickup_node_id : record.node_id}};
}
class FleetSession {
    Graph initial_graph_;
    std::vector<Order> initial_orders_;
    std::unique_ptr<FleetSimulation> fleet_;
    std::vector<json> rejected_;
    std::set<std::string> requested_;
    std::size_t generated_{0};
    std::uint64_t run_id_{0};
    std::map<OrderId, Minutes> customer_orders_;
    json settings_ = {{"capacity_v01", 40}, {"capacity_v02", 40}, {"start_time", 480},
        {"traffic_interval_seconds", 30}, {"traffic_fraction_percent", 10},
        {"traffic_enabled", true}, {"seed", 42}, {"strategy", "distance"}};
public:
    FleetSession(const std::filesystem::path& network, const std::filesystem::path& orders)
        : initial_graph_(ConfigLoader::load_network(network)), initial_orders_(OrderConfigLoader::load(orders).initial_orders) { reset(); }
    void reset() { configure(settings_); }
    void configure(const json& requested, const Graph* replacement = nullptr, bool commit = true) {
        auto settings = settings_;
        for (auto it = requested.begin(); it != requested.end(); ++it) {
            if (!settings.contains(it.key())) { throw std::invalid_argument("unknown setting: " + it.key()); }
            settings[it.key()] = it.value();
        }
        const auto number = [&](const char* name, double low, double high) {
            if (!settings.at(name).is_number()) { throw std::invalid_argument(std::string("invalid setting: ") + name); }
            const double value = settings.at(name).get<double>();
            if (!std::isfinite(value) || value < low || value > high) { throw std::invalid_argument(std::string("setting out of range: ") + name); }
            return value;
        };
        const auto cap1 = number("capacity_v01", .01, 100000);
        const auto cap2 = number("capacity_v02", .01, 100000);
        const auto start = number("start_time", 0, 1439);
        TrafficOptions traffic;
        traffic.interval_minutes = number("traffic_interval_seconds", 1, 3600) / 60;
        traffic.fraction = number("traffic_fraction_percent", .01, 100) / 100;
        const auto seed = number("seed", 0, 4294967295.0);
        if (std::floor(seed) != seed || !settings.at("traffic_enabled").is_boolean()) { throw std::invalid_argument("invalid traffic settings"); }
        traffic.seed = static_cast<std::uint32_t>(seed);
        const auto strategy = settings.at("strategy").get<std::string>();
        if (strategy != "distance" && strategy != "cost") { throw std::invalid_argument("invalid strategy"); }
        SimulationOptions o; o.step_minutes = 1;
        const auto& graph = replacement ? *replacement : initial_graph_;
        auto candidate = std::make_unique<FleetSimulation>(graph,
            std::vector<FleetVehicleSpec>{{"V01", "W01", cap1}, {"V02", "W01", cap2}}, initial_orders_, start, o,
            strategy == "distance" ? RouteStrategy::ShortestDistance : RouteStrategy::LowestCost);
        for (const auto& assignment : candidate->assignments()) {
            if (!assignment.accepted) { throw std::invalid_argument("initial order cannot be assigned: " + assignment.order_id + ": " + assignment.reason); }
        }
        if (settings.at("traffic_enabled").get<bool>()) { candidate->enable_traffic(traffic); }
        if (!commit) { return; }
        if (replacement) { initial_graph_ = *replacement; }
        fleet_ = std::move(candidate); settings_ = std::move(settings);
        ++run_id_;
        latest_insertion_ = nullptr; rejected_.clear(); requested_.clear(); generated_ = 0; customer_orders_.clear();
        for (const auto& order : initial_orders_) { requested_.insert(order.id()); }
    }
    json network() const {
        json nodes = json::array(), edges = json::array();
        std::vector<NodeId> ids;
        for (const auto& entry : initial_graph_.nodes()) { ids.push_back(entry.first); }
        std::sort(ids.begin(), ids.end());
        for (const auto& id : ids) {
            const auto& n = *initial_graph_.find_node(id);
            json window = n.time_window() ? json{{"earliest", n.time_window()->earliest}, {"latest", n.time_window()->latest}} : json(nullptr);
            nodes.push_back({{"id", id}, {"type", to_string(n.type())}, {"x", n.x()}, {"y", n.y()}, {"demand", n.demand()}, {"time_window", window}});
            for (const auto& e : initial_graph_.outgoing_edges(id)) {
                edges.push_back({{"id", e.id()}, {"from_id", e.from_id()}, {"to_id", e.to_id()}, {"distance", e.distance()},
                    {"time", e.base_time()}, {"cost", e.cost()}, {"traffic_status", to_string(e.traffic_status())}});
            }
        }
        return {{"schema_version", 1}, {"nodes", nodes}, {"edges", edges}};
    }
    Graph read_editor_network(const json& input, bool require_connected = true) const {
        if (!input.is_object() || !input.contains("nodes") || !input.contains("edges") ||
            !input.at("nodes").is_array() || !input.at("edges").is_array() ||
            input.at("nodes").size() > 300 || input.at("edges").size() > 2000) {
            throw std::invalid_argument("地图格式无效或超过 300 节点 / 2000 道路");
        }
        std::istringstream stream(input.dump());
        auto graph = ConfigLoader::read_network(stream);
        for (const auto& entry : graph.nodes()) {
            const auto& n = entry.second;
            if (n.id().size() > 40 || std::abs(n.x()) > 10000 || std::abs(n.y()) > 10000) {
                throw std::invalid_argument("节点编号过长或坐标超出范围");
            }
            for (const auto& edge : graph.outgoing_edges(entry.first)) {
                if (edge.id().size() > 40) { throw std::invalid_argument("道路编号过长"); }
            }
        }
        if (!require_connected) { return graph; }
        if (!graph.find_node("W01") || graph.find_node("W01")->type() != NodeType::Warehouse) {
            throw std::invalid_argument("请保留出发仓库 W01");
        }
        std::map<NodeId, std::vector<NodeId>> reverse;
        for (const auto& entry : graph.nodes()) {
            for (const auto& edge : graph.outgoing_edges(entry.first)) {
                if (edge.traffic_status() == TrafficStatus::Closed) { continue; }
                reverse[edge.to_id()].push_back(edge.from_id());
            }
        }
        for (const bool backwards : {false, true}) {
            std::set<NodeId> seen{"W01"};
            std::vector<NodeId> pending{"W01"};
            while (!pending.empty()) {
                const auto id = pending.back(); pending.pop_back();
                const auto visit = [&](const NodeId& next) {
                    if (seen.insert(next).second) { pending.push_back(next); }
                };
                if (backwards) { for (const auto& next : reverse[id]) { visit(next); } }
                else {
                    for (const auto& edge : graph.outgoing_edges(id)) {
                        if (edge.traffic_status() != TrafficStatus::Closed) { visit(edge.to_id()); }
                    }
                }
            }
            if (seen.size() != graph.node_count()) { throw std::invalid_argument("存在无法从 W01 到达或无法返回 W01 的节点，请补全道路"); }
        }
        return graph;
    }
    json state() const {
        json nodes = json::array(), edges = json::array(), vehicles = json::array(), orders = json::array(), events = json::array();
        std::vector<NodeId> sorted;
        for (const auto& entry : fleet_->network().nodes()) { sorted.push_back(entry.first); }
        std::sort(sorted.begin(), sorted.end());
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
            json tasks = json::array(), traversals = json::array(), replan = nullptr;
            for (const auto& action : sim.remaining_actions()) {
                const auto found = std::find_if(sim.deliveries().begin(), sim.deliveries().end(), [&](const DeliveryRecord& d) { return d.order_id == action.order_id; });
                if (found == sim.deliveries().end()) { throw std::logic_error("unknown task"); }
                if (found->delivered_at || found->cancelled_at || (action.kind == OrderActionKind::Pickup && found->picked_up_at)) { continue; }
                tasks.push_back(action_json(action, *found));
            }
            if (!f.finished) { tasks.push_back({{"kind", "return"}, {"order_id", nullptr}, {"node_id", spec.warehouse}}); }
            for (const auto& d : sim.deliveries()) {
                json window = d.window ? json{{"earliest", d.window->earliest}, {"latest", d.window->latest}} : json(nullptr);
                orders.push_back({{"id", d.order_id}, {"vehicle_id", spec.id}, {"destination", d.node_id}, {"warehouse", d.pickup_node_id}, {"pickup_node_id", d.pickup_node_id},
                    {"quantity", d.quantity}, {"priority", d.priority == OrderPriority::Urgent ? "urgent" : "normal"}, {"accepted", true},
                    {"window", window}, {"completed", nullable(d.delivered_at)}, {"pickup", nullable(d.picked_up_at)},
                    {"arrival", nullable(d.arrival)}, {"service", nullable(d.service_start)}, {"late_minutes", d.late_minutes}, {"penalty", d.penalty_points}, {"cancelled", nullable(d.cancelled_at)},
                    {"source", customer_orders_.count(d.order_id) ? "customer" : "dispatch"},
                    {"submitted_at", customer_orders_.count(d.order_id) ? json(customer_orders_.at(d.order_id)) : json(nullptr)},
                    {"estimated_service", nullable(sim.estimated_service(d.order_id))}});
            }
            for (const auto& e : sim.events()) {
                if (e.kind == "arrive") { traversals.push_back(e.detail); }
                if (e.kind == "pickup" || e.kind == "delivered_on_time" || e.kind == "delivered_late" || e.kind == "returned" || e.kind == "window_risk" || e.kind == "order_cancelled") {
                    events.push_back({{"time", e.state.time}, {"vehicle_id", spec.id}, {"kind", e.kind}, {"detail", e.detail}});
                }
            }
            for (auto i = sim.replanning_records().rbegin(); i != sim.replanning_records().rend(); ++i) {
                if (i->searched_legs) {
                    replan = {{"time", i->time}, {"before", i->before}, {"after", i->after}, {"searched", i->searched_legs}, {"reason", i->reason}};
                    break;
                }
            }
            json segment = nullptr;
            if (sim.vehicle().segment()) {
                const auto& s = *sim.vehicle().segment();
                segment = {{"id", s.road_id}, {"total", s.duration}, {"remaining", s.remaining}, {"arrival", f.time + s.remaining}};
            }
            vehicles.push_back({{"id", spec.id}, {"capacity", spec.capacity_kg}, {"load", f.load}, {"status", to_string(f.status)},
                {"node_id", f.node_id.value_or("")}, {"from_id", f.from_id}, {"to_id", f.to_id}, {"edge_id", nullable(f.edge_id)},
                {"x", f.x}, {"y", f.y}, {"progress", f.progress}, {"remaining", f.remaining_minutes}, {"segment", segment},
                {"finished", f.finished}, {"completed_at", nullable(sim.completed_at())}, {"next_order", f.next_order}, {"next_arrival", nullable(f.next_arrival)},
                {"return_eta", nullable(f.estimated_return)}, {"delivered", f.delivered_count}, {"late", f.late_count}, {"penalty", f.penalty_points},
                {"total_orders", std::count_if(sim.deliveries().begin(), sim.deliveries().end(), [](const DeliveryRecord& d) { return !d.cancelled_at; })}, {"future_nodes", f.future_nodes}, {"future_roads", f.future_roads},
                {"traversals", traversals}, {"tasks", tasks}, {"current_task", tasks.empty() ? json(nullptr) : tasks.front()},
                {"replan", replan}, {"revision", f.route_revision}});
        }
        for (const auto& o : rejected_) { orders.push_back(o); }
        for (const auto& a : fleet_->assignments()) {
            events.push_back({{"time", a.time}, {"vehicle_id", a.vehicle_id.value_or("")}, {"kind", a.accepted ? "assigned" : "rejected"},
                {"order_id", a.order_id}, {"detail", a.reason}, {"path", a.path}});
        }
        const auto& reference = fleet_->vehicle("V01").traffic_changes();
        std::map<Minutes, std::size_t> batches;
        for (const auto& c : reference) { if (c.before != c.after) { ++batches[c.at]; } }
        for (const auto& b : batches) { events.push_back({{"time", b.first}, {"vehicle_id", ""}, {"kind", "traffic"}, {"count", b.second}, {"detail", "shared road update"}}); }
        json incidents = json::array();
        for (const auto& e : fleet_->incidents()) {
            incidents.push_back({{"id", e.id}, {"kind", e.kind}, {"road_id", e.road_id}, {"start", e.start}, {"end", e.end},
                {"multiplier", e.multiplier}, {"active", e.active}, {"ended_at", nullable(e.ended_at)}, {"end_reason", e.end_reason}});
            events.push_back({{"time", e.start}, {"vehicle_id", ""}, {"kind", "incident_start"}, {"detail", e.id + " " + e.kind + " " + e.road_id}});
            if (e.ended_at) { events.push_back({{"time", *e.ended_at}, {"vehicle_id", ""}, {"kind", "incident_end"}, {"detail", e.id + " " + e.end_reason}}); }
        }
        std::stable_sort(events.begin(), events.end(), [](const json& a, const json& b) { return a.at("time").get<double>() > b.at("time").get<double>(); });
        if (events.size() > 240) { events.erase(events.begin() + 240, events.end()); }
        json pickup_points = json::array();
        for (const auto& id : sorted) {
            if (fleet_->network().find_node(id)->type() == NodeType::TransferStation) {
                pickup_points.push_back({{"node_id", id}, {"waiting_orders", fleet_->waiting_pickups(id)}});
            }
        }
        return {{"ok", true}, {"run_id", run_id_}, {"incidents", incidents}, {"settings", settings_}, {"time", fleet_->clock().now()}, {"finished", fleet_->finished()}, {"nodes", nodes}, {"edges", edges},
            {"vehicles", vehicles}, {"orders", orders}, {"events", events}, {"traffic_version", reference.size()},
            {"app", "logistics-route-planner"}, {"ui_version", 2}, {"demo", false}, {"engine", "C++17 FleetSimulation"},
            {"latest_insertion", latest_insertion_}, {"pickup_points", pickup_points},
            {"penalty_rule", {{"rate_per_minute", SimulationOptions{}.late_penalty_per_minute}, {"rounding", "ceil"}, {"based_on", "service_start"}}}};
    }
    json command(const json& input) {
        const auto cmd = input.at("cmd").get<std::string>(); json insertion = nullptr;
        if (cmd == "client_state") {
            auto full = state();
            json orders = json::array(), vehicles = json::array();
            std::set<std::string> assigned;
            for (const auto& o : full.at("orders")) {
                if (o.value("source", "") == "customer") {
                    orders.push_back(o);
                    if (!o.at("vehicle_id").is_null() && o.at("completed").is_null() && o.at("cancelled").is_null()) { assigned.insert(o.at("vehicle_id").get<std::string>()); }
                }
            }
            for (const auto& v : full.at("vehicles")) if (assigned.count(v.at("id").get<std::string>())) {
                vehicles.push_back({{"id", v.at("id")}, {"x", v.at("x")}, {"y", v.at("y")}, {"status", v.at("status")},
                    {"from_id", v.at("from_id")}, {"to_id", v.at("to_id")}, {"node_id", v.at("node_id")}});
            }
            return {{"ok", true}, {"run_id", run_id_}, {"time", full.at("time")}, {"nodes", full.at("nodes")}, {"edges", full.at("edges")},
                {"orders", orders}, {"vehicles", vehicles}, {"mode", "local-demo"}};
        }
        if (cmd == "reset") { reset(); }
        else if (cmd == "dijkstra_trace") {
            const auto graph = input.contains("network") ? read_editor_network(input.at("network"), false) : fleet_->network();
            if (graph.node_count() > 80 || graph.edge_count() > 400) { throw std::invalid_argument("单步演示支持至多 80 节点 / 400 道路，请使用较小的路网草稿"); }
            const auto metric = input.value("metric", std::string("distance"));
            if (metric != "distance" && metric != "time" && metric != "cost") { throw std::invalid_argument("invalid trace metric"); }
            const auto source = input.at("source").get<std::string>(), target = input.at("target").get<std::string>();
            const auto trace = Dijkstra::trace(graph, source, target, metric == "distance" ? WeightMetric::Distance : metric == "time" ? WeightMetric::Time : WeightMetric::Cost);
            json nodes = json::array(), edges = json::array(), events = json::array();
            std::vector<NodeId> ids;
            for (const auto& entry : graph.nodes()) { ids.push_back(entry.first); }
            std::sort(ids.begin(), ids.end());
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
                {"nodes", trace.result.node_sequence}, {"roads", trace.result.road_sequence}, {"distance", trace.result.total_distance_km},
                {"time", trace.result.total_travel_minutes}, {"cost", trace.result.total_cost_yuan}}}}}};
        }
        else if (cmd == "inspect") {
            const auto metric = input.value("metric", std::string("distance"));
            if (metric != "distance" && metric != "time" && metric != "cost") { throw std::invalid_argument("invalid inspection metric"); }
            const auto draft = input.contains("network");
            const auto graph = draft ? read_editor_network(input.at("network"), false) : fleet_->network();
            const auto matrix = graph.adjacency_matrix(metric == "time" ? WeightMetric::Time : metric == "cost" ? WeightMetric::Cost : WeightMetric::Distance);
            json rows = json::array(), weights = json::array();
            for (std::size_t i = 0; i < matrix.node_ids.size(); ++i) {
                const auto& id = matrix.node_ids[i];
                json edges = json::array(), cells = json::array();
                for (const auto& edge : graph.outgoing_edges(id)) {
                    edges.push_back({{"id", edge.id()}, {"to_id", edge.to_id()}, {"distance", edge.distance()},
                        {"time", edge.time()}, {"cost", edge.cost()}, {"traffic_status", to_string(edge.traffic_status())}});
                }
                std::sort(edges.begin(), edges.end(), [](const json& a, const json& b) { return a.at("to_id").get<std::string>() < b.at("to_id").get<std::string>(); });
                for (const auto& cell : matrix.weights[i]) { cells.push_back(nullable(cell)); }
                rows.push_back({{"from_id", id}, {"edges", edges}}); weights.push_back(cells);
            }
            auto output = state();
            output["inspection"] = {{"source", draft ? "draft" : "live"}, {"metric", metric},
                {"node_ids", matrix.node_ids}, {"adjacency", rows}, {"matrix", weights}};
            return output;
        }
        else if (cmd == "network") {
            auto output = state(); output["network"] = network(); return output;
        } else if (cmd == "network_check" || cmd == "network_apply") {
            const auto graph = read_editor_network(input.at("network"));
            configure(settings_, &graph, cmd == "network_apply");
            auto output = state(); output["network_valid"] = true;
            output["network"] = cmd == "network_apply" ? network() : input.at("network");
            return output;
        }
        else if (cmd == "incident_start") {
            fleet_->start_incident(input.at("kind").get<std::string>(), input.at("duration").get<double>(),
                input.value("road_id", std::string{}), input.value("multiplier", 0.0));
            latest_insertion_ = nullptr;
        } else if (cmd == "incident_end") {
            fleet_->end_incident(input.at("id").get<std::string>());
            latest_insertion_ = nullptr;
        } else if (cmd == "cancel_order" || cmd == "client_cancel") {
            std::string reason;
            const auto id = input.at("id").get<std::string>();
            const auto allowed = cmd != "client_cancel" || customer_orders_.count(id);
            const auto accepted = allowed && fleet_->cancel_order(id, reason);
            if (!allowed) { reason = "not a customer order"; }
            auto output = state(); output["cancellation"] = {{"accepted", accepted}, {"reason", reason}};
            if (accepted) { latest_insertion_ = nullptr; output["latest_insertion"] = nullptr; }
            return output;
        }
        else if (cmd == "configure") {
            if (!input.at("settings").is_object()) { throw std::invalid_argument("settings must be an object"); }
            configure(input.at("settings"));
        }
        else if (cmd == "advance") {
            const auto minutes = input.at("minutes").get<double>();
            if (!std::isfinite(minutes) || minutes <= 0 || minutes > 10) { throw std::invalid_argument("advance must be in (0,10]"); }
            fleet_->advance(minutes);
        } else if (cmd == "traffic") {
            const auto road = input.at("road_id").get<std::string>();
            const auto* edge = fleet_->network().find_edge_by_id(road);
            if (!edge) { throw std::invalid_argument("unknown road"); }
            const auto duration = input.contains("minutes") ? input.at("minutes").get<double>() : fleet_->background_traffic(road).time * 1.8;
            fleet_->apply_traffic({{road, duration, TrafficStatus::Congested}});
        } else if (cmd == "insert" || cmd == "client_insert") {
            const auto& o = input.at("order");
            auto id = o.value("id", std::string{});
            if (cmd == "client_insert" && !id.empty()) { throw std::invalid_argument("customer order ID is generated automatically"); }
            if (id.empty()) { do { id = (cmd == "client_insert" ? "CLIENT" : "MANUAL") + std::to_string(++generated_); } while (requested_.count(id)); }
            if (id.size() > 40) { throw std::invalid_argument("order ID too long"); }
            const auto quantity = o.at("quantity").get<double>();
            if (!std::isfinite(quantity) || quantity <= 0) { throw std::invalid_argument("quantity must be positive"); }
            const auto priority = o.value("priority", "urgent");
            if (priority != "urgent" && priority != "normal") { throw std::invalid_argument("invalid priority"); }
            const auto now = fleet_->clock().now();
            const auto deadline = cmd == "client_insert" ? o.at("deadline_after").get<double>() : 0;
            if (cmd == "client_insert" && (!std::isfinite(deadline) || deadline <= 0 || deadline > 1440 || now + deadline <= now)) {
                throw std::invalid_argument("delivery deadline must be in (0,1440] minutes");
            }
            const TimeWindow window = cmd == "client_insert" ? TimeWindow{now, now + deadline}
                : TimeWindow{o.at("earliest").get<double>(), o.at("latest").get<double>()};
            if (o.contains("pickup_node_id") && o.contains("warehouse")) { throw std::invalid_argument("ambiguous pickup source"); }
            const Order order(id, o.at(o.contains("pickup_node_id") ? "pickup_node_id" : "warehouse").get<std::string>(), o.at("destination").get<std::string>(), quantity, window,
                priority == "urgent" ? OrderPriority::Urgent : OrderPriority::Normal, fleet_->clock().now());
            std::map<std::string, std::vector<NodeId>> before;
            for (const auto& spec : fleet_->vehicle_specs()) { before.emplace(spec.id, fleet_->vehicle(spec.id).snapshot().future_nodes); }
            const auto result = fleet_->insert_order(order); requested_.insert(id);
            if (result.accepted) {
                if (cmd == "client_insert") { customer_orders_.emplace(id, fleet_->clock().now()); }
                latest_insertion_ = {{"time", fleet_->clock().now()}, {"id", id}, {"vehicle", *result.vehicle_id},
                    {"before", before.at(*result.vehicle_id)}, {"after", result.path}};
            } else {
                rejected_.push_back({{"id", id}, {"vehicle_id", nullptr}, {"destination", order.delivery_node_id()}, {"warehouse", order.pickup_node_id()}, {"pickup_node_id", order.pickup_node_id()},
                    {"quantity", quantity}, {"priority", priority}, {"window", {{"earliest", window.earliest}, {"latest", window.latest}}},
                    {"accepted", false}, {"reason", result.reason}, {"completed", nullptr}, {"pickup", nullptr}, {"late_minutes", 0}, {"penalty", 0},
                    {"source", cmd == "client_insert" ? "customer" : "dispatch"}, {"submitted_at", fleet_->clock().now()}});
            }
            insertion = {{"accepted", result.accepted}, {"id", id}, {"vehicle_id", nullable(result.vehicle_id)}, {"reason", result.reason}, {"path", result.path}};
        } else if (cmd != "state") { throw std::invalid_argument("unknown command"); }
        auto output = state(); output["insertion"] = insertion; return output;
    }
private:
    json latest_insertion_ = nullptr;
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
            try { std::cout << session.command(json::parse(line)).dump() << '\n' << std::flush; }
            catch (const std::exception& error) { std::cout << json{{"ok", false}, {"error", error.what()}}.dump() << '\n' << std::flush; }
        }
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
