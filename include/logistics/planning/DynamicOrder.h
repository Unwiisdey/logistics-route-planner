#pragma once
#include "logistics/model/OrderAction.h"
#include "logistics/planning/Planner.h"
#include "logistics/planning/ShortestPathCache.h"
#include "logistics/model/OrderList.h"
#include "logistics/planning/OrderSequence.h"
#include "logistics/structures/IdSet.h"

namespace logistics {
struct OrderRoute {
    structures::IdList nodes;
    structures::IdList roads;
    ScheduledStops stops;
    Minutes start_time{0};
    Minutes finish_time{0};
    double distance{0};
    double cost{0};
    Minutes travel{0};
    bool time_fallback{false};  // Fastest paths rescued an otherwise late candidate.
};
struct OrderPlanningContext {
    NodeId start_node;
    NodeId warehouse;
    Minutes start_time{0};
    double capacity{0};
    double current_load{0};
    Minutes unload_minutes{0};
    RouteStrategy strategy{RouteStrategy::ShortestDistance};
    OrderList orders;                 // Every remaining accepted order.
    structures::IdSet loaded;                  // Cargo physically on vehicle at the anchor.
    ActionList incumbent;        // Remaining actions; feasible local moves may reorder them.
};
struct InsertionResult {
    bool accepted{false};
    std::string reason;
    OrderRoute route;
};
class DynamicOrder {
public:
    // Bounded relocation search, with full constraint checks and optional urgent-order priority.
    static InsertionResult improve(const Graph& graph, const OrderPlanningContext& context,
                                   InsertionResult seed, ShortestPathCache* cache = nullptr,
                                   const OrderId& urgent_focus = {});
    static Order urgent(OrderId id, NodeId warehouse, NodeId destination, double quantity,
                        Minutes received_at, Minutes deadline_after = 60);
    static InsertionResult evaluate(const Graph& graph, const OrderPlanningContext& context,
                                    const ActionList& sequence, ShortestPathCache* cache = nullptr);
    static InsertionResult insert(const Graph& graph, const OrderPlanningContext& context, const Order& order,
                                  ShortestPathCache* cache = nullptr);
    static InsertionResult initial(const Graph& graph, OrderPlanningContext context, ShortestPathCache* cache = nullptr);
};
}  // namespace logistics
