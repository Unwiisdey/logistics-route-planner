#include "logistics/config/ConfigLoader.h"
#include "ConfigJson.h"
#include <fstream>
#include <string>

namespace logistics {
namespace {
NodeType node_type(const std::string& name) {
    if (name == "warehouse") { return NodeType::Warehouse; }
    if (name == "delivery_point") { return NodeType::DeliveryPoint; }
    if (name == "transfer_station") { return NodeType::TransferStation; }
    throw std::invalid_argument("unknown node type: " + name);
}

TrafficStatus traffic_status(const std::string& name) {
    if (name == "clear") { return TrafficStatus::Clear; }
    if (name == "congested") { return TrafficStatus::Congested; }
    if (name == "closed") { return TrafficStatus::Closed; }
    throw std::invalid_argument("unknown traffic_status: " + name);
}
}  // namespace

Graph ConfigLoader::load_network(const std::filesystem::path& path, bool require_course_size) {
    std::ifstream input(path, std::ios::binary);
    if (!input) { throw ConfigError("cannot open network file: " + path.u8string()); }
    try {
        return read_network(input, require_course_size);
    } catch (const ConfigError& error) {
        throw ConfigError(path.u8string() + ": " + error.what());
    }
}

Graph ConfigLoader::read_network(std::istream& input, bool require_course_size) {
    try {
        const auto root = config::read_json(input);
        root->check_keys({"schema_version", "nodes", "edges"}, "root");
        root->check_version();
        const auto& nodes = root->at("nodes");
        const auto& edges = root->at("edges");
        if (!nodes.is_array() || !edges.is_array()) {
            throw ConfigError("nodes and edges must be arrays");
        }
        Graph graph;
        std::size_t index = 0;
        for (auto* current = nodes.first.get(); current; current = current->next.get(), ++index) {
            const auto context = "nodes[" + std::to_string(index) + "]";
            const auto& item = *current;
            item.check_keys({"id", "type", "x", "y", "demand", "time_window"}, context);
            try {
                std::optional<TimeWindow> window;
                if (item.contains("time_window") && !item.at("time_window").is_null()) {
                    const auto& value = item.at("time_window");
                    const auto window_context = context + ".time_window";
                    value.check_keys({"earliest", "latest"}, window_context);
                    window = TimeWindow{value.number_field("earliest", window_context),
                                        value.number_field("latest", window_context)};
                }
                graph.add_node(Node(item.string_field("id", context),
                                    node_type(item.string_field("type", context)),
                                    item.number_field("x", context), item.number_field("y", context),
                                    item.contains("demand") ? item.number_field("demand", context) : 0.0,
                                    window));
            } catch (const std::invalid_argument& error) {
                throw ConfigError(context + ": " + error.what());
            }
        }
        index = 0;
        for (auto* current = edges.first.get(); current; current = current->next.get(), ++index) {
            const auto context = "edges[" + std::to_string(index) + "]";
            const auto& item = *current;
            item.check_keys({"id", "from_id", "to_id", "distance", "time", "cost", "traffic_status"}, context);
            try {
                const auto from = item.string_field("from_id", context);
                const auto to = item.string_field("to_id", context);
                const auto id = item.contains("id") ? item.string_field("id", context) : from + "->" + to;
                const auto status = item.contains("traffic_status")
                    ? traffic_status(item.string_field("traffic_status", context)) : TrafficStatus::Clear;
                graph.add_edge(Edge(id, from, to, item.number_field("distance", context),
                                    item.number_field("time", context), item.number_field("cost", context), status));
            } catch (const std::invalid_argument& error) {
                throw ConfigError(context + ": " + error.what());
            }
        }
        if (require_course_size) { validate_course_size(graph); }
        return graph;
    } catch (const std::ios_base::failure& error) {
        throw ConfigError(std::string("network input read failed: ") + error.what());
    }
}

void ConfigLoader::validate_course_size(const Graph& graph) {
    if (graph.node_count() < 30 || graph.node_count(NodeType::Warehouse) < 2 ||
        graph.node_count(NodeType::DeliveryPoint) < 15 ||
        graph.node_count(NodeType::TransferStation) < 3 || graph.edge_count() < 50) {
        throw ConfigError("course network requires >=30 nodes, >=2 warehouses, >=15 delivery points, "
                          ">=3 transfer stations and >=50 directed edges");
    }
}
}  // namespace logistics
