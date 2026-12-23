#include "logistics/config/ConfigLoader.h"
#include "logistics/config/OrderConfigLoader.h"
#include "logistics/simulation/FleetSimulation.h"
#include "test_support.hpp"
#include <random>
#include <sstream>

using namespace logistics;
namespace {
OrderScenario scenario(const std::string& text) {
    std::istringstream input(text);
    return OrderConfigLoader::read(input);
}

void json_text() {
    const auto data = scenario(std::string("\xef\xbb\xbf") + R"({
        "dynamic_orders":[], "initial_orders":[
          {"id":"\u8ba2\u5355\ud83d\ude9a","quantity":1.25e+1,"time_window":null,
           "delivery_node_id":"D01","pickup_node_id":"W01"}],
        "schema_\u0076ersion":1})");
    check(data.initial_orders.front().id() == u8"订单🚚", "BOM and escaped Unicode");
    check_near(data.initial_orders.front().quantity(), 12.5);
    expect_throw<ConfigError>([] {
        scenario(R"({"schema_version":1,"schema_\u0076ersion":1,"initial_orders":[],"dynamic_orders":[]})");
    }, "duplicate JSON key");
}

void json_errors() {
    for (const std::string token : {"01", "1.", "1e+", "+1", "--1", R"("\ud800")", R"("\udc00")",
                                    R"("\ud800\u0041")", R"("\x11")", "\"\xc0\x80\"", "\"\xf4\x90\x80\x80\""}) {
        expect_throw<ConfigError>([&] {
            scenario("{\"schema_version\":1,\"initial_orders\":[],\"dynamic_orders\":[" + token + "]}");
        }, "invalid JSON");
    }
    expect_throw<ConfigError>([] { scenario(std::string(1000, '[')); }, "nested too deeply");
    expect_throw<ConfigError>([] {
        scenario(R"({"schema_version":1,"initial_orders":[],"dynamic_orders":[],})");
    }, "invalid JSON");
}

void stable_release() {
    std::ostringstream text;
    text << R"({"schema_version":1,"initial_orders":[],"dynamic_orders":[)";
    for (int i = 0; i < 257; ++i) {
        if (i) { text << ','; }
        text << R"({"id":"O)" << i << R"(","warehouse_id":"W","delivery_node_id":"D","quantity":1,)"
             << R"("time_window":null,"release_time":)" << i % 7 << '}';
    }
    text << "]}";
    auto orders = scenario(text.str()).dynamic_orders;
    std::size_t index = 0;
    for (int time = 0; time < 7; ++time) {
        for (int i = time; i < 257; i += 7) {
            check(orders[index++].id() == "O" + std::to_string(i), "stable release order");
        }
    }
    auto copy = orders;
    copy.remove_order(copy.front().id());
    check(copy.size() == 256 && orders.front().id() == "O0", "independent order storage");
    copy.sort_for_dispatch();
    copy.push_back(orders.front());
    check(copy.size() == 257 && copy.back().id() == "O0", "append after sorting");
}

void edit_actions() {
    ActionList actions{{"A"}, {"B"}, {"C"}, {"D"}};
    actions.insert(0, {"M", OrderActionKind::Pickup});
    actions.insert(4, {"M", OrderActionKind::Delivery});
    auto copy = actions;
    copy.relocate(5, 1);
    copy.relocate(2, 5);
    copy.remove_order(copy.front().order_id);
    check(copy.size() == 4 && copy[0].order_id == "D" && copy[1].order_id == "B" &&
          copy[2].order_id == "C" && copy[3].order_id == "A", "remove both actions, retain other actions");
    check(actions.size() == 6 && actions.front().kind == OrderActionKind::Pickup, "independent candidate");
    expect_throw<std::out_of_range>([&] { copy.relocate(0, 4); });
    auto moved = std::move(copy);
    copy.push_back({"Z"});
    check(moved.size() == 4 && copy.front().order_id == "Z", "reuse moved-from action list");
}

void traffic_stream() {
    Graph graph;
    graph.add_node(Node("W", NodeType::Warehouse, 0, 0));
    for (const auto& id : {"D", "C", "A", "B"}) {
        graph.add_node(Node(id, NodeType::DeliveryPoint, 0, 0));
        graph.add_edge(Edge(id, "W", id, 1, 1, 1));
    }
    TrafficOptions options;
    options.fraction = 1;
    TrafficSimulator simulator(options);
    // Independent test oracle for multiple state renewals.
    std::mt19937 reference(options.seed);
    for (int round = 0; round < 200; ++round) {
        std::string ids = "ABCD";
        for (std::size_t i = 1; i < ids.size(); ++i) {
            const auto j = reference() % (i + 1);
            std::swap(ids[i], ids[j]);
        }
        const auto batch = simulator.sample(graph);
        check(batch.size() == ids.size(), "sample all roads");
        for (std::size_t i = 0; i < batch.size(); ++i) {
            check(batch[i].road_id == ids.substr(i, 1), "road permutation");
            const auto low = reference();
            const auto high = reference();
            const double fraction = (high + low / 4294967296.0) / 4294967296.0;
            check_near(batch[i].time, 1.2 + fraction * 0.8);
        }
    }
}

void cancel_and_replan() {
    Graph graph;
    graph.add_node(Node("W", NodeType::Warehouse, 0, 0));
    graph.add_node(Node("D", NodeType::DeliveryPoint, 1, 0));
    graph.add_node(Node("T", NodeType::TransferStation, 2, 0));
    graph.add_edge(Edge("WD", "W", "D", 1, 5, 1));
    graph.add_edge(Edge("DW", "D", "W", 1, 5, 1));
    graph.add_edge(Edge("DT", "D", "T", 1, 2, 1));
    graph.add_edge(Edge("TD", "T", "D", 1, 2, 1));
    FleetSimulation fleet(graph, {{"V1", "W", 5}, {"V2", "W", 5}},
                          {Order("A", "W", "D", 4, {}), Order("B", "W", "D", 4, {})}, 0);
    fleet.advance(1);
    const auto owner = fleet.insert_order(DynamicOrder::urgent("C", "T", "D", 1, 1)).vehicle_id;
    check(owner && fleet.waiting_pickups("T").size() == 1, "hub order assigned before pickup");
    fleet.apply_traffic({{"DT", 4, TrafficStatus::Congested}});
    std::string reason;
    check(fleet.cancel_order("C", reason), "cancel pending hub order after repair");
    check(fleet.waiting_pickups("T").empty() && fleet.ownership().at("C") == *owner, "remove pending cargo only");
    check(!fleet.insert_order(DynamicOrder::urgent("C", "T", "D", 1, 1)).accepted, "cancelled ID stays reserved");
    fleet.advance(30);
    for (const auto& spec : fleet.vehicle_specs()) {
        const auto& vehicle = fleet.vehicle(spec.id);
        check(vehicle.finished() && vehicle.snapshot().delivered_count == 1, "original orders preserved");
        check(vehicle.remaining_actions().empty(), "no stale actions after cancellation");
        check_near(vehicle.vehicle().current_load(), 0);
    }
}
}  // namespace

int main(int argc, char* argv[]) {
    return run_tests(argc, argv, {{"json_text", json_text}, {"json_errors", json_errors},
        {"stable_release", stable_release}, {"edit_actions", edit_actions},
        {"traffic_stream", traffic_stream}, {"cancel_and_replan", cancel_and_replan}});
}
