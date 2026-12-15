#include "test_support.hpp"
#include "logistics/simulation/FleetSimulation.h"
using namespace logistics;
Graph graph() {
    Graph g;
    for (const auto& id : {"W", "T", "A", "B"}) {
        g.add_node(Node(id, std::string(id) == "W" ? NodeType::Warehouse : std::string(id) == "T" ? NodeType::TransferStation : NodeType::DeliveryPoint, 0, 0));
    }
    for (const auto& a : {"W", "T", "A", "B"}) for (const auto& b : {"W", "T", "A", "B"}) {
        if (std::string(a) != b) g.add_edge(Edge(std::string(a)+b,a,b,2,2,2));
    }
    return g;
}
FleetSimulation fleet() {
    return FleetSimulation(graph(),{{"V01","W",10},{"V02","W",10}},
        {Order("OLD","W","A",4,TimeWindow{480,800})},480);
}
void layers() {
    auto f=fleet();
    const auto segment=f.vehicle("V01").vehicle().segment();
    const auto rain=f.start_incident("rain",5);
    check_near(f.network().find_edge_by_id("WA")->time(),3);
    const auto accident=f.start_incident("accident",2,"WA");
    check_near(f.network().find_edge_by_id("WA")->time(),9);
    check_near(f.vehicle("V01").vehicle().segment()->duration,segment->duration);
    expect_throw<std::invalid_argument>([&]{f.start_incident("rain",5);});
    f.apply_traffic({{"WA",4,TrafficStatus::Congested}});
    check_near(f.network().find_edge_by_id("WA")->time(),18);
    f.advance(2);
    check_near(f.network().find_edge_by_id("WA")->time(),6);
    check(!f.incidents()[1].active && f.incidents()[1].end_reason=="expired","accident expires");
    check_near(*f.incidents()[1].ended_at,482);
    f.end_incident(rain);
    check_near(f.network().find_edge_by_id("WA")->time(),4);
    check(f.incidents()[0].end_reason=="manual","manual recovery");
    expect_throw<std::invalid_argument>([&]{f.end_incident(accident);});
    expect_throw<std::invalid_argument>([&]{f.start_incident("rain",-1);});
    expect_throw<std::invalid_argument>([&]{f.start_incident("accident",1,"missing");});
}
void steps() {
    std::vector<double> reference;
    for(double step:{.5,1.,10.}){
        auto f=fleet(); f.start_incident("rain",1.25); f.start_incident("accident",1.25,"WA");
        for(int i=0;i<static_cast<int>(10/step);++i)f.advance(step);
        check_near(*f.incidents()[0].ended_at,481.25);
        check_near(*f.incidents()[1].ended_at,481.25);
        check_near(f.network().find_edge_by_id("WA")->time(),2);
        const auto t=*f.vehicle("V01").deliveries()[0].delivered_at;
        if(reference.empty())reference={t};else check_near(t,reference[0]);
    }
}
void cancellation() {
    auto f=fleet();
    auto r=f.insert_order(Order("NEW","T","B",2,TimeWindow{480,800},OrderPriority::Urgent,480));
    check(r.accepted,"new accepted");
    const auto owner=*r.vehicle_id;
    const auto load=f.vehicle(owner).vehicle().current_load();
    std::string reason;
    check(f.cancel_order("NEW",reason),"cancel before pickup");
    check_near(f.vehicle(owner).vehicle().current_load(),load);
    check(f.waiting_pickups("T").empty(),"pickup list clears");
    for(const auto& a:f.vehicle(owner).remaining_actions())check(a.order_id!="NEW","cancelled actions removed");
    check(!f.cancel_order("NEW",reason),"repeat cancellation rejected");
    check(!f.cancel_order("OLD",reason),"preloaded order protected");
    check(!f.cancel_order("missing",reason),"unknown rejected");
    check(!f.insert_order(Order("NEW","T","B",2,TimeWindow{480,800})).accepted,"cancelled ID reserved");
    for(int i=0;i<30&&!f.finished();++i)f.advance(1);
    check(f.finished(),"remaining orders finish");
    for(const auto& d:f.vehicle(owner).deliveries())if(d.order_id=="NEW"){
        check(d.cancelled_at.has_value()&&!d.picked_up_at&&!d.delivered_at,"cancelled never loads or completes");
        check_near(d.penalty_points,0);
    }
    auto picked=fleet();
    auto assigned=picked.insert_order(Order("PICKED","T","B",2,TimeWindow{480,800},OrderPriority::Urgent,480));
    picked.advance(2);
    check(!picked.cancel_order("PICKED",reason),"actual picked cargo protected");
    const auto& records=picked.vehicle(*assigned.vehicle_id).deliveries();
    bool loaded=false;for(const auto& d:records)if(d.order_id=="PICKED")loaded=d.picked_up_at.has_value();
    check(loaded,"test reached actual pickup");
}
void random_layer() {
    auto f=fleet();TrafficOptions o;o.interval_minutes=.5;o.fraction=1;f.enable_traffic(o);
    f.start_incident("rain",1);
    f.advance(1);
    check(!f.incidents()[0].active,"rain expires with random traffic");
    for(const auto& entry:f.network().nodes())for(const auto& edge:f.network().outgoing_edges(entry.first)){
        check_near(edge.time(),f.background_traffic(edge.id()).time);
    }
}
int main(int argc,char*argv[]){return run_tests(argc,argv,{{"layers",layers},{"steps",steps},{"cancellation",cancellation},{"random",random_layer}});}
