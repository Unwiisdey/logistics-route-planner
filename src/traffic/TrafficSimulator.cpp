#include "logistics/traffic/TrafficSimulator.h"
#include "logistics/structures/IdSet.h"
#include <cmath>
#include <stdexcept>

namespace logistics {
TrafficSimulator::TrafficSimulator(TrafficOptions options) : options_(options) {
    if (!std::isfinite(options.interval_minutes) || options.interval_minutes <= 0 ||
        !std::isfinite(options.fraction) || options.fraction <= 0 || options.fraction > 1 ||
        !std::isfinite(options.min_multiplier) || options.min_multiplier < 1.2 ||
        !std::isfinite(options.max_multiplier) || options.max_multiplier < options.min_multiplier) {
        throw std::invalid_argument("invalid traffic interval, fraction or congestion multiplier");
    }
    state_[0] = options.seed;
    for (std::uint32_t i = 1; i < 624; ++i) {
        const auto last = state_[i - 1];
        state_[i] = 1812433253u * (last ^ (last >> 30)) + i;
    }
}

std::uint32_t TrafficSimulator::next_word() noexcept {
    // MT19937, 32-bit parameters. All arithmetic wraps in unsigned words.
    if (position_ == 624) {
        for (std::size_t i = 0; i < 624; ++i) {
            const auto bits = (state_[i] & 0x80000000u) | (state_[(i + 1) % 624] & 0x7fffffffu);
            state_[i] = state_[(i + 397) % 624] ^ (bits >> 1) ^ ((bits & 1u) ? 0x9908b0dfu : 0u);
        }
        position_ = 0;
    }
    auto value = state_[position_++];
    value ^= value >> 11;
    value ^= (value << 7) & 0x9d2c5680u;
    value ^= (value << 15) & 0xefc60000u;
    return value ^ (value >> 18);
}

std::size_t TrafficSimulator::random_index(std::size_t count) noexcept {
    // Reject the incomplete final group to keep all indices equally likely.
    const std::uint64_t range = std::uint64_t{1} << 32;
    const auto limit = range - range % count;
    std::uint32_t value;
    do { value = next_word(); } while (value >= limit);
    return value % count;
}

double TrafficSimulator::congestion_factor() noexcept {
    const double scale = 4294967296.0;
    const double low = next_word();
    const double high = next_word();
    const double fraction = (low + high * scale) / (scale * scale);
    return options_.min_multiplier + fraction * (options_.max_multiplier - options_.min_multiplier);
}

bool TrafficSimulator::significant_increase(Minutes before, Minutes after) {
    if (!std::isfinite(before) || !std::isfinite(after) || before < 0 || after < 0) {
        throw std::invalid_argument("traffic time must be finite and nonnegative");
    }
    if (before == 0) { return after > 0; }
    return after > before && (after - before) / before >= 0.2 - 1e-12;
}
TrafficUpdates TrafficSimulator::sample(const Graph& graph) {
    auto eligible = graph.roads_by_id();
    const auto total = graph.edge_count();
    if (total > UINT32_MAX) { throw std::length_error("too many roads to sample"); }
    std::size_t n = 0;
    for (std::size_t i = 0; i < total; ++i) {
        const auto* edge = eligible[i];
        if (edge->traffic_status() != TrafficStatus::Closed && edge->base_time() > 0) {
            eligible[n++] = edge;
        }
    }
    // Forward Fisher-Yates shuffle without replacement.
    for (std::size_t i = 1; i < n; ++i) {
        const auto j = random_index(i + 1);
        const auto* temp = eligible[i];
        eligible[i] = eligible[j];
        eligible[j] = temp;
    }
    const auto count = static_cast<std::size_t>(std::ceil(options_.fraction * n));
    TrafficUpdates result;
    for (std::size_t i = 0; i < count; ++i) {
        const auto& edge = *eligible[i];
        const bool recover = edge.traffic_status() == TrafficStatus::Congested;
        const double time = recover ? edge.base_time() : edge.base_time() * congestion_factor();
        if (!std::isfinite(time)) { throw std::overflow_error("congestion time overflow"); }
        result.push_back({edge.id(), time, recover ? TrafficStatus::Clear : TrafficStatus::Congested});
    }
    return result;
}
TrafficChanges TrafficSimulator::validate(const Graph& graph, Minutes at, const TrafficUpdates& updates) {
    if (!std::isfinite(at) || at < 0) { throw std::invalid_argument("invalid traffic event time"); }
    structures::IdSet unique;
    TrafficChanges changes;
    for (const auto& update : updates) {
        const auto* edge = graph.find_edge_by_id(update.road_id);
        if (!edge || !unique.insert(update.road_id)) { throw std::invalid_argument("unknown or duplicate traffic road"); }
        if (edge->traffic_status() == TrafficStatus::Closed ||
            (update.status != TrafficStatus::Clear && update.status != TrafficStatus::Congested)) {
            throw std::invalid_argument("stage 6 traffic supports clear/congested roads only");
        }
        const bool trigger = significant_increase(edge->time(), update.time);
        changes.push_back({at, edge->id(), edge->time(), update.time, edge->traffic_status(), update.status, trigger});
    }
    return changes;
}
TrafficChanges TrafficSimulator::apply(Graph& graph, Minutes at, const TrafficUpdates& updates) {
    auto changes = validate(graph, at, updates);
    for (const auto& update : updates) {
        const auto* edge = graph.find_edge_by_id(update.road_id);
        const auto from = edge->from_id(), to = edge->to_id();
        graph.update_edge_traffic(from, to, update.time, update.status);
    }
    return changes;
}
}  // namespace logistics
