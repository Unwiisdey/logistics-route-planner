#include "test_support.hpp"
#include "logistics/planning/Dijkstra.h"
#include <algorithm>
#include <limits>
#include <map>
#include <set>
using namespace logistics;
Graph graph() {
    Graph g;
    for (const auto& id : {"S","A","B","Z"}) { g.add_node(Node(id,NodeType::DeliveryPoint,0,0)); }
    g.add_edge(Edge("SA","S","A",10,1,5));
    g.add_edge(Edge("SB","S","B",1,2,2));
    g.add_edge(Edge("BA","B","A",1,2,1));
    g.add_edge(Edge("AB","A","B",0,0,0));
    g.add_edge(Edge("SZ","S","Z",1,1,1,TrafficStatus::Closed));
    return g;
}
bool has(const DijkstraTrace& t,const std::string& kind) {
    return std::any_of(t.events.begin(),t.events.end(),[&](const DijkstraEvent& e){return e.kind==kind;});
}
void replay() {
    const auto g=graph();const auto t=Dijkstra::trace(g,"S","Z");
    std::multiset<std::pair<double,NodeId>> heap;
    std::map<NodeId,std::optional<double>> distances;
    std::map<NodeId,NodeId> parents;
    std::set<NodeId> settled;
    for(const auto& entry:g.nodes())distances[entry.first]=std::nullopt;
    std::optional<std::pair<double,NodeId>> popped;
    for(const auto& e:t.events){
        if(e.kind=="initialize"){check(e.node=="S","source initialized");distances[e.node]=0;heap.emplace(0,e.node);}
        else if(e.kind=="pop"){
            check(!heap.empty(),"pop has a candidate");popped=*heap.begin();heap.erase(heap.begin());
            check(popped->second==e.node,"actual minimum node popped");check_near(popped->first,*e.value);
        }else if(e.kind=="settle"){
            check(distances[e.node]==e.value,"settled value current");
            check(settled.insert(e.node).second,"settled once");
        }else if(e.kind=="skip"){
            check(e.value!=distances[e.node]&&e.previous==distances[e.node],"stale entry explanation");
        }else if(e.kind=="check"||e.kind=="relax"||e.kind=="keep"){
            const auto* road=g.find_edge_by_id(e.road);
            check(road&&road->from_id()==e.from&&road->to_id()==e.node,"edge endpoints logged");
            check(road->traffic_status()!=TrafficStatus::Closed,"closed edge excluded");
            check_near(*e.value,*distances[e.from]+road->distance());
            check(e.previous==distances[e.node],"previous value logged before update");
            if(e.kind=="relax"){
                check(!e.previous||*e.value<*e.previous,"strict improvement");
                distances[e.node]=e.value;parents[e.node]=e.from;heap.emplace(*e.value,e.node);
            }else if(e.kind=="keep"){check(e.previous&&*e.value>=*e.previous,"keep reason valid");}
        }
    }
    check(has(t,"skip")&&has(t,"keep")&&has(t,"check")&&has(t,"relax"),"all key operations observed");
    check(!t.result.reachable&&t.events.back().kind=="unreachable"&&heap.empty(),"unreachable exhausts heap");
    check_near(*distances["A"],2);check(parents["A"]=="B","predecessor improved");
}
void metrics() {
    const auto g=graph();
    for(const auto metric:{WeightMetric::Distance,WeightMetric::Time,WeightMetric::Cost}){
        const auto t=Dijkstra::trace(g,"S","A",metric),normal=Dijkstra::trace(g,"S","A",metric);
        const auto p=Dijkstra::shortest_path(g,"S","A",metric);
        check(t.result.node_sequence==p.node_sequence&&t.result.road_sequence==p.road_sequence,"same algorithm path");
        check_near(t.result.total_distance_km,p.total_distance_km);
        check_near(t.result.total_travel_minutes,p.total_travel_minutes);check_near(t.result.total_cost_yuan,p.total_cost_yuan);
        check(t.events.size()==normal.events.size(),"repeatable event count");
        for(std::size_t i=0;i<t.events.size();++i)check(t.events[i].kind==normal.events[i].kind&&t.events[i].node==normal.events[i].node&&t.events[i].value==normal.events[i].value,"repeatable events");
        if(metric==WeightMetric::Time)check(t.result.road_sequence==std::vector<RoadId>{"SA"},"time chooses direct road");
        else check(t.result.road_sequence==std::vector<RoadId>({"SB","BA"}),"distance/cost chooses detour");
    }
}
void boundaries() {
    auto g=graph();const auto t=Dijkstra::trace(g,"S","S");
    check(t.result.reachable&&t.result.node_sequence==std::vector<NodeId>{"S"},"same endpoint");
    check(t.events.size()==4,"initialize/pop/settle/finish only");
    check_near(t.result.total_distance_km,0);
    expect_throw<std::invalid_argument>([&]{Dijkstra::trace(g,"missing","A");});
    expect_throw<std::invalid_argument>([&]{Dijkstra::trace(g,"S","missing");});
    expect_throw<std::invalid_argument>([&]{Dijkstra::trace(g,"S","A",static_cast<WeightMetric>(-1));});
    Graph large;
    for(const auto& id:{"S","A","Z"})large.add_node(Node(id,NodeType::DeliveryPoint,0,0));
    large.add_edge(Edge("SA","S","A",std::numeric_limits<double>::max(),0,0));
    large.add_edge(Edge("AZ","A","Z",std::numeric_limits<double>::max(),0,0));
    const auto overflow=Dijkstra::trace(large,"S","Z");
    check(has(overflow,"overflow")&&!overflow.result.reachable,"overflow detour recorded");
}
void immutable() {
    auto g=graph();const auto revision=g.revision();
    const auto t=Dijkstra::trace(g,"S","A");
    check(g.revision()==revision,"trace does not change graph version");
    g.update_edge_traffic("S","A",100,TrafficStatus::Congested);g.remove_node("B");
    check(t.result.road_sequence==std::vector<RoadId>({"SB","BA"}),"trace result independent of graph edits");
}
int main(int argc,char*argv[]){return run_tests(argc,argv,{{"replay",replay},{"metrics",metrics},{"boundaries",boundaries},{"immutable",immutable}});}
