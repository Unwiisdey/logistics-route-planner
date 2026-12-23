#pragma once
#include "logistics/model/Node.h"
#include "logistics/graph/EdgeList.h"
#include "logistics/structures/IdIndex.h"
#include "logistics/structures/IdList.h"
#include <cstddef>
#include <iosfwd>
#include <memory>
#include <optional>
#include <utility>

namespace logistics {
// Opaque state identity. Copies share a token until either graph is mutated.
struct GraphRevision final {};
// Materialized only on request. A missing cell is distinct from a zero-weight edge.
class MatrixWeights {
public:
    using Cell = std::optional<double>;
    explicit MatrixWeights(std::size_t dimension = 0);
    MatrixWeights(const MatrixWeights& other);
    MatrixWeights(MatrixWeights&& other) noexcept
        : dimension_(std::exchange(other.dimension_, 0)), cells_(std::move(other.cells_)) {}
    MatrixWeights& operator=(MatrixWeights other) noexcept {
        dimension_ = other.dimension_;
        cells_ = std::move(other.cells_);
        return *this;
    }
    bool empty() const noexcept { return !dimension_; }
    std::size_t size() const noexcept { return dimension_; }
    Cell* operator[](std::size_t row) { return cells_.get() + row * dimension_; }
    const Cell* operator[](std::size_t row) const { return cells_.get() + row * dimension_; }
private:
    std::size_t dimension_;
    std::unique_ptr<Cell[]> cells_;
};

struct AdjacencyMatrix {
    structures::IdList node_ids;
    MatrixWeights weights;
};

class Graph {
    struct Vertex {
        explicit Vertex(Node value) : node(std::move(value)) {}
        Node node;
        EdgeList outgoing;
    };
    using Slot = std::unique_ptr<Vertex>;
public:
    Graph() = default;
    Graph(const Graph& other);
    Graph(Graph&& other) noexcept = default;
    Graph& operator=(Graph other) noexcept;

    // A read-only view keeps the existing id/node traversal API without copying nodes.
    class NodeRange {
        friend class Graph;
        const Slot* data;
        std::size_t count;
        NodeRange(const Slot* slots, std::size_t n) : data(slots), count(n) {}
    public:
        struct Entry { const NodeId& first; const Node& second; };
        class Iterator {
            const Slot* slot;
        public:
            Iterator(const Slot* value) : slot(value) {}
            Entry operator*() const { return {(*slot)->node.id(), (*slot)->node}; }
            Iterator& operator++() { ++slot; return *this; }
            bool operator!=(Iterator other) const { return slot != other.slot; }
        };
        Iterator begin() const { return {data}; }
        Iterator end() const { return {count ? data + count : data}; }
    };
    const std::shared_ptr<const GraphRevision>& revision() const noexcept { return revision_; }
    void add_node(Node node);
    bool remove_node(const NodeId& id);
    void add_edge(Edge edge);
    bool remove_edge(const NodeId& from_id, const NodeId& to_id);
    void update_edge_traffic(const NodeId& from_id, const NodeId& to_id,
                             Minutes time, TrafficStatus status);
    const Node* find_node(const NodeId& id) const noexcept;
    const Edge* find_edge(const NodeId& from_id, const NodeId& to_id) const noexcept;
    const Edge* find_edge_by_id(const RoadId& id) const noexcept;
    const EdgeList& outgoing_edges(const NodeId& id) const;
    NodeRange nodes() const noexcept { return {vertices_.get(), node_count()}; }
    structures::IdList sorted_node_ids() const;
    std::size_t node_count() const noexcept { return index_.size(); }
    std::size_t node_count(NodeType type) const noexcept;
    std::size_t edge_count() const noexcept;
    // Borrowed road pointers, sorted by ID. Rebuild after any topology changes.
    std::unique_ptr<const Edge*[]> roads_by_id() const;
    AdjacencyMatrix adjacency_matrix(WeightMetric metric = WeightMetric::Distance) const;
    void print_adjacency_list(std::ostream& output) const;
    void print_adjacency_matrix(std::ostream& output,
                                WeightMetric metric = WeightMetric::Distance) const;
private:
    std::shared_ptr<const GraphRevision> revision_{std::make_shared<GraphRevision>()};
    structures::IdIndex index_;
    std::unique_ptr<Slot[]> vertices_;
    std::size_t capacity_{0};
};
}  // namespace logistics
