#pragma once
#include "Json.h"
#include <cstdint>
#include "logistics/graph/Graph.h"

namespace logistics::ui {
struct Settings {
    double first_capacity{40}, second_capacity{40}, start{480};
    double interval_seconds{30}, fraction_percent{10};
    bool traffic_enabled{true};
    std::uint32_t seed{42};
    std::string strategy{"distance"};

    Settings updated(const config::JsonValue& changes) const;
    Json response() const;
};

// Dispatch events arrive from several sources. Retain the first 240 in descending
// time order, with the existing source order breaking ties.
class RecentEvents {
public:
    void add(Minutes time, Json event);
    Json response() const;
private:
    static constexpr std::size_t limit = 240;
    struct Entry { Minutes time; Json event; };
    Entry entries_[limit];
    std::size_t count_{0};
};

Graph read_editor_network(const config::JsonValue& input, bool require_connected = true);
}  // namespace logistics::ui
