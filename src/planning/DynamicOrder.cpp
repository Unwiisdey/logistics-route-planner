#include "logistics/planning/DynamicOrder.h"
#include "logistics/planning/Dijkstra.h"
#include "logistics/detail/checked_math.hpp"
#include <cmath>
#include <limits>
#include <stdexcept>

namespace logistics {
namespace {
InsertionResult reject(const std::string& reason) { return {false, reason, {}}; }
structures::IdIndex validate(const Graph& graph, const OrderPlanningContext& ctx) {
    if (!graph.find_node(ctx.start_node) || !graph.find_node(ctx.warehouse) ||
        graph.find_node(ctx.warehouse)->type() != NodeType::Warehouse ||
        !std::isfinite(ctx.start_time) || ctx.start_time < 0 ||
        !std::isfinite(ctx.capacity) || ctx.capacity < 0 ||
        !std::isfinite(ctx.current_load) || ctx.current_load < 0 ||
        !std::isfinite(ctx.unload_minutes) || ctx.unload_minutes < 0 ||
        (ctx.strategy != RouteStrategy::ShortestDistance && ctx.strategy != RouteStrategy::LowestCost)) {
        throw std::invalid_argument("invalid order planning context");
    }
    structures::IdIndex ids;
    for (const auto& order : ctx.orders) {
        const auto* pickup = graph.find_node(order.pickup_node_id());
        const auto* destination = graph.find_node(order.delivery_node_id());
        if (!ids.insert(order.id(), ids.size()) || !pickup || (pickup->type() != NodeType::Warehouse && pickup->type() != NodeType::TransferStation) ||
            !destination || destination->type() != NodeType::DeliveryPoint) {
            throw std::invalid_argument("duplicate order ID or invalid pickup/delivery endpoint");
        }
    }
    for (const auto& id : ctx.loaded.ids()) {
        if (!ids.find(id)) { throw std::invalid_argument("loaded order is not in planning context"); }
    }
    return ids;
}
ActionList actions(const OrderRoute& route) {
    ActionList result;
    for (const auto& stop : route.stops) { result.push_back(stop.action); }
    return result;
}
double score(const OrderRoute& route, RouteStrategy strategy) {
    return strategy == RouteStrategy::ShortestDistance ? route.distance : route.cost;
}
}  // namespace

Order DynamicOrder::urgent(OrderId id, NodeId warehouse, NodeId destination, double quantity,
                           Minutes received_at, Minutes deadline_after) {
    if (!std::isfinite(deadline_after) || deadline_after <= 0) { throw std::invalid_argument("urgent deadline interval must be positive"); }
    return Order(std::move(id), std::move(warehouse), std::move(destination), quantity,
                 TimeWindow{received_at, detail::checked_sum(received_at, deadline_after)}, OrderPriority::Urgent, received_at);
}
namespace {
InsertionResult evaluate_with_metric(const Graph& graph, const OrderPlanningContext& ctx,
                                     const ActionList& sequence, ShortestPathCache* cache, WeightMetric metric) {
    const auto orders = validate(graph, ctx);
    if (ctx.current_load - ctx.capacity > 1e-9) { return reject("initial load exceeds capacity"); }
    auto loaded = ctx.loaded;
    structures::IdSet delivered;
    OrderRoute route;
    route.nodes.push_back(ctx.start_node);
    route.start_time = ctx.start_time;
    double now = ctx.start_time, load = detail::smaller(ctx.current_load, ctx.capacity);
    const auto travel_to = [&](const NodeId& target) {
        const auto path = cache ? cache->query(graph, route.nodes.back(), target, metric)
                                : Dijkstra::shortest_path(graph, route.nodes.back(), target, metric);
        if (!path.reachable) { return false; }
        route.nodes.append(path.node_sequence, 1);
        route.roads.append(path.road_sequence);
        now = detail::checked_sum(now, path.total_travel_minutes);
        route.distance = detail::checked_sum(route.distance, path.total_distance_km);
        route.travel = detail::checked_sum(route.travel, path.total_travel_minutes);
        route.cost = detail::checked_sum(route.cost, path.total_cost_yuan);
        return true;
    };
    for (const auto& action : sequence) {
        const auto found = orders.find(action.order_id);
        if (!found) { return reject("action references unknown order"); }
        const auto& order = ctx.orders[*found];
        if (delivered.contains(order.id())) { return reject("order already delivered in candidate"); }
        const bool pickup = action.kind == OrderActionKind::Pickup;
        if (!pickup && action.kind != OrderActionKind::Delivery) { return reject("invalid order action"); }
        if (!travel_to(pickup ? order.pickup_node_id() : order.delivery_node_id())) { return reject("unreachable order stop"); }
        const double arrival = now;
        if (pickup) {
            if (loaded.contains(order.id())) { return reject("duplicate pickup"); }
            // Loading is instantaneous in this stage; cargo cannot exist before release.
            now = detail::larger(now, order.release_time());
            if (order.quantity() - (ctx.capacity - load) > 1e-9) { return reject("pickup would exceed vehicle capacity"); }
            load = detail::smaller(ctx.capacity, detail::checked_sum(load, order.quantity()));
            loaded.insert(order.id());
        } else {
            if (!loaded.erase(order.id())) { return reject("delivery attempted before pickup"); }
            if (order.release_time() > now) { return reject("delivery precedes order release"); }
            if (order.time_window()) {
                const auto window = order.time_window()->evaluate(now);
                if (!window.on_time()) { return reject("time window missed: " + order.id()); }
                now = window.service_start;
            }
            if (order.quantity() > load + 1e-9 * detail::larger(1.0, load)) { return reject("order cargo missing"); }
            load = detail::larger(0.0, load - order.quantity());
            delivered.insert(order.id());
        }
        const double start = now;
        if (!pickup) { now = detail::checked_sum(now, ctx.unload_minutes); }
        route.stops.push_back({action, route.nodes.size() - 1, arrival, start, now, load});
    }
    if (delivered.size() != orders.size()) { return reject("candidate omits accepted orders"); }
    if (!travel_to(ctx.warehouse)) { return reject("cannot return to warehouse"); }
    route.finish_time = now;
    return {true, "all remaining windows, pickup precedence and capacity checked", std::move(route)};
}
}  // namespace
InsertionResult DynamicOrder::evaluate(const Graph& graph, const OrderPlanningContext& ctx,
                                       const ActionList& sequence, ShortestPathCache* cache) {
    const auto metric = ctx.strategy == RouteStrategy::ShortestDistance ? WeightMetric::Distance : WeightMetric::Cost;
    auto result = evaluate_with_metric(graph, ctx, sequence, cache, metric);
    if (!result.accepted && result.reason.rfind("time window missed:", 0) == 0) {
        auto faster = evaluate_with_metric(graph, ctx, sequence, cache, WeightMetric::Time);
        if (faster.accepted) {
            faster.route.time_fallback = true;
            faster.reason = "time fallback: preferred distance/cost paths miss a window; fastest paths satisfy all constraints";
            return faster;
        }
    }
    return result;
}
InsertionResult DynamicOrder::improve(const Graph& graph, const OrderPlanningContext& ctx,
                                     InsertionResult best, ShortestPathCache* cache, const OrderId& urgent_focus) {
    if (!best.accepted) { return best; }
    ShortestPathCache local;
    if (!cache) { cache = &local; }
    struct Rank {
        double urgent_start, objective, finish;
        bool operator<(const Rank& other) const {
            if (urgent_start != other.urgent_start) { return urgent_start < other.urgent_start; }
            if (objective != other.objective) { return objective < other.objective; }
            return finish < other.finish;
        }
    };
    const auto key = [&](const OrderRoute& route) {
        double urgent_start = 0;
        for (const auto& stop : route.stops) {
            if (stop.action.order_id == urgent_focus && stop.action.kind == OrderActionKind::Delivery) {
                urgent_start = stop.service_start;
            }
        }
        return Rank{urgent_start, score(route, ctx.strategy), route.finish_time};
    };
    std::size_t budget = 256;
    // Move one pending action at a time. No reversal assumption on a directed graph.
    for (int pass = 0; pass < 3 && budget; ++pass) {
        const auto sequence = actions(best.route);
        auto next = best;
        for (std::size_t from = 0; from < sequence.size() && budget; ++from) {
            for (std::size_t to = 0; to < sequence.size() && budget; ++to) {
                if (from == to) { continue; }
                auto moved = sequence;
                moved.relocate(from, to);
                --budget;
                auto attempt = evaluate(graph, ctx, moved, cache);
                if (attempt.accepted && key(attempt.route) < key(next.route)) { next = std::move(attempt); }
            }
        }
        if (!(key(next.route) < key(best.route))) { break; }
        best = std::move(next);
    }
    return best;
}
InsertionResult DynamicOrder::insert(const Graph& graph, const OrderPlanningContext& ctx, const Order& order,
                                     ShortestPathCache* cache) {
    ShortestPathCache local;
    if (!cache) { cache = &local; }
    auto candidate_context = ctx;
    for (const auto& existing : ctx.orders) {
        if (existing.id() == order.id()) { return reject("duplicate order ID"); }
    }
    candidate_context.orders.push_back(order);
    validate(graph, candidate_context);
    InsertionResult best = reject("no feasible insertion found");
    double best_start = std::numeric_limits<double>::infinity();
    double best_score = std::numeric_limits<double>::infinity();
    std::string last_reason;
    for (std::size_t pickup = 0; pickup <= ctx.incumbent.size(); ++pickup) {
        auto with_pickup = ctx.incumbent;
        with_pickup.insert(pickup, {order.id(), OrderActionKind::Pickup});
        for (std::size_t delivery = pickup + 1; delivery <= with_pickup.size(); ++delivery) {
            auto sequence = with_pickup;
            sequence.insert(delivery, {order.id(), OrderActionKind::Delivery});
            auto candidate = evaluate(graph, candidate_context, sequence, cache);
            if (!candidate.accepted) { last_reason = candidate.reason; continue; }
            double service = 0;
            for (const auto& stop : candidate.route.stops) {
                if (stop.action.order_id == order.id() && stop.action.kind == OrderActionKind::Delivery) { service = stop.service_start; }
            }
            const double value = score(candidate.route, ctx.strategy);
            const bool urgent = order.priority() == OrderPriority::Urgent;
            if (!best.accepted || (urgent ? (service < best_start || (service == best_start && value < best_score)) : value < best_score)) {
                best_start = service; best_score = value; best = std::move(candidate);
            }
        }
    }
    if (!best.accepted) { best.reason += "; last constraint failure: " + last_reason; }
    return improve(graph, candidate_context, std::move(best), cache,
                   order.priority() == OrderPriority::Urgent ? order.id() : OrderId{});
}
InsertionResult DynamicOrder::initial(const Graph& graph, OrderPlanningContext ctx, ShortestPathCache* cache) {
    ShortestPathCache local;
    if (!cache) { cache = &local; }
    validate(graph, ctx);
    if (ctx.current_load - ctx.capacity > 1e-9) { return reject("initial cargo exceeds capacity"); }
    auto all = ctx.orders;
    all.sort_for_dispatch();
    ctx.orders.clear(); ctx.loaded.clear(); ctx.incumbent.clear();
    InsertionResult result = evaluate(graph, ctx, {}, cache);
    for (const auto& order : all) {
        if (order.pickup_node_id() != ctx.start_node || order.release_time() > ctx.start_time) {
            return reject("initial orders must be available at the starting warehouse");
        }
        ctx.orders.push_back(order); ctx.loaded.insert(order.id());
        InsertionResult best = reject("no feasible initial ordering found for " + order.id());
        double best_score = std::numeric_limits<double>::infinity();
        for (std::size_t index = 0; index <= ctx.incumbent.size(); ++index) {
            auto sequence = ctx.incumbent;
            sequence.insert(index, {order.id(), OrderActionKind::Delivery});
            auto attempt = evaluate(graph, ctx, sequence, cache);
            if (attempt.accepted && (!best.accepted || score(attempt.route, ctx.strategy) < best_score)) {
                best_score = score(attempt.route, ctx.strategy); best = std::move(attempt);
            }
        }
        if (!best.accepted) { return best; }
        best = improve(graph, ctx, std::move(best), cache);
        ctx.incumbent = actions(best.route);
        result = std::move(best);
    }
    return result;
}
}  // namespace logistics
