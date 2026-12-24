#include "BridgeSupport.h"
#include "logistics/structures/IdIndex.h"
#include <cmath>
#include <stdexcept>
#include <utility>

namespace logistics::ui {
Settings Settings::updated(const config::JsonValue& changes) const {
    changes.check_keys({"capacity_v01", "capacity_v02", "start_time", "traffic_interval_seconds",
                        "traffic_fraction_percent", "traffic_enabled", "seed", "strategy"}, "settings");
    const auto number = [&](const char* key, double current, double low, double high) {
        const double value = changes.number_or(key, current);
        if (value < low || value > high) { throw std::invalid_argument(std::string("setting out of range: ") + key); }
        return value;
    };
    Settings next = *this;
    next.first_capacity = number("capacity_v01", first_capacity, .01, 100000);
    next.second_capacity = number("capacity_v02", second_capacity, .01, 100000);
    next.start = number("start_time", start, 0, 1439);
    next.interval_seconds = number("traffic_interval_seconds", interval_seconds, 1, 3600);
    next.fraction_percent = number("traffic_fraction_percent", fraction_percent, .01, 100);
    const auto next_seed = number("seed", seed, 0, 4294967295.0);
    if (std::floor(next_seed) != next_seed) { throw std::invalid_argument("invalid traffic seed"); }
    next.seed = static_cast<std::uint32_t>(next_seed);
    if (const auto* enabled = changes.find("traffic_enabled")) {
        if (enabled->kind != config::JsonValue::Kind::Boolean) { throw std::invalid_argument("invalid traffic settings"); }
        next.traffic_enabled = enabled->text == "true";
    }
    next.strategy = changes.string_or("strategy", strategy);
    if (next.strategy != "distance" && next.strategy != "cost") { throw std::invalid_argument("invalid strategy"); }
    return next;
}

Json Settings::response() const {
    return {{"capacity_v01", first_capacity}, {"capacity_v02", second_capacity}, {"start_time", start},
            {"traffic_interval_seconds", interval_seconds}, {"traffic_fraction_percent", fraction_percent},
            {"traffic_enabled", traffic_enabled}, {"seed", static_cast<std::size_t>(seed)}, {"strategy", strategy}};
}

void RecentEvents::add(Minutes time, Json event) {
    if (count_ == limit && time <= entries_[limit - 1].time) { return; }
    std::size_t first = 0, last = count_;
    while (first < last) {
        const auto mid = first + (last - first) / 2;
        if (entries_[mid].time >= time) { first = mid + 1; }
        else { last = mid; }
    }
    if (count_ < limit) { ++count_; }
    for (auto i = count_ - 1; i > first; --i) { entries_[i] = std::move(entries_[i - 1]); }
    entries_[first] = {time, std::move(event)};
}

Json RecentEvents::response() const {
    auto result = Json::array();
    for (std::size_t i = 0; i < count_; ++i) { result.push_back(entries_[i].event); }
    return result;
}

namespace {
void check_round_trips(const Graph& graph) {
    const auto* depot = graph.find_node("W01");
    if (!depot || depot->type() != NodeType::Warehouse) { throw std::invalid_argument("请保留出发仓库 W01"); }
    structures::IdIndex index;
    auto incoming = std::make_unique<structures::IdList[]>(graph.node_count());
    for (const auto& entry : graph.nodes()) { index.insert(entry.first, index.size()); }
    for (const auto& entry : graph.nodes()) {
        for (const auto& edge : graph.outgoing_edges(entry.first)) {
            if (edge.traffic_status() != TrafficStatus::Closed) {
                incoming[*index.find(edge.to_id())].push_back(edge.from_id());
            }
        }
    }
    // Forward BFS tests departures. BFS on the transpose tests every return.
    for (bool backwards : {false, true}) {
        structures::IdList queue{"W01"};
        auto seen = std::make_unique<bool[]>(graph.node_count());
        seen[*index.find("W01")] = true;
        const auto visit = [&](const NodeId& next) {
            auto& visited = seen[*index.find(next)];
            if (!visited) { visited = true; queue.push_back(next); }
        };
        for (std::size_t head = 0; head < queue.size(); ++head) {
            const auto id = queue[head];
            if (backwards) {
                for (const auto& next : incoming[*index.find(id)]) { visit(next); }
            } else {
                for (const auto& edge : graph.outgoing_edges(id)) {
                    if (edge.traffic_status() != TrafficStatus::Closed) { visit(edge.to_id()); }
                }
            }
        }
        if (queue.size() != graph.node_count()) {
            throw std::invalid_argument("存在无法从 W01 到达或无法返回 W01 的节点，请补全道路");
        }
    }
}
}  // namespace

Graph read_editor_network(const config::JsonValue& input, bool require_connected) {
    if (!input.is_object() || !input.contains("nodes") || !input.contains("edges") ||
        !input.at("nodes").is_array() || !input.at("edges").is_array() ||
        input.at("nodes").child_count() > 300 || input.at("edges").child_count() > 2000) {
        throw std::invalid_argument("地图格式无效或超过 300 节点 / 2000 道路");
    }
    auto graph = config::network_from_json(input);
    for (const auto& entry : graph.nodes()) {
        const auto& n = entry.second;
        if (n.id().size() > 40 || std::abs(n.x()) > 10000 || std::abs(n.y()) > 10000) {
            throw std::invalid_argument("节点编号过长或坐标超出范围");
        }
        for (const auto& edge : graph.outgoing_edges(entry.first)) {
            if (edge.id().size() > 40) { throw std::invalid_argument("道路编号过长"); }
        }
    }
    if (require_connected) { check_round_trips(graph); }
    return graph;
}
}  // namespace logistics::ui
