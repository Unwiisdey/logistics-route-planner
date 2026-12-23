# C++ API 说明（main）

命名空间 `logistics`，公开头文件位于 `include/logistics/`，核心链接目标 `logistics_core`。接口以实际头文件为准；C++17，无 GUI 类型和 nlohmann/json 类型泄漏到模型。时间为 double 分钟，数量/距离/费用为非负有限 double。

## 模型与网络

| 类型 / 接口 | 行为 |
| --- | --- |
| Node(id, type, x, y, demand=0, time_window=nullopt) | 仓库、配送点、中转站；只读访问器 |
| Edge(id, from, to, distance, time, cost, status=Clear) | 有向边；base_time 保留初始耗时 |
| Graph::add_node / add_edge | 校验后插入；重复或缺失端点抛 invalid_argument |
| Graph::remove_node / remove_edge | 返回是否删除；删点同时清理关联边 |
| Graph::find_node / find_edge / find_edge_by_id | 找不到返回 nullptr，返回对象只读 |
| Graph::outgoing_edges / nodes | 只读容器；未知出边起点抛 out_of_range |
| Graph::update_edge_traffic(from,to,time,status) | 修改边权和状态，保持 base_time；仅改图，不自动推进仿真 |
| Graph::revision() | const shared_ptr 版本令牌；查询缓存用，调用者不修改 |
| adjacency_matrix(metric) / print_adjacency_* | 排序输出；无边为 nullopt / INF，允许零权边 |
| ConfigLoader::load_network(path, check_size=false) | 返回独立 Graph；read_network 从输入流读取（见头文件） |
| OrderConfigLoader::load(path) / read(stream) | 返回初始与按发布时间排序的动态订单 |

图发生修改后重新获取指针和引用，不跨修改保存。Graph 可复制；未改副本共享版本标识，但各自拥有网络数据，任何修改都会分离版本。核心对象不是并发写入安全的；应在同一仿真线程串行处理事件。

## 最短路、缓存、规划

```cpp
#include "logistics/config/ConfigLoader.h"
#include "logistics/planning/ShortestPathCache.h"

auto graph = logistics::ConfigLoader::load_network("config/network.json");
logistics::ShortestPathCache cache(256);
auto path = cache.query(graph, "W01", "D03", logistics::WeightMetric::Time);
if (path.reachable) {
    // path.node_sequence / road_sequence / total_travel_minutes
}
auto again = cache.query(graph, "W01", "D03", logistics::WeightMetric::Time);
auto hits = cache.stats().hits;
```

- `Dijkstra::single_source(graph, source, metric)` 返回 ShortestPaths 快照；`distance_to(target)` 为 optional，`path_to(target)` 返回 PathResult。缺失节点/非法权重类型抛 invalid_argument，不可达不抛异常。
- `Dijkstra::shortest_path(graph, source, target, metric)` 在目标确定后停止；默认 Distance，支持 Time/Cost。结果累计三项实际边权。
- `ShortestPathCache::query` 与最短路结果一致，按图版本自动失效；`size/capacity/stats` 可读，`clear()` 清空条目并重置统计。容量 0 禁用，不可达也可缓存。无外部图指针生命周期依赖。
- `Planner::plan(graph, PlanningRequest)` 返回 RoutePlan；检查 `status == PlanStatus::Feasible` 后才能执行/导出。字段包括仓库、可选起点、配送子集、出发时刻、容量、distance/cost 策略。失败结果不含冒充可执行行程的探索前缀。
- `Planner::schedule(graph, route, unload_minutes)` 返回逐节点到达/出发、总等待/卸货；验证路线与图是否一致。
- `DynamicOrder::initial(graph, context, cache=nullptr)`：初始已装货订单的启发式规划。
- `DynamicOrder::insert(graph, context, order, cache=nullptr)`：保留已有动作相对顺序，枚举取送插入。无 cache 时本次调用内自动复用缓存。
- `DynamicOrder::evaluate(graph, context, actions, cache=nullptr)`：先按距离/成本规划；因窗口失败时，对同一动作序列以 Time 重试。所有取货、载重、窗口及返仓检查仍执行；成功兜底时 OrderRoute::time_fallback=true。未提供缓存时直接查最短路。
- `DynamicOrder::urgent(id, warehouse, destination, quantity, received_at, deadline_after=60)`：创建紧急订单。
- `Replanner::repair(graph, context, remaining, triggers, cache=nullptr)`：仅重搜受影响的动作区间；返回 OrderRoute、searched_legs 和预测迟到订单。searched_legs 为受影响区间请求数，使用缓存时不一定等于实际 Dijkstra 次数。

