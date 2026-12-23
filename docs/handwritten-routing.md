# 手写数据结构 · 第 2 阶段验收

本阶段以 [第 1 阶段](handwritten-structures.md) 的 `bee187d` 为基线。路网、Dijkstra、最短路缓存和基础路线规划已接入手写结构。原有网页和命令行使用同一套 C++ 实现。

## 用两个查询验收

在项目根目录运行下列命令。已有验收服务时直接打开 [本地页面](http://127.0.0.1:8767/)。

```powershell
python scripts/start_ui.py --build-dir build-structures --port 8767
```

1. 在初始路网暂停仿真，进入「数据结构透视」。检查 W01 的邻接表和矩阵，切换权重，观察同一道路在两处的值是否一致。
2. 打开 Dijkstra 单步演示，起点选 W01，终点选 D08。选择距离，点击「开始 / 重新开始」，再点击「下一步」。观察当前候选出堆、邻边检查、最短值和前驱更新。
3. 切换为耗时，重新开始。下表使用初始配置，不含等待与卸货。若已推进路况，可重置后再试。

| 目标 | 路径 | 距离（公里） | 耗时（分钟） |
| --- | --- | ---: | ---: |
| 距离最短 | W01 → T01 → D03 → D04 → D08 | 8.016 | 16.238 |
| 耗时最短 | W01 → T01 → D12 → T02 → D08 | 8.740 | 14.326 |

## 代码入口

| 模块 | 手写结构与实现要点 |
| --- | --- |
| [Graph](../src/graph/Graph.cpp) | IdIndex 将节点编号映射到顶点数组下标。删除节点时清理入边，把末尾顶点移到空位并更新索引。仅在查看矩阵时分配连续的方阵空间，区分零权边和无边 |
| [EdgeList](../src/graph/EdgeList.cpp) | 每个顶点拥有一条出边单链表，按终点编号插入。寻路时可直接遍历，复制图时独立复制每个链结点 |
| [Dijkstra](../src/planning/Dijkstra.cpp) | 用 [MinHeap](../src/structures/MinHeap.cpp) 取出权重最小的候选。IdIndex 定位标签数组，标签记录最短值和前驱边。严格变短才更新，过期候选跳过。沿前驱回溯后反转 IdList。单步模式另用 SearchEvents 记录真实搜索过程 |
| [ShortestPathCache](../src/planning/ShortestPathCache.cpp) | 用起点长度、起点、终点和权重类型构造键。IdIndex 定位缓存槽，数组下标构成双向循环链表。命中移到最新端，满时复用最久未访问的槽。图版本改变后，下次查询先清空旧结果 |
| [Planner](../src/planning/Planner.cpp) | IdSet 保存待配送点并保证相同权重时按编号选择。IdList 保存路线，StopList 按配送点数量加起终点分配，TimeSeries 按路径节点数分配。调度时按顺序一次扫描停靠点 |

按编号长度有界、哈希查找平均常数时间估算，邻接表占用 O(V + E) 空间，矩阵额外占用 O(V²)。最小堆允许同一节点存在不同权重的候选，一次搜索时间为 O(V + E log(E + 1))，额外空间 O(V + E)。缓存查找与访问顺序调整平均 O(1)，复制一条含 L 个节点的结果需要 O(L)。

## 验证记录

```powershell
cmake -S . -B build-structures -A x64
cmake --build build-structures --config Release
ctest --test-dir build-structures -C Release --output-on-failure
ctest --test-dir build-structures -C Release -R "^(graph|trace|planning|cache|simulation)\." --output-on-failure
```

- Windows / Visual Studio 2019 下，Release 全部 141 项通过，Debug 针对图、单步、规划、缓存和仿真的 44 项通过。新增 [节点补位与链表复制](../tests/graph_tests.cpp)、[缓存键边界与循环链表扩容](../tests/cache_tests.cpp) 三项。
- 与基线比较了 5 组命令行输出，包括双车路况仿真。另在开始及推进到第 1、5、15 分钟时比较 4 份仿真状态、12 次图结构查询和 360 次三种权重下的单步查询。道路展示数组按道路编号对齐，路线和 43,980 条搜索事件按原顺序逐条一致。
- Edge 浏览器通过单步演示和结构透视脚本检查，覆盖实时路况、草稿隔离、不可达、过期候选、任务队列和不同屏宽。

## 范围和兼容性

本阶段改动了 C++ 返回类型，直接调用者应使用 IdList、只读邻接表遍历和新计划类型。网页接口字段保持不变，出边现按终点编号排列。单步演示的候选区按出队顺序展示，堆的实际数组见 MinHeap。

保留字符串、可选值、智能指针等 C++ 基础设施。第 2 阶段结束时，动态订单、车辆任务队列、路况采样、配置读取和网页桥接仍有标准容器或 JSON 库依赖。后续进展见[第 3 阶段验收](handwritten-dispatch.md)。
