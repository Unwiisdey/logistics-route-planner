# 手写数据结构 · 第 4 阶段验收

以[第三阶段](handwritten-dispatch.md)的 `e5c8760` 为基线。本阶段替换网页桥接层的 JSON 依赖、订单索引和事件排序，保留双车操作流程。主分支保留原版。

## 在页面上检查

在项目根目录运行 `python scripts/start_ui.py --build-dir build-bridge --port 8769`。已有验收服务时直接打开[调度台](http://127.0.0.1:8769/)和[客户页](http://127.0.0.1:8769/customer.html)。平时用 Start-UI.cmd 启动仍默认使用 8765 端口。

| 操作 | 预期结果 |
| --- | --- |
| 08:00 暂停，客户页选择 T02 取货、D18 送达、5 kg、60 分钟内送达 | 默认设置下由 V02 接单，调度台能看到新订单和车辆。客户页只列客户来源订单，显示承运车位置 |
| 取货前从客户页撤单 | 调度台对应的取货、送货动作一起消失。没有其他在途客户单时，客户页停止跟踪车辆 |
| 地图编辑器增加一个中转站，只连接 W01 到新站的单向道路，点击「检查地图」 | 提示无法往返。补上从新站回 W01 的道路再校验应通过。只校验草稿不会替换正在运行的地图 |
| 回到初始地图，在数据结构透视中演示 W01 到 D08 的最短路 | 单步观察候选出堆、最短值和前驱变化。距离、耗时结果可与[第二阶段对照表](handwritten-routing.md)比对 |

## 数据怎样进入页面

| 位置 | 结构和作用 |
| --- | --- |
| [ConfigJson.cpp](../src/config/ConfigJson.cpp) 和 [ConfigLoader.cpp](../src/config/ConfigLoader.cpp) | 网页命令与配置共用递归下降解析器。对象和数组的子项组成兄弟链表。地图草稿直接生成 Graph，省去再次编码与解析 |
| [BridgeSupport.cpp](../ui/BridgeSupport.cpp) 的 check_round_trips | 用 IdIndex 取得顶点下标，IdList 依次存放待访问节点，队首下标逐步前移。从 W01 在原图和反向图各做一次广度优先搜索，跳过关闭道路。第一次检查能否出发到达各点，第二次检查各点能否返仓。按哈希查找平均常数时间估算，时间与额外空间均为 O(V + E) |
| [bridge.cpp](../ui/bridge.cpp) 的 FleetSession | 用 IdIndex 将客户订单编号映射到分配记录下标。客户页只读取客户单及相关车辆位置，调度台读取完整任务。两个页面共用同一次仿真，客户页不区分登录用户 |
| [BridgeSupport.cpp](../ui/BridgeSupport.cpp) 的 RecentEvents | 在最多 240 项的数组中二分查找插入位置，按时间从新到旧排列。同一时刻按原有收集顺序显示。满时舍弃靠后的项，仿真核心的历史记录不受影响 |
| [Json.cpp](../ui/Json.cpp) | 编码响应对象、数组、字符串、数值、布尔值和空值。中文与控制字符能往返传输，非有限数值会被拒绝 |

## 验证记录

Windows、Visual Studio 2019 和 C++17 环境下，Release 全部 147 项、Debug 专项 119 项通过。新增的[桥接测试](../tests/test_ui_bridge.py)和 [HTTP 测试](../tests/test_ui_http.py)覆盖转义与非法输入恢复、重复字段、单向断路、客户订单范围和近期事件排序。它们计入原有的 CTest 测试组。

与第三阶段逐字节比较 24 组命令行输出，逐条解析比较 64 份网页桥接响应（含客户下单、地图检查、结构透视及三种权重的单步演示），结果一致。另通过 23 项 Python 数据测试、端到端命令行演示以及 Edge 下的双车、中转站、客户下单、突发事件、地图编辑、Dijkstra 单步和数据结构透视 7 组交互检查。

```powershell
cmake -S . -B build-bridge
cmake --build build-bridge --config Release
ctest --test-dir build-bridge -C Release --output-on-failure
python -m unittest discover -s tests -p "test_plot*.py"
```

## 课程要求的适用范围

本分支的 C++ 核心与网页桥接层均使用手写数据结构、排序、查找与 JSON 读写，没有自行声明类模板或函数模板。[旧版 JSON 单头文件及许可证](../third_party/README.md)仅用于保存历史来源，未接入构建。仍使用标准字符串、智能指针、可选值、初始化列表、数值转换和文件流，其中包含标准库模板。测试代码、Python HTTP 服务及浏览器脚本继续使用各自的标准库。若课程按字面禁止任何标准库模板实例，本分支仍需另行调整。
