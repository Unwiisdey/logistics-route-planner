#include "logistics/config/OrderConfigLoader.h"
#include "logistics/config/ConfigLoader.h"
#include "ConfigJson.h"
#include "logistics/structures/IdSet.h"
#include <fstream>
#include <stdexcept>
#include <utility>

namespace logistics {
namespace {
Order read_order(const config::JsonValue& item, bool dynamic) {
    item.check_keys({"id", "warehouse_id", "pickup_node_id", "delivery_node_id", "quantity",
                     "time_window", "priority", "release_time"}, "order");
    if (item.contains("pickup_node_id") == item.contains("warehouse_id")) {
        throw ConfigError("specify exactly one of pickup_node_id and warehouse_id");
    }
    const auto pickup = item.string_field(item.contains("pickup_node_id") ? "pickup_node_id" : "warehouse_id", "order");
    std::optional<TimeWindow> window;
    const auto& value = item.at("time_window");
    if (!value.is_null()) {
        value.check_keys({"earliest", "latest"}, "time_window");
        window = TimeWindow{value.number_field("earliest", "time_window"), value.number_field("latest", "time_window")};
    }
    const auto priority = item.contains("priority") ? item.string_field("priority", "order") : (dynamic ? "urgent" : "normal");
    if (priority != "urgent" && priority != "normal") { throw ConfigError("priority must be urgent or normal"); }
    const auto release = dynamic || item.contains("release_time") ? item.number_field("release_time", "order") : 0;
    return Order(item.string_field("id", "order"), pickup,
                 item.string_field("delivery_node_id", "order"), item.number_field("quantity", "order"), window,
                 priority == "urgent" ? OrderPriority::Urgent : OrderPriority::Normal, release);
}
}  // namespace
OrderScenario OrderConfigLoader::load(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) { throw ConfigError("cannot open order scenario: " + path.u8string()); }
    return read(input);
}
OrderScenario OrderConfigLoader::read(std::istream& input) {
    try {
        const auto root = config::read_json(input);
        root->check_keys({"schema_version", "initial_orders", "dynamic_orders"}, "root");
        root->check_version();
        OrderScenario scenario;
        structures::IdSet ids;
        for (const auto* group : {"initial_orders", "dynamic_orders"}) {
            if (!root->at(group).is_array()) { throw ConfigError(std::string(group) + " must be an array"); }
            const bool dynamic = std::string(group) == "dynamic_orders";
            std::size_t index = 0;
            for (auto* item = root->at(group).first.get(); item; item = item->next.get()) {
                try {
                    auto order = read_order(*item, dynamic);
                    if (!ids.insert(order.id())) { throw ConfigError("duplicate order ID: " + order.id()); }
                    (dynamic ? scenario.dynamic_orders : scenario.initial_orders).push_back(std::move(order));
                } catch (const std::exception& error) {
                    throw ConfigError(std::string(group) + "[" + std::to_string(index) + "]: " + error.what());
                }
                ++index;
            }
        }
        scenario.dynamic_orders.sort_by_release();
        return scenario;
    } catch (const ConfigError&) { throw; }
    catch (const std::exception& error) { throw ConfigError(std::string("invalid order scenario: ") + error.what()); }
}
}  // namespace logistics
