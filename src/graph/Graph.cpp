#include "logistics/graph/Graph.h"
#include "logistics/structures/IdSet.h"
#include "../structures/Growth.h"
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace logistics {
MatrixWeights::MatrixWeights(std::size_t dimension) : dimension_(dimension) {
    if (!dimension) { return; }
    if (dimension > SIZE_MAX / sizeof(Cell) / dimension) {
        throw std::length_error("matrix too large");
    }
    cells_ = std::make_unique<Cell[]>(dimension * dimension);
}

MatrixWeights::MatrixWeights(const MatrixWeights& other) : MatrixWeights(other.dimension_) {
    for (std::size_t i = 0; i < dimension_ * dimension_; ++i) { cells_[i] = other.cells_[i]; }
}

Graph::Graph(const Graph& other)
    : revision_(other.revision_), index_(other.index_),
      vertices_(std::make_unique<Slot[]>(other.node_count())), capacity_(other.node_count()) {
    for (std::size_t i = 0; i < node_count(); ++i) {
        vertices_[i] = std::make_unique<Vertex>(*other.vertices_[i]);
    }
}

Graph& Graph::operator=(Graph other) noexcept {
    revision_ = std::move(other.revision_);
    index_ = std::move(other.index_);
    vertices_ = std::move(other.vertices_);
    capacity_ = other.capacity_;
    return *this;
}

void Graph::add_node(Node node) {
    if (find_node(node.id())) { throw std::invalid_argument("duplicate node id: " + node.id()); }
    const auto n = node_count();
    if (!vertices_ || n == capacity_) {
        const auto capacity = structures::detail::next_capacity(n, sizeof(Slot));
        auto expanded = std::make_unique<Slot[]>(capacity);
        for (std::size_t i = 0; i < n; ++i) { expanded[i] = std::move(vertices_[i]); }
        vertices_ = std::move(expanded);
        capacity_ = capacity;
    }
    auto revision = std::make_shared<GraphRevision>();
    auto vertex = std::make_unique<Vertex>(std::move(node));
    index_.insert(vertex->node.id(), n);
    vertices_[n] = std::move(vertex);
    revision_ = std::move(revision);
}

bool Graph::remove_node(const NodeId& id) {
    const auto* found = index_.find(id);
    if (!found) { return false; }
    const auto removed = *found;
    const auto last = node_count() - 1;
    revision_ = std::make_shared<GraphRevision>();
    // id may refer to a node or road that will be destroyed.
    const NodeId& key = vertices_[removed]->node.id();
    for (std::size_t i = 0; i < node_count(); ++i) { vertices_[i]->outgoing.erase(key); }
    index_.erase(key);
    if (removed != last) {
        vertices_[removed] = std::move(vertices_[last]);
        index_.update(vertices_[removed]->node.id(), removed);
    } else {
        vertices_[last].reset();
    }
    return true;
}

void Graph::add_edge(Edge edge) {
    if (!find_node(edge.from_id()) || !find_node(edge.to_id())) {
        throw std::invalid_argument("edge references a missing endpoint: " + edge.id());
    }
    if (find_edge_by_id(edge.id())) {
        throw std::invalid_argument("duplicate edge id: " + edge.id());
    }
    if (find_edge(edge.from_id(), edge.to_id())) {
        throw std::invalid_argument("duplicate directed edge: " + edge.from_id() + " -> " + edge.to_id());
    }
    auto revision = std::make_shared<GraphRevision>();
    auto& edges = vertices_[*index_.find(edge.from_id())]->outgoing;
    edges.insert(std::move(edge));
    revision_ = std::move(revision);
}

bool Graph::remove_edge(const NodeId& from_id, const NodeId& to_id) {
    const auto* i = index_.find(from_id);
    if (!i) { return false; }
    auto revision = std::make_shared<GraphRevision>();
    if (!vertices_[*i]->outgoing.erase(to_id)) { return false; }
    revision_ = std::move(revision);
    return true;
}

void Graph::update_edge_traffic(const NodeId& from_id, const NodeId& to_id,
                                Minutes time, TrafficStatus status) {
    const auto* i = index_.find(from_id);
    auto* link = i ? *vertices_[*i]->outgoing.locate(to_id) : nullptr;
    if (!link || link->edge.to_id() != to_id) { throw std::out_of_range("cannot update a missing edge"); }
    auto& edge = link->edge;
    auto updated = edge.with_traffic(time, status);
    if (edge.time() == time && edge.traffic_status() == status) { return; }
    revision_ = std::make_shared<GraphRevision>();
    edge = std::move(updated);
}

const Node* Graph::find_node(const NodeId& id) const noexcept {
    const auto* i = index_.find(id);
    return i ? &vertices_[*i]->node : nullptr;
}

const Edge* Graph::find_edge(const NodeId& from_id, const NodeId& to_id) const noexcept {
    const auto* i = index_.find(from_id);
    return i ? vertices_[*i]->outgoing.find(to_id) : nullptr;
}

const Edge* Graph::find_edge_by_id(const RoadId& id) const noexcept {
    for (std::size_t i = 0; i < node_count(); ++i) {
        for (const auto& edge : vertices_[i]->outgoing) {
            if (edge.id() == id) { return &edge; }
        }
    }
    return nullptr;
}

const EdgeList& Graph::outgoing_edges(const NodeId& id) const {
    const auto* i = index_.find(id);
    if (!i) { throw std::out_of_range("unknown node: " + id); }
    return vertices_[*i]->outgoing;
}

std::size_t Graph::node_count(NodeType type) const noexcept {
    std::size_t count = 0;
    for (const auto& entry : nodes()) { if (entry.second.type() == type) { ++count; } }
    return count;
}

std::size_t Graph::edge_count() const noexcept {
    std::size_t count = 0;
    for (std::size_t i = 0; i < node_count(); ++i) { count += vertices_[i]->outgoing.size(); }
    return count;
}

std::unique_ptr<const Edge*[]> Graph::roads_by_id() const {
    auto roads = std::make_unique<const Edge*[]>(edge_count());
    std::size_t n = 0;
    for (std::size_t i = 0; i < node_count(); ++i) {
        for (const auto& edge : vertices_[i]->outgoing) { roads[n++] = &edge; }
    }
    // Heap sort keeps the sampling order independent of node insertion/removal.
    const auto sift_down = [&](std::size_t root, std::size_t length) {
        const auto* item = roads[root];
        while (root < length / 2) {
            auto child = 2 * root + 1;
            if (child + 1 < length && roads[child]->id() < roads[child + 1]->id()) { ++child; }
            if (item->id() >= roads[child]->id()) { break; }
            roads[root] = roads[child];
            root = child;
        }
        roads[root] = item;
    };
    for (auto i = n / 2; i > 0; --i) { sift_down(i - 1, n); }
    while (n > 1) {
        const auto* largest = roads[0];
        roads[0] = roads[--n];
        roads[n] = largest;
        sift_down(0, n);
    }
    return roads;
}

structures::IdList Graph::sorted_node_ids() const {
    structures::IdSet ids;
    for (const auto& entry : nodes()) { ids.insert(entry.first); }
    return ids.ids();
}

AdjacencyMatrix Graph::adjacency_matrix(WeightMetric metric) const {
    if (metric != WeightMetric::Distance && metric != WeightMetric::Time && metric != WeightMetric::Cost) {
        throw std::invalid_argument("invalid weight metric");
    }
    AdjacencyMatrix matrix;
    matrix.node_ids = sorted_node_ids();
    const std::size_t count = matrix.node_ids.size();
    matrix.weights = MatrixWeights(count);
    structures::IdIndex indices;
    for (std::size_t i = 0; i < count; ++i) {
        indices.insert(matrix.node_ids[i], i);
        matrix.weights[i][i] = 0.0;
    }
    for (std::size_t i = 0; i < count; ++i) {
        for (const auto& edge : outgoing_edges(matrix.node_ids[i])) {
            matrix.weights[i][*indices.find(edge.to_id())] = edge.weight(metric);
        }
    }
    return matrix;
}

void Graph::print_adjacency_list(std::ostream& output) const {
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << std::fixed << std::setprecision(2);
    for (const auto& id : sorted_node_ids()) {
        text << id << " (" << to_string(find_node(id)->type()) << "):";
        const auto& edges = outgoing_edges(id);
        if (edges.empty()) { text << " (none)"; }
        for (const auto& edge : edges) {
            text << ' ' << edge.to_id() << " [id=" << edge.id()
                 << ", distance=" << edge.distance() << ", time=" << edge.time()
                 << ", cost=" << edge.cost() << ", traffic=" << to_string(edge.traffic_status()) << ']';
        }
        text << '\n';
    }
    output << text.str();
}

void Graph::print_adjacency_matrix(std::ostream& output, WeightMetric metric) const {
    const auto matrix = adjacency_matrix(metric);
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << std::fixed << std::setprecision(2) << "id";
    for (const auto& id : matrix.node_ids) { text << '\t' << id; }
    text << '\n';
    for (std::size_t row = 0; row < matrix.node_ids.size(); ++row) {
        text << matrix.node_ids[row];
        for (std::size_t col = 0; col < matrix.node_ids.size(); ++col) {
            const auto& weight = matrix.weights[row][col];
            text << '\t';
            if (weight) { text << *weight; } else { text << "INF"; }
        }
        text << '\n';
    }
    output << text.str();
}
}  // namespace logistics