`InsertionResult` 必须先检查 accepted；reason 说明可行或拒绝原因，route 只在成功时使用。`OrderPlanningContext` 含衔接节点/时刻、返仓点、容量/实际货物、已装订单集合、剩余订单和动作序列。手工构造时务必保持一致；常规业务优先使用 Simulation 生成上下文。

## 仿真与路况

```cpp
#include "logistics/config/OrderConfigLoader.h"
#include "logistics/simulation/Simulation.h"

auto scenario = logistics::OrderConfigLoader::load("config/orders.json");
logistics::SimulationOptions options;
options.capacity_kg = 100;
options.path_cache_capacity = 256;
logistics::Simulation sim(graph, "W01", scenario.initial_orders, 480, options);
sim.enable_traffic();
// 本例仅执行 initial_orders；动态请求必须由调用者在 release_time 到达时逐个 insert_order。
while (!sim.finished()) { sim.advance(); }
sim.export_csv("exports/api");
```

| 接口 | 契约 |
| --- | --- |
| Simulation(Graph, RoutePlan, options) | 执行节点任务的既定路线，允许记录迟到；初始从仓库出发 |
| Simulation(Graph, warehouse, orders, start, options, strategy=ShortestDistance) | 严格初始规划；容量/窗口失败抛异常 |
| advance() / advance(minutes) | 正值推进，内部精确处理阶段和路况；完成后不推进 |
| wait_until(time) | 仅完成且空闲时等待，路况时钟继续运行 |
| preview_order(order) | 只读试算，不改变任务、事件、载荷或路径；使用临时缓存 |
| insert_order(order) | 要求已发布、ID 未用过；可拒绝；成功后在当前边/服务结束处切换 |
| enable_traffic(options={}) | 从当前时间起按 interval 安排随机路况 |
| apply_traffic(vector<TrafficUpdate>) | 当前时刻注入确定性事件，先整批校验，自动局部修复 |
| clock / vehicle / network | 只读运行状态；外部不能直接改内部车辆或图 |
| snapshot / history / events | 位置、状态、路线/路况版本、下一订单到达和返仓预测 |
| deliveries / insertions / route_revisions / replanning_records | 实际结果及规划审计记录 |
| path_cache_stats | 命中、未命中、失效、淘汰统计 |
| write_log(stream) / export_csv(path) | 输出日志、参数、模型和运行数据；I/O 错误抛异常 |

`SimulationOptions` 默认 step=5、unload=2、late_penalty_per_minute=1（迟到分钟向上取整）、vehicle_id=V01、capacity=1000、cache capacity=256。`TrafficOptions` 默认 interval_minutes=0.5、fraction=0.1、倍率范围 [1.2,2.0]、seed=42。TrafficUpdate 含 road_id、更新后的绝对耗时和 Clear/Congested；不是增加量。当前阶段不接受运行中 Closed 事件。

`TimeWindow::late_penalty(service_start, points_per_minute)` 依据窗口计算迟到分钟，向上取整后乘费率；未迟到或费率为 0 时计 0。它取代原 fixed_penalty 接口，SimulationOptions 的费率字段为 late_penalty_per_minute。计算及累计溢出会报错，实际完成前不会写入无穷分值。窗口与整分钟边界沿用 1e-9 分钟数值容差，不构成业务宽限。

新版 simulation_options.csv 使用 late_penalty_per_minute 和 penalty_rounding=ceil，取代旧 fixed_late_penalty 字段。旧 CSV 和 v1.0.0 发布说明仍表示历史固定规则；新运行的处罚以服务开始时的迟到时长计算，并在完成时只记一次。

`TrafficSimulator::sample(graph)` 不修改图；`validate` 校验整批，`apply` 更新指定边并返回前后变化；`significant_increase` 使用含 20% 的阈值。直接调用 Graph/TrafficSimulator 不会替你更新 Simulation，应使用 sim.apply_traffic。

## 导出与错误

`Visualizer::export_csv(graph, plan, directory)` 验证完整静态计划；`export_network_csv` 只导出节点/道路。动态仿真使用 Simulation::export_csv，由其保存版本历史与缓存统计。CSV UTF-8，正确转义引号/逗号，数值使用独立于 locale 的小数点。

