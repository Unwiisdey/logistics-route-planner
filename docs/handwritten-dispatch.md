# 手写数据结构 · 第 3 阶段验收

基线为[第 2 阶段](handwritten-routing.md)的 `d9a97f4`。本次在原有双车调度界面下替换订单、车辆、路况和配置的底层实现，保留网页接口字段与配置格式。

## 验收操作

在仓库根目录运行下列命令，或直接打开已启动的[本机验收页](http://127.0.0.1:8768/)。

```powershell
python scripts/start_ui.py --build-dir build-dispatch --port 8768
```

1. 在默认设置下从 08:00 开始，保持暂停。新增紧急订单 `HUB-DEMO`，从 T02 取货，送到 D18，货量 5 kg，时间窗口 08:00 至 12:00。
2. 提交后检查 V02 的任务队列。取货动作应排在对应的送货动作前面，T02 待取数量为 1。
3. 推进 1 分钟，开启持续 5 分钟的降雨。在实际取货前点击「取消订单」。T02 的待取数应归零，队列中该订单的取货、送货两项都应消失。正在行驶的路段继续走完。
4. 重置后重复第一步，这次保持默认路况模拟，让车辆完成配送。在本机默认种子 42、距离优先、两车容量各 40 kg 的测试中，V02 约在 08:09 取货、08:13 到达、08:15 完成卸货，处罚为 0。时间取整到最接近的分钟。

## 代码导读

| 功能 | 数据结构和操作 |
| --- | --- |
| [订单顺序表](../src/model/OrderList.cpp) | 自底向上归并排序。初始分配按紧急程度、截止时间、编号比较。动态订单按发布时间排序，时刻相同保留文件顺序 |
| [候选动作与停靠点](../src/planning/OrderSequence.cpp) | 复制候选顺序表，移动元素完成插入和局部调整。撤单时保留其他动作的相对顺序 |
| [动态插单](../src/planning/DynamicOrder.cpp)与[局部重规划](../src/planning/Replanner.cpp) | IdIndex 定位订单，IdSet 记录已装货、已送达和触发重算的道路。受影响的行程段按时间重新寻路 |
| [任务执行](../src/simulation/Simulation.cpp) | 车辆各自维护 [TaskDeque](../src/structures/TaskDeque.cpp)。队首含路径下标与取送动作，同一节点重复经过时也能区分服务时机。[新路线生效](../src/simulation/SimulationOrders.cpp)时按新顺序装入队列 |
| [双车调度](../src/simulation/FleetSimulation.cpp) | 车辆数组共享路网和时钟。[Ownership](../src/simulation/FleetRecords.cpp) 用哈希索引和编号表保存订单归属。两车都成功试算后才发布新路况。撤单或签收后仍保留原归属 |
| [路况采样](../src/traffic/TrafficSimulator.cpp) | [按道路编号堆排序](../src/graph/Graph.cpp)，过滤封路和零耗时道路，以 MT19937 生成可复现的随机数，再用 Fisher–Yates 洗牌无放回抽样 |
| [配置解析](../src/config/ConfigJson.cpp) | 递归下降解析对象和数组，用兄弟链表存储子项，哈希表检查重复字段。校验 UTF-8、Unicode 转义、数字与尾部内容，配置嵌套深度上限为 16 |
| [仿真记录](../src/simulation/SimulationRecords.cpp) | 配送记录、状态快照、事件、插单与路线版本分别保存在具体类型的动态数组中，容量不足时扩容 |

归并排序时间为 O(n log n)，一次动作插入、移动或删除最坏为 O(n)。环形队列两端操作均摊 O(1)，按订单编号查找平均 O(1)。这些是单项操作的复杂度，完整插单还需枚举位置并校验候选路线。

## 测试与边界

```powershell
cmake -S . -B build-dispatch -A x64
cmake --build build-dispatch --config Release
ctest --test-dir build-dispatch -C Release --output-on-failure
.\build-dispatch\tests\Release\dispatch_tests.exe
```

- 本机 Visual Studio 2019 下，Release 全部 147 项和 Debug 专项 76 项通过。[新增 6 项测试](../tests/dispatch_tests.cpp)覆盖中文与转义、非法 JSON、257 单稳定排序、动作增删与移动、200 轮采样、双车重规划后撤单。
- 与基线逐字节比较 24 组命令行输出。组合包括两份订单文件、距离与成本、单车与双车、种子 0／42／150。单车容量设为 100 kg，双车各 40 kg。另对照 48 份网页桥接响应，覆盖插单、降雨、撤单、重置和送达。
- 23 项 Python 数据测试通过，端到端演示完成。Edge 的双车、中转站、客户下单、突发事件、地图编辑、Dijkstra 单步、数据结构透视 7 组交互检查通过。

`src/` 和 `include/logistics/` 内的核心程序不再直接使用 STL 容器、现成排序和查找算法或第三方 JSON 库。C++ 调用者需要使用 OrderList、ActionList、VehicleSpecs、TrafficUpdates 等具体类型。按选定方案保留标准字符串、智能指针、可选值、初始化列表、数值转换和文件流等基础设施。第三阶段结束时，网页桥接层仍使用标准容器与 nlohmann/json。替换情况及保留的基础设施见[第四阶段验收](handwritten-bridge.md)。
