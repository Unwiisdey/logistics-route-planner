#pragma once
#include "logistics/graph/Graph.h"
#include <cstdint>
#include "logistics/traffic/TrafficBatch.h"

namespace logistics {
struct TrafficOptions {
    Minutes interval_minutes{0.5};
    double fraction{0.1};
    double min_multiplier{1.2};
    double max_multiplier{2.0};
    std::uint32_t seed{42};
};
class TrafficSimulator {
public:
    explicit TrafficSimulator(TrafficOptions options = {});
    const TrafficOptions& options() const noexcept { return options_; }
    TrafficUpdates sample(const Graph& graph);
    // Inclusive 20%, relative to the immediately preceding time. Zero -> positive triggers.
    static bool significant_increase(Minutes before, Minutes after);
    static TrafficChanges validate(const Graph& graph, Minutes at,
                                              const TrafficUpdates& updates);
    // Validate the complete batch before mutating the graph; no topology changes.
    static TrafficChanges apply(Graph& graph, Minutes at,
                                           const TrafficUpdates& updates);
private:
    TrafficOptions options_;
    // A per-simulation MT19937 stream. Never share state between runs.
    std::uint32_t next_word() noexcept;
    std::size_t random_index(std::size_t count) noexcept;
    double congestion_factor() noexcept;
    std::uint32_t state_[624]{};
    std::size_t position_{624};
};
}  // namespace logistics