输入不合法通常为 invalid_argument；未知出边起点/待更新边为 out_of_range；累计数值溢出为 overflow_error；I/O、无法完成修复等为 runtime_error。业务性拒单使用 accepted=false；图不可达用 reachable=false；调用者不得把它们当作成功路线使用。完整示例见 CLI 与 tests/integration_tests.cpp。

## 双车调度接口

头文件 logistics/simulation/FleetSimulation.h。FleetVehicleSpec 包含 id、warehouse、capacity_kg；ID 仅允许 ASCII 字母、数字、下划线和连字符，保证导出子目录安全。API 可为两车指定不同仓库与容量；CLI 提供同仓库、同容量的两车入口。

- FleetSimulation(Graph, vector<FleetVehicleSpec>, initial_orders, start=480, options={}, strategy=ShortestDistance)：按紧急程度、截止时间和 ID 逐单分配。归属 map<OrderId,string> 对已接受订单长期保留；初始无法分配的业务拒单写入 assignments，不默默丢单。非法车辆配置、重复初始订单 ID、尚未发布的初始单抛异常。
- insert_order(order)：先 preview_order 试算所有车辆，只对选中者正式 insert_order；返回 FleetAssignment，含 time/order_id/vehicle_id/accepted/reason/path。拒绝时无车归属，各车状态不变。紧急单先比较该单 service_start，再比较新增距离/成本，最后车辆 ID；普通单先新增距离/成本，再返仓时刻和 ID。
- advance() / advance(minutes)：统一事件循环推进同一 SimClock。处理所有车辆阶段结束与单一路况计时；即使全车空闲也可推进，方便未来发布。非正数/非有限步长拒绝，不能为各车分别调用 advance。
- enable_traffic / apply_traffic：统一采样或注入一批事件，候选图上预检两车修复后发布同一共享版本；仅受影响区间搜索。每车保留独立缓存、事件和路线版本。
- clock / network / vehicle(id) / vehicle_specs / ownership / assignments：只读查询。不存在车辆抛 invalid_argument。两车 network()/clock() 引用指向同一对象。
- finished()：所有车辆均完成；write_log 汇总与逐车日志；export_csv(path) 写 assignments.csv 与每车 ID 子目录的原仿真 CSV。车辆完成后，在共同时间线上其 snapshot.time 仍是当前时间，实际返仓时间看 Simulation::completed_at()，返仓预测和完成日志保留该时刻。根目录 traffic_options.csv 保存共享路况源参数；各车的 random_enabled=0 表示自身不采样。

Simulation 不可复制、可移动，避免意外复制活动仿真时共享可变状态。单车公开构造函数仍创建独立网络和时钟，只有 FleetSimulation 内部构造才注入共享对象。

## 指定中转站取货（2026-10-25）

Order::pickup_node_id() 为规范取货地点访问器，允许仓库或中转站；warehouse_id() 作为旧接口别名保留，不再表示车辆返仓点。DeliveryRecord 同时输出 pickup_node_id 与兼容 warehouse_id，两者内容一致；deliveries.csv 在末列追加 pickup_node_id，原 warehouse_id 列仍是取货点别名。

Simulation::waiting_pickups(node_id)、FleetSimulation::waiting_pickups(node_id) 返回已接且未取的订单 ID；普通配送点或未知节点抛 invalid_argument。清单从订单记录计算，预览/拒绝不增加货物，实际执行 Pickup 后移除。

OrderConfigLoader 允许 pickup_node_id 或旧 warehouse_id，恰好提供一个；初始订单仍从出发仓库预装，动态单可在中转站备货。home warehouse / OrderPlanningContext::warehouse 始终是返仓仓库。

UI API 接受 pickup_node_id，兼容旧 warehouse 请求参数，二者同时出现拒绝；状态 pickup_points 包含中转站的 node_id 和 waiting_orders。订单状态返回规范 pickup_node_id 及旧别名。取货仍为瞬时动作，不引入装货服务时长。

## 正式双车 UI 协议（ui_version=2）

默认桥接进程持有 FleetSimulation，V01/V02 从 W01 出发、每车 40 kg。GET /api/state 返回 app=logistics-route-planner、ui_version=2、demo=false、engine、time、finished、nodes、edges、vehicles、orders、events、traffic_version、pickup_points、penalty_rule、latest_insertion。此为原单车 UI 协议的升级：原顶层 frame/segment/task_path 改为共享 time 及 vehicles 中各车状态；CLI 和 C++ 单车接口不变。

