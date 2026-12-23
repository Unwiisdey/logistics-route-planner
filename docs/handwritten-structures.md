# 手写数据结构 · 第 1 阶段验收

基线为 main 的 `9bd7db1`。第 1 阶段以独立静态库 `logistics_structures` 和独立测试程序交付，当时尚未接入业务代码。图和路径规划的后续接入情况见[第 2 阶段验收](handwritten-routing.md)。

## 检查入口

在项目根目录执行以下命令。已有本地构建时可直接运行最后一行。

```powershell
cmake -S . -B build-structures -A x64
cmake --build build-structures --config Release --target structures_tests
.\build-structures\tests\Release\structures_tests.exe
```

程序逐行输出 8 个 PASS。可以在命令后加 `heap_order` 或 `ring` 单独检查一项。源码在 [structures_tests.cpp](../tests/structures_tests.cpp)，测试程序只链接新库。测试代码构造以下数据，便于在调试器中跟踪关键步骤。

| 案例 | 操作与预期 |
| --- | --- |
| list | 在满表中插入表内已有编号，扩容后保持原顺序。再追加 1024 个编号，核对各位置 |
| collisions | A、E、I 在首批 4 个桶中发生冲突。删除链中间的 E，仍能查到 A 和 I |
| rehash | 插入 2000 个编号，反复扩容后删除偶数项，核对全部映射 |
| sorted_ids | 乱序插入、重复插入、删除首尾和中间项，检查有序性和唯一性 |
| heap_order | 候选依次出堆为 S(0)、A(2)、A(2)、B(2)、A(10)。另用 257 个候选逐次对照线性查找结果 |
| ring | 先让队列绕回，再从队首插入并扩容。检查 512 个取送任务的顺序、路径下标和操作类型 |
| ownership | 验证副本互不影响、移动后可以重新使用，并用长编号检查字符串的存储所有权 |
| boundaries | 越界访问、空堆和空队列操作、非有限权重均被拒绝。空哈希表可以安全查询 |

## 五种结构

所有公开头文件位于 [include/logistics/structures](../include/logistics/structures)，命名空间为 `logistics::structures`。各结构使用具体类型，未定义类模板或函数模板，未用 STL 容器或现成排序、查找、堆算法实现存储和操作。按第二种方案保留了基础标准设施，包括字符串、移动语义、异常和数值检查。原业务代码仍有 STL 和 JSON 库依赖。

| 源码 | 存储与操作 | 时间复杂度 |
| --- | --- | --- |
| [IdList](../src/structures/IdList.cpp) | 编号顺序表，动态数组满时扩容，插入和删除要移动后续元素 | 访问 O(1)，尾插均摊 O(1)，中间增删 O(n) |
| [IdIndex](../src/structures/IdIndex.cpp) | 编号到下标的哈希表，冲突时用单链表，超过 75% 负载前扩容并重排链结点 | 查找平均 O(1)，最坏 O(n) |
| [IdSet](../src/structures/IdSet.cpp) | 复用 IdList，二分确定插入位置，按字符串顺序去重 | 查询 O(log n)，增删 O(n) |
| [MinHeap](../src/structures/MinHeap.cpp) | 数组存储完全二叉树，插入时上浮，删除堆顶后下沉。权重相同时按节点编号比较 | 取顶 O(1)，入堆均摊 O(log n)，出堆 O(log n) |
| [TaskDeque](../src/structures/TaskDeque.cpp) | 环形数组存储路径下标和取送动作，用队首下标与元素个数判断逻辑位置 | 两端操作均摊 O(1)，扩容 O(n) |

复杂度按编号长度有界估算。顺序表专门保存编号，哈希表专门保存编号到下标的映射。道路对象、订单记录等需要在接入相关模块时确定存储布局。最小堆保留重复值，由后续搜索逻辑判断过期候选。取送动作定义已从 DynamicOrder.h 原样提取至 [OrderAction.h](../include/logistics/model/OrderAction.h)，队列与原程序共用该定义。

## 资源管理与验证

数组和链结点由各自的类负责释放。复制时重新构造独立存储，移动后原对象为空。修改容器后应重新获取元素引用。哈希表查找失败返回空指针，下标 0 是合法值。重复插入不覆盖原值，更新使用 update。

Windows / Visual Studio 2019 的 Release 完整检查通过 138 项，含 8 项新增测试。MSVC Debug 模式额外在每个新测试前后检查调试堆，8 项均通过。该检查覆盖已执行场景中的堆完整性和分配差异。本机 AddressSanitizer 未能初始化，未计入通过结果。

```powershell
cmake --build build-structures --config Debug --target structures_tests
ctest --test-dir build-structures -C Debug -R "^structures\." --output-on-failure
```
