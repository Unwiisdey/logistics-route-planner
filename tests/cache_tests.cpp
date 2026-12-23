#include "test_support.hpp"
#include "logistics/planning/ShortestPathCache.h"

using namespace logistics;
namespace {
Graph network() {
    Graph g;
    g.add_node(Node("W", NodeType::Warehouse, 0, 0));
    g.add_node(Node("A", NodeType::DeliveryPoint, 1, 0));
    g.add_node(Node("B", NodeType::DeliveryPoint, 0, 1));
    g.add_node(Node("Z", NodeType::DeliveryPoint, 3, 3));
    for (const auto& e : std::vector<Edge>{Edge("WA", "W", "A", 1, 5, 4), Edge("WB", "W", "B", 3, 1, 1),
        Edge("BA", "B", "A", 1, 1, 1), Edge("AW", "A", "W", 1, 1, 1)}) { g.add_edge(e); }
    return g;
}
void hits_and_metrics() {
    auto g = network(); ShortestPathCache cache;
    auto first = cache.query(g, "W", "A"); first.road_sequence.clear();
    check(cache.query(g, "W", "A").road_sequence == structures::IdList{"WA"}, "returned copy independent");
    check(cache.stats().hits == 1 && cache.stats().misses == 1, "hit avoids search");
    for (auto metric : {WeightMetric::Time, WeightMetric::Cost}) {
        check(cache.query(g, "W", "A", metric).road_sequence == structures::IdList({"WB", "BA"}), "metric isolated");
    }
    check(cache.stats().misses == 3, "three metric keys");
    check(cache.query(g, "A", "W").road_sequence == structures::IdList{"AW"}, "direction isolated");
}
void traffic_invalidation() {
    auto g = network(); ShortestPathCache cache;
    cache.query(g, "W", "A", WeightMetric::Time);
    g.update_edge_traffic("W", "A", .5, TrafficStatus::Clear); // Decrease on a non-cached road creates a better route.
    check(cache.query(g, "W", "A", WeightMetric::Time).road_sequence == structures::IdList{"WA"}, "decrease outside old route invalidates");
    g.update_edge_traffic("W", "A", 10, TrafficStatus::Congested);
    check_near(cache.query(g, "W", "A").total_travel_minutes, 10); // Distance result must also refresh travel totals.
    g.update_edge_traffic("W", "A", 10, TrafficStatus::Closed);
    check(cache.query(g, "W", "A").road_sequence == structures::IdList({"WB", "BA"}), "closed edge excluded");
    g.update_edge_traffic("W", "A", 5, TrafficStatus::Clear);
    check(cache.query(g, "W", "A").road_sequence == structures::IdList{"WA"}, "reopening invalidates");
    check(cache.stats().invalidations == 4, "each graph revision invalidated once");
}
void topology_and_unreachable() {
    auto g = network(); ShortestPathCache cache;
    check(!cache.query(g, "W", "Z").reachable, "unreachable result");
    check(!cache.query(g, "W", "Z").reachable && cache.stats().hits == 1, "negative result cached");
    g.add_edge(Edge("AZ", "A", "Z", 1, 1, 1));
    check(cache.query(g, "W", "Z").reachable, "new edge invalidates negative result");
    g.remove_edge("A", "Z"); check(!cache.query(g, "W", "Z").reachable, "removed edge invalidates");
    g.remove_node("Z"); expect_throw<std::invalid_argument>([&] { cache.query(g, "W", "Z"); });
    g.add_node(Node("Z", NodeType::DeliveryPoint, 0, 0));
    check(!cache.query(g, "W", "Z").reachable, "re-added ID cannot reuse old path");
}
void graph_identity() {
    auto first = network(); auto copied = first; ShortestPathCache cache;
    cache.query(first, "W", "A"); cache.query(copied, "W", "A");
    check(cache.stats().hits == 1, "unchanged copy shares state token");
    copied.update_edge_traffic("W", "A", 8, TrafficStatus::Congested);
    check_near(cache.query(copied, "W", "A").total_travel_minutes, 8);
    check_near(cache.query(first, "W", "A").total_travel_minutes, 5);
    first = copied; check_near(cache.query(first, "W", "A").total_travel_minutes, 8);
    first = network(); check_near(cache.query(first, "W", "A").total_travel_minutes, 5);
    auto moved = std::move(first); check_near(cache.query(moved, "W", "A").total_travel_minutes, 5);
}
void lru_and_disabled() {
    const auto g = network(); ShortestPathCache cache(2);
    cache.query(g, "W", "A"); cache.query(g, "W", "B"); cache.query(g, "W", "A");
    cache.query(g, "A", "W"); // WB is least recently used.
    cache.query(g, "W", "A"); check(cache.stats().hits == 2, "hot entry retained");
    cache.query(g, "W", "B");
    check(cache.size() == 2 && cache.stats().evictions == 2, "bounded least recently used eviction");
    ShortestPathCache disabled(0);
    disabled.query(g, "W", "A"); disabled.query(g, "W", "A");
    check(disabled.size() == 0 && disabled.stats().hits == 0 && disabled.stats().misses == 2, "disabled means actual searches");
    cache.clear(); check(cache.size() == 0 && cache.stats().hits == 0, "explicit reset");
}
void key_boundaries() {
    Graph g;
    for (const auto& id : {"A", "BC", "AB", "C"}) { g.add_node(Node(id, NodeType::TransferStation, 0, 0)); }
    g.add_edge(Edge("one", "A", "BC", 1, 2, 3));
    g.add_edge(Edge("two", "AB", "C", 4, 5, 6));
    ShortestPathCache cache(1);
    for (int i = 0; i < 10; ++i) {
        check_near(cache.query(g, "A", "BC").total_distance_km, 1);
        check_near(cache.query(g, "AB", "C").total_distance_km, 4);
        cache.query(g, "AB", "C");
    }
    check(cache.stats().evictions == 19 && cache.stats().hits == 10, "distinct keys with same concatenation");
}

void ring_growth() {
    auto g = network();
    ShortestPathCache cache(6);
    for (const auto& from : {"W", "A"}) {
        for (const auto& to : {"A", "B", "Z"}) { cache.query(g, from, to); }
    }
    cache.query(g, "W", "B"); // Move an interior slot to the newest end.
    cache.query(g, "A", "Z"); // Then move another interior slot.
    auto copy = cache;
    copy.query(g, "Z", "W");
    copy.query(g, "B", "A");
    copy.query(g, "W", "B");
    check(copy.stats().evictions == 2 && copy.stats().hits == 3, "recent entry survives two evictions");
    copy.query(g, "W", "Z");
    check(copy.stats().evictions == 3, "second-oldest was evicted");
    cache.query(g, "W", "Z");
    check(cache.stats().evictions == 0 && cache.stats().hits == 3, "cache copy is independent");
}

void invalid_and_noop() {
    auto g = network(); ShortestPathCache cache; cache.query(g, "W", "A");
    const auto version = g.revision();
    g.update_edge_traffic("W", "A", 5, TrafficStatus::Clear);
    check(!g.remove_node("missing") && !g.remove_edge("W", "Z"), "failed removals");
    expect_throw<std::invalid_argument>([&] { g.update_edge_traffic("W", "A", -1, TrafficStatus::Clear); });
    check(version == g.revision(), "no-op and rejected mutation keep version");
    expect_throw<std::invalid_argument>([&] { cache.query(g, "bad", "A"); });
    expect_throw<std::invalid_argument>([&] { cache.query(g, "W", "A", static_cast<WeightMetric>(99)); });
    cache.query(g, "W", "A"); check(cache.stats().hits == 1, "invalid query does not poison cache");
    check(cache.query(g, "W", "W").road_sequence.empty(), "same node path");
}
}  // namespace
int main(int argc, char* argv[]) {
    return run_tests(argc, argv, {{"key_boundaries", key_boundaries}, {"ring_growth", ring_growth},
        {"hits_and_metrics", hits_and_metrics}, {"traffic_invalidation", traffic_invalidation},
        {"topology_and_unreachable", topology_and_unreachable}, {"graph_identity", graph_identity},
        {"lru_and_disabled", lru_and_disabled}, {"invalid_and_noop", invalid_and_noop}});
}