vehicles 含 id/capacity/load/status、节点或边位置、当前 segment 的 total/remaining/arrival、下一单与返仓 ETA、completed_at、完成/超时/处罚、future_nodes/future_roads、traversals、tasks/current_task、replan、revision。任务源自 Simulation::remaining_actions()，返回未完成动作，当前卸货/等待动作保持首位；路线取送顺序与站点来源以核心状态为准。

POST /api/command 接受 state/reset/advance/insert/traffic。advance.minutes 为 (0,10] 的有限分钟；所有车只推进共享时钟一次，空闲车仍可等未来订单。insert.order 使用 pickup_node_id（兼容旧 warehouse，不能同时提供）、destination、quantity、earliest/latest、priority、可选 id（最多 40 字节）；留空生成不与已用 ID 冲突的 MANUALn。成功响应 insertion 含 accepted/id/vehicle_id/reason/path；业务拒单 ok=true 且 accepted=false，非法输入 ok=false。

traffic.road_id 将道路当前耗时乘 1.8；可选 minutes 直接指定绝对耗时（核心校验有限非负）。只在当前已验证的本机来源下接受 HTTP 请求，仍保留 Host/Origin 与 8192 字节上限。latest_insertion 保存最近一次已接受的插入前后路径，刷新页面可继续查看；拒单不覆盖它。reset 清除本轮订单与比较记录，保留初始配置。

## 设置与任务顺序优化扩展

DynamicOrder::improve(graph, context, seed, cache=nullptr, urgent_focus={})：对可行种子尝试至多 3 轮、累计 256 次动作移动，逐候选完整检查约束，返回不劣于种子的目标值；有 urgent_focus 时该单服务开始时间优先。失败种子原样返回，不承诺全局最优。initial/insert 自动使用，旧静态 Planner 保持原算法。

HTTP 新增 configure，参数 settings 为对象，可部分更新：capacity_v01、capacity_v02、start_time（连续分钟，当天 0～1439）、strategy（distance/cost）、traffic_enabled（布尔）、traffic_interval_seconds、traffic_fraction_percent、seed。字段范围见 UI 手册；未知字段和非法类型拒绝。先完整创建、分配、校验候选车队再替换，失败时车队、订单、时钟和已应用设置均不变。成功后清除本轮手动订单与比较记录；reset 沿用已应用设置。state.settings 返回权威参数，页面草稿不影响执行。

## 地图编辑接口

network 返回当前启动基准图 network（schema_version/nodes/edges），包含 demand/time_window，使用基准耗时，不把运行中随机路况存为配置。network_check/network_apply 接收 network 对象，复用 ConfigLoader，并检查 W01 往返可达、初始订单约束和当前设置。check 不改状态，apply 先完整校验候选车队再发布，失败不改状态，成功清除本轮手动订单并重启。返回 network_valid 与 network。

网络命令 JSON 请求上限 512 KiB，其他命令保持 8192 字节上限。本机 Host/Origin 校验不变。编辑图最多 300 节点/2000 道路，坐标绝对值不超过 10000，编号长度不超过 40 字节。不写入原配置文件或任意服务器路径。

## 数据结构透视接口

inspect 接收 metric（distance/time/cost，默认 distance），可附 network 草稿。没有 network 时查询 FleetSimulation 当前共享图。返回标准实时 state 与 inspection，其中 source 为 live/draft，node_ids 排序，adjacency 按起点分组、出边按终点排序，matrix 按 node_ids 行列排列。矩阵直接调用 Graph::adjacency_matrix，无直接边 null，对角线 0，关闭边保留存储权重。图行与矩阵只读，不更新图版本、路况或缓存。

草稿复用结构和大小校验，允许尚未连通的中间草稿，无需存在 W01。不会执行接单或发布草稿。队列沿用 state.vehicles[].tasks，仍来自当前已应用车队。inspect 允许至多 512 KiB 请求，其他既有上限与来源校验不变。

## 突发事件与取消接口

FleetSimulation::start_incident(kind,duration,road={},multiplier=0) 返回 EV 编号。kind 为 rain/accident，duration 为正且不超过 1440 分钟，默认倍率为 1.5/3，显式倍率允许 [1.2,5]。rain 不接受道路，accident 必须指定非关闭道路。同一范围的相同活动事件拒绝重复，单轮最多 1000 条事件。end_incident(id) 仅解除活动事件，incidents() 只读查询，包含 start/end、multiplier、active、ended_at、end_reason。background_traffic(id) 查询未叠加事件的当前路况。

