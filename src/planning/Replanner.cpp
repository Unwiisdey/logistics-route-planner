#include "logistics/planning/Replanner.h"
#include "logistics/planning/Dijkstra.h"
#include "logistics/detail/checked_math.hpp"
#include <cmath>
#include <stdexcept>

namespace logistics {
ReplanResult Replanner::repair(const Graph& graph, const OrderPlanningContext& ctx,
                               const OrderRoute& old, const structures::IdSet& triggers, ShortestPathCache* cache) {
    if (!graph.find_node(ctx.start_node) || !graph.find_node(ctx.warehouse) ||
        graph.find_node(ctx.warehouse)->type() != NodeType::Warehouse ||
        !std::isfinite(ctx.start_time) || ctx.start_time < 0 ||
        !std::isfinite(ctx.current_load) || ctx.current_load < 0 ||
        !std::isfinite(ctx.capacity) || ctx.capacity < 0 || ctx.current_load - ctx.capacity > 1e-9 ||
        !std::isfinite(ctx.unload_minutes) || ctx.unload_minutes < 0 ||
        old.nodes.empty() || old.nodes.size() != old.roads.size() + 1 ||
        old.nodes.front() != ctx.start_node || old.nodes.back() != ctx.warehouse) {
        throw std::invalid_argument("remaining route does not match replanning anchor");
    }
    ReplanResult result;
    auto& route = result.route;
    route.nodes = {ctx.start_node}; route.start_time = ctx.start_time;
    double now = ctx.start_time, load = ctx.current_load;
    auto loaded = ctx.loaded;
    structures::IdSet delivered;
    structures::IdIndex orders;
    for (const auto& order : ctx.orders) {
        if (!orders.insert(order.id(), orders.size())) { throw std::invalid_argument("duplicate remaining order"); }
    }
    for (const auto& id : loaded.ids()) {
        if (!orders.find(id)) { throw std::invalid_argument("unknown loaded order"); }
    }
    std::size_t previous = 0;
    const auto leg = [&](std::size_t end) {
        if (end < previous || end >= old.nodes.size()) { throw std::invalid_argument("invalid remaining stop index"); }
        bool affected = false;
        for (auto i = previous; i < end; ++i) {
            if (triggers.contains(old.roads[i])) { affected = true; break; }
        }
        PathResult path;
        if (affected) {
            ++result.searched_legs;
            path = cache ? cache->query(graph, route.nodes.back(), old.nodes[end], WeightMetric::Time)
                                    : Dijkstra::shortest_path(graph, route.nodes.back(), old.nodes[end], WeightMetric::Time);
            if (!path.reachable) { throw std::runtime_error("affected leg has no traversable path"); }
        }
        const auto& roads = affected ? path.road_sequence : old.roads;
        const auto limit = affected ? roads.size() : end;
        for (std::size_t i = affected ? 0 : previous; i < limit; ++i) {
            const auto& id = roads[i];
            const auto* edge = graph.find_edge_by_id(id);
            if (!edge || edge->from_id() != route.nodes.back() || edge->traffic_status() == TrafficStatus::Closed) {
                throw std::invalid_argument("invalid remaining road");
            }
            route.roads.push_back(id); route.nodes.push_back(edge->to_id());
            now = detail::checked_sum(now, edge->time());
            route.travel = detail::checked_sum(route.travel, edge->time());
            route.distance = detail::checked_sum(route.distance, edge->distance());
            route.cost = detail::checked_sum(route.cost, edge->cost());
        }
        if (route.nodes.back() != old.nodes[end]) { throw std::invalid_argument("disconnected remaining leg"); }
        previous = end;
    };
    for (const auto& stop : old.stops) {
        leg(stop.node_index);
        const auto found = orders.find(stop.action.order_id);
        if (!found || delivered.contains(stop.action.order_id)) { throw std::invalid_argument("invalid remaining action"); }
        const auto& order = ctx.orders[*found];
        const bool pickup = stop.action.kind == OrderActionKind::Pickup;
        if (!pickup && stop.action.kind != OrderActionKind::Delivery) { throw std::invalid_argument("invalid action kind"); }
        if (route.nodes.back() != (pickup ? order.pickup_node_id() : order.delivery_node_id())) {
            throw std::invalid_argument("order action endpoint mismatch");
        }
        const auto arrival = now;
        if (pickup) {
            if (!loaded.insert(order.id()) || order.quantity() - (ctx.capacity - load) > 1e-9) {
                throw std::invalid_argument("invalid pickup load");
            }
            now = detail::larger(now, order.release_time());
            load = detail::smaller(ctx.capacity, detail::checked_sum(load, order.quantity()));
        } else {
            if (!loaded.erase(order.id()) || order.quantity() > load + 1e-9) { throw std::invalid_argument("delivery cargo missing"); }
            if (order.release_time() > now) { throw std::invalid_argument("delivery before order release"); }
            if (order.time_window()) {
                const auto window = order.time_window()->evaluate(now);
                now = window.service_start;
                if (!window.on_time()) { result.predicted_late.push_back(order.id()); }
            }
            load = detail::larger(0.0, load - order.quantity()); delivered.insert(order.id());
        }
        const auto service = now;
        if (!pickup) { now = detail::checked_sum(now, ctx.unload_minutes); }
        route.stops.push_back({stop.action, route.nodes.size() - 1, arrival, service, now, load});
    }
    if (delivered.size() != orders.size()) { throw std::invalid_argument("remaining route omits orders"); }
    leg(old.roads.size()); route.finish_time = now;
    return result;
}
}  // namespace logistics
