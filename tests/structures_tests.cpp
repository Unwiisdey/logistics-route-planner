#include "logistics/structures/IdIndex.h"
#include "logistics/structures/IdList.h"
#include "logistics/structures/IdSet.h"
#include "logistics/structures/MinHeap.h"
#include "logistics/structures/TaskDeque.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <utility>
#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif

namespace {
using namespace logistics;
using namespace logistics::structures;

void check(bool ok, const char* reason) {
    if (!ok) { throw std::runtime_error(reason); }
}

void list() {
    IdList ids;
    ids.push_back("W01");
    ids.push_back("D18");
    ids.insert(1, "T02");
    ids.insert(0, "W02");
    ids.insert(2, ids.at(3)); // Aliased argument across the first reallocation.
    check(ids.size() == 5 && ids.at(2) == "D18" && ids.at(3) == "T02", "insert lost data");
    ids.erase(0);
    ids.erase(1);
    ids.erase(ids.size() - 1);
    check(ids.size() == 2 && ids.at(0) == "W01" && ids.at(1) == "T02", "erase order");
    for (int i = 0; i < 1024; ++i) { ids.push_back(std::to_string(i)); }
    for (int i = 0; i < 1024; ++i) { check(ids.at(i + 2) == std::to_string(i), "growth"); }
    ids.clear();
    ids.push_back("D01");
    check(ids.size() == 1 && ids.at(0) == "D01", "clear and reuse");
}

void collisions() {
    IdIndex table;
    // A, E and I have the same remainder modulo four. Exercise all chain positions.
    check(table.insert("A", 0) && table.insert("E", 1) && table.insert("I", 2), "collision insert");
    check(!table.insert("A", 9) && table.find("A") && *table.find("A") == 0, "duplicate index zero");
    check(table.update("A", 17) && !table.update("X", 8), "update");
    check(table.erase("E") && !table.erase("E") && !table.find("E"), "middle unlink");
    check(table.find("A") && *table.find("A") == 17 && table.find("I"), "chain lost");
    check(table.insert("E", 8) && table.erase("A") && table.erase("E"), "tail and head unlink");
    check(table.size() == 1 && table.find("I") && *table.find("I") == 2, "surviving chain");
}

void rehash() {
    IdIndex table;
    for (std::size_t i = 0; i < 2000; ++i) {
        check(table.insert("order-" + std::to_string(i), i), "rehash insert");
    }
    check(table.size() == 2000 && table.bucket_count() >= table.size(), "bucket growth");
    for (std::size_t i = 0; i < 2000; i += 2) {
        check(table.erase("order-" + std::to_string(i)), "erase after expansion");
    }
    for (std::size_t i = 0; i < 2000; ++i) {
        const auto* value = table.find("order-" + std::to_string(i));
        check(i % 2 ? value && *value == i : !value, "wrong mapping after expansion");
    }
    table.clear();
    check(!table.find("order-17") && table.empty() && table.insert("new", 0), "clear and reuse");
}

void sorted_ids() {
    IdSet ids;
    for (const auto* id : {"T02", "W01", "D12", "D01", "D18"}) {
        check(ids.insert(id) && !ids.insert(id), "duplicate handling");
    }
    check(ids.size() == 5 && ids.at(0) == "D01" && ids.at(4) == "W01", "extremes");
    check(ids.contains("D12") && !ids.contains("D13") && !ids.contains("Z"), "binary search");
    check(!ids.erase("D20") && ids.erase("D12") && ids.erase("W01") && ids.erase("D01"), "erase");
    check(ids.size() == 2 && ids.at(0) == "D18" && ids.at(1) == "T02", "sorted after deletion");
    ids.clear();
    check(ids.empty() && ids.insert("W01"), "set reuse");
}

void heap_order() {
    MinHeap heap;
    heap.push(10, "A");
    heap.push(2, "B");
    heap.push(2, "A");
    heap.push(2, "A");
    heap.push(0, "S");
    const Candidate expected[] = {{0, "S"}, {2, "A"}, {2, "A"}, {2, "B"}, {10, "A"}};
    for (const auto& item : expected) {
        check(heap.top().weight == item.weight && heap.top().node == item.node, "heap tie or duplicate");
        heap.pop();
    }
    check(heap.empty(), "heap drained");
    // Compare every pop with a linear scan independent of the heap's internal layout.
    Candidate data[257];
    for (int i = 0; i < 257; ++i) {
        data[i] = {static_cast<double>((i * 37) % 29), "D" + std::to_string(i)};
        heap.push(data[i].weight, data[i].node);
    }
    for (int count = 257; count > 0; --count) {
        int best = 0;
        for (int i = 1; i < count; ++i) {
            if (data[i].weight < data[best].weight ||
                (data[i].weight == data[best].weight && data[i].node < data[best].node)) { best = i; }
        }
        check(heap.top().node == data[best].node && heap.top().weight == data[best].weight, "linear reference");
        heap.pop();
        data[best] = data[count - 1];
    }
}

QueuedTask task(std::size_t i) {
    return {i, {"order-" + std::to_string(i / 2), i % 2 ? OrderActionKind::Delivery : OrderActionKind::Pickup}};
}

void ring() {
    TaskDeque tasks;
    for (std::size_t i = 0; i < 4; ++i) { tasks.push_back(task(i)); }
    tasks.pop_front();
    tasks.pop_front();
    tasks.push_back(task(4));
    tasks.push_back(task(5));
    TaskDeque wrapped(tasks);
    tasks.push_front(task(1)); // Grow when the live data spans both ends of the array.
    tasks.push_front(task(0));
    for (std::size_t i = 6; i < 512; ++i) { tasks.push_back(task(i)); }
    check(wrapped.front().node_index == 2 && wrapped.back().node_index == 5, "wrapped copy");
    for (std::size_t i = 0; i < 512; ++i) {
        const auto& t = tasks.at(i);
        check(t.node_index == i && t.action.order_id == task(i).action.order_id &&
              t.action.kind == task(i).action.kind, "logical task sequence");
    }
    for (std::size_t i = 0; i < 256; ++i) {
        check(tasks.front().node_index == i && tasks.back().node_index == 511 - i, "mixed pops");
        tasks.pop_front();
        tasks.pop_back();
    }
    check(tasks.empty(), "drained");
    tasks.push_front(task(9));
    tasks.clear();
    tasks.push_back(task(7));
    check(tasks.size() == 1 && tasks.front().node_index == 7, "deque reuse");
}

void ownership() {
    const std::string long_id(100, 'Q');
    IdList ids;
    ids.push_back(long_id);
    IdList ids_copy = ids;
    ids = ids;
    ids.clear();
    ids = std::move(ids_copy);
    ids_copy.push_back("reused");
    check(ids.at(0) == long_id && ids_copy.size() == 1, "list storage ownership");

    IdSet set;
    set.insert(long_id);
    IdSet other_set;
    other_set = set;
    set.erase(long_id);
    check(other_set.contains(long_id), "set copy independent");

    IdIndex table;
    table.insert(long_id, 10);
    IdIndex copy;
    copy.insert("old", 1);
    copy = table;
    table.update(long_id, 20);
    IdIndex moved(std::move(copy));
    copy.insert("reused", 3);
    check(!moved.find("old") && moved.find(long_id) && *moved.find(long_id) == 10 &&
          copy.size() == 1, "index storage ownership");

    MinHeap heap;
    heap.push(3, long_id);
    MinHeap snapshot(heap);
    heap.pop();
    heap = std::move(snapshot);
    snapshot.push(1, "S");
    check(heap.top().node == long_id && snapshot.size() == 1, "heap storage ownership");

    TaskDeque queue;
    queue.push_front({7, {long_id, OrderActionKind::Pickup}});
    TaskDeque saved;
    saved = queue;
    queue.clear();
    queue = std::move(saved);
    saved.push_front(task(1));
    check(queue.front().action.order_id == long_id && saved.size() == 1, "queue storage ownership");
}

void boundaries() {
    IdList ids;
    IdIndex table;
    MinHeap heap;
    TaskDeque tasks;
    check(!table.find("x") && !table.erase("x") && !table.update("x", 0), "empty hash table");
    int rejected = 0;
    try { ids.insert(1, "A"); } catch (const std::out_of_range&) { ++rejected; }
    try { ids.at(0); } catch (const std::out_of_range&) { ++rejected; }
    try { ids.erase(0); } catch (const std::out_of_range&) { ++rejected; }
    try { heap.top(); } catch (const std::out_of_range&) { ++rejected; }
    try { heap.pop(); } catch (const std::out_of_range&) { ++rejected; }
    try { heap.push(NAN, "A"); } catch (const std::invalid_argument&) { ++rejected; }
    try { heap.push(INFINITY, "A"); } catch (const std::invalid_argument&) { ++rejected; }
    try { tasks.front(); } catch (const std::out_of_range&) { ++rejected; }
    try { tasks.back(); } catch (const std::out_of_range&) { ++rejected; }
    try { tasks.pop_front(); } catch (const std::out_of_range&) { ++rejected; }
    try { tasks.pop_back(); } catch (const std::out_of_range&) { ++rejected; }
    check(rejected == 11 && ids.empty() && heap.empty() && tasks.empty(), "invalid operation accepted");
}
}  // namespace

int main(int argc, char** argv) {
    struct Test { const char* name; void (*run)(); };
    const Test tests[] = {
        {"list", list}, {"collisions", collisions}, {"rehash", rehash}, {"sorted_ids", sorted_ids},
        {"heap_order", heap_order}, {"ring", ring}, {"ownership", ownership}, {"boundaries", boundaries}
    };
    bool ran = false;
    for (const auto& test : tests) {
        if (argc > 1 && std::string(argv[1]) != test.name) { continue; }
        try {
#if defined(_MSC_VER) && defined(_DEBUG)
            _CrtMemState before{}, after{}, difference{};
            _CrtMemCheckpoint(&before);
#endif
            test.run();
#if defined(_MSC_VER) && defined(_DEBUG)
            _CrtMemCheckpoint(&after);
            check(_CrtCheckMemory() != 0, "debug heap damaged");
            check(!_CrtMemDifference(&difference, &before, &after), "outstanding heap allocations");
#endif
            ran = true;
            std::cout << "PASS " << test.name << '\n';
        } catch (const std::exception& e) {
            std::cerr << "FAIL " << test.name << ": " << e.what() << '\n';
            return 1;
        }
    }
    return ran ? 0 : 1;
}