FleetSimulation::apply_traffic 的参数是绝对背景耗时，内部叠加活动事件并调用原局部修复；随机源针对背景图采样。advance 将事件终止纳入事件循环，同刻先到期解除，再随机更新，再处理到达/出发。当前道路耗时保持锁定。incidents.csv 导出事件历史。

Simulation/FleetSimulation::cancel_order(id,reason) 返回 bool，仅取消尚未取货的已接受订单。DeliveryRecord 增加 cancelled_at，不删除历史数组或重排索引，归属与 ID 仍保留。当前道路/服务锁定后，按原剩余任务顺序用耗时 Dijkstra 重新连接，允许已有窗口风险，取消失败不改变任务/载荷。

HTTP 新增 incident_start（kind/duration，可选 road_id/multiplier）、incident_end（id）、cancel_order（id）。state.incidents 返回事件记录，orders[].cancelled 为取消时刻或 null。取消响应 cancellation 含 accepted/reason。车辆 total_orders 排除已取消记录。手动 traffic 的默认 1.8 倍作用于背景耗时。普通 HTTP 请求上限与来源检查不变。

## 客户端接口

GET /api/customer/state 或 client_state 返回当前 run_id/time、运行节点/道路、source=customer 的订单及其在途分配车辆简要位置。车辆仅有 id/x/y/status/from_id/to_id/node_id，不返回任务列表。订单完成/取消后不再返回其车辆的后续任务位置。此为本地模拟角色的数据视图，无账号认证或真实租户隔离。

client_insert 接收 order，字段为 pickup_node_id（兼容 warehouse）、destination、quantity、priority、deadline_after。deadline_after 为正且不超过 1440 分钟，窗口起点为核心收到请求的当前模拟时间，终点为起点加期限。编号自动生成 CLIENTn，不接受指定 id。返回既有 insertion 结果，失败保留 customer 来源的拒单记录。client_cancel(id) 仅允许本轮客户端已接订单，再复用核心未取货取消规则。

新增 accepted orders[].source/submitted_at/estimated_service，source 为 customer/dispatch，客户提交时间由核心记录。Simulation::estimated_service(id) 查询当前有效计划中的预计服务开始时刻，优先待激活路径，对等待/卸货锁定服务使用实际阶段时刻，已完成或取消返回 null。未知 ID 与内部 order_index 查询一样抛出异常。

run_id 每次成功重新开始递增，失败检查不递增，来源表随新一轮清除。当前客户 ID 仅在本轮唯一。客户端及调度端自动轮询为只读查询，不改变时钟。普通请求上限 8192 字节，网络校验/应用、inspect 及下述 dijkstra_trace 允许 512 KiB；事件/取消命令不在大请求白名单中。

## Dijkstra 过程记录

`Dijkstra::trace(graph,source,target,metric=Distance)` 返回 `DijkstraTrace`，含 `vector<DijkstraEvent> events` 和 `PathResult result`。与普通点对点查询调用同一 search，仍按权重和节点 ID 确定队列顺序，出边按终点排序，目标确定后提前结束。只有 trace 调用保存事件，不复制每步堆或距离表。

事件字段为 kind、node、from、road、value、previous；后两项为 optional<double>。initialize 初始化起点；pop 取出实际最小候选；skip 跳过过期候选；settle 确定最短值；check 检查边；relax 严格改进并入堆；keep 保持原值；overflow 跳过超出数值范围的累计权重；finish / unreachable 结束。check/relax/keep 的 node 是边终点，from 是起点，value 为候选累计值，previous 为更新前最短值。空值为 null，不传 JSON Infinity。

HTTP `dijkstra_trace` 接收 source、target、metric（distance/time/cost，默认 distance），可附 network 草稿。返回 `{ok:true,trace:{source,target,metric,source_kind,snapshot_time,nodes,edges,events,result}}`，不返回／修改完整车队状态。snapshot_time 为捕获时的模拟分钟；nodes 按 C++ 字符串顺序排列，前端同值候选按此顺序排列。result 含 reachable、nodes、roads、distance、time、cost。

草稿复用配置校验，允许断开和无 W01；演示额外限制 80 节点／400 道路，请求允许 512 KiB，其他命令上限及来源规则不变。关闭边保留在快照中但不搜索。未到达的最短值在前端显示 ∞，不是永久不可达结论；目标提前确定时，其他未确定值可能仍为暂定值。trace 和 UI 播放不更新图版本、缓存、订单、车辆或时钟；重新请求才读取新路况。
