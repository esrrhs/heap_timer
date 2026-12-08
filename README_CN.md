# HeapTimer

[<img src="https://img.shields.io/github/license/esrrhs/heap_timer">](https://github.com/esrrhs/heap_timer)
[<img src="https://img.shields.io/github/languages/top/esrrhs/heap_timer">](https://github.com/esrrhs/heap_timer)
[<img src="https://img.shields.io/github/actions/workflow/status/esrrhs/heap_timer/cmake.yml?branch=master">](https://github.com/esrrhs/heap_timer/actions)
[<img src="https://img.shields.io/github/v/release/esrrhs/heap_timer">](https://github.com/esrrhs/heap_timer/releases)

> **仅头文件的 C++ 四叉堆定时器：单调时钟截止时间，增删与到期扫描均为 O(log n)。**

[English](README.md) | [中文说明](README_CN.md)

---

## 简介

**HeapTimer** 是一个无第三方依赖的小型定时器，基于 **四叉最小堆**，灵感来自 [Golang 四叉堆定时器](https://github.com/golang/go/blob/release-branch.go1.3/src/pkg/runtime/time.goc)。

只需包含单个头文件 `heap_timer.h`，无需链接额外库。

## 特性

* **Header-only**：单文件、C++11、零依赖
* **四叉堆**：相对二叉堆层数更少，适合大量定时器
* **单调时钟**：截止时间使用 `std::chrono::steady_clock`（`Add` 的延时以毫秒计）
* **O(log n)**：`Add` / `AddAt` / `Del` / `Update`
* **值语义堆**：定时器节点存放在连续数组中；`timer_map_` 存 `id → 下标`（不再为每个定时器分配 `shared_ptr`）
* **查询 / 清空**：`NextDeadline` / `MsUntilNext` 供事件循环决定休眠，以及 `Clear()`
* **仅可移动**：不可拷贝，**非线程安全**

## 语义说明

* **调用方驱动**：没有回调，也没有内置重复定时器。需要自行轮询 `Update()`；若要重复触发，到期后再 `Add`。可用 `NextDeadline` / `MsUntilNext` 决定事件循环可以睡多久。
* **相同截止时间**：同一 `when` 的定时器会作为一组先于更晚的截止时间触发，但**同组内不保证 FIFO**。
* **定时器 ID**：按实例从 1 递增（`uint64_t`）。`Clear()` **不会**重置计数器，因此同一实例清空后不会复用旧 ID。移动构造/赋值后，不同实例可能出现相同的数字 ID。
* **容量**：堆大小达到 `HEAP_TIMER_MAX_SIZE`（默认 `INT32_MAX`）时，`Add` / `AddAt` 返回 `0`，堆不变。
* **时钟 / 精度**：单调时钟 `steady_clock`；`Add(delay_ms)` 使用整毫秒。

## 算法演示

交互式可视化 **四叉最小堆** 定时器，**点开即可操作**：

**[▶ 在线算法演示](https://esrrhs.github.io/heap_timer/)**

（同源文件也可本地打开 [`docs/heap_timer_demo.html`](docs/heap_timer_demo.html)，单文件、无构建、无外部依赖。）

演示覆盖与 `heap_timer.h` 一致的操作：

- **插入 Insert（Add / AddAt）**：在 `heap_size_` 追加 `TimerNode { when, id }`，在 `timer_map_` 写入 `id → 下标`，再沿父链 `(i−1)/4` **SiftUp**（移动节点时同步更新 map）。
- **触发 Update**：当根节点 `when ≤ now` 时反复弹根（末尾换到下标 0，再 **SiftDown**），从 `timer_map_` 擦除并收集到期 id。
- **删除 Delete（Del）**：经 `timer_map_` 查下标并擦除，末尾填洞后对该下标先 **SiftUp** 再 **SiftDown**（与 C++ 相同）。
- **堆调整 Sift**：`i` 的子节点为 `i×4+1 … i×4+4`；SiftDown 在至多四个孩子中选最小者下沉。
- **逐步 Sift**：勾选 **逐步 Sift** 可逐次播放每一次上浮/下沉交换以及删除时的填洞（▶ 演示一遍 也会使用）。

> 真实代码为仅头文件的 C++（`steady_clock`、`delay_ms`）。演示页用抽象时间单位做教学，并可逐步播放每一次交换。**非线程安全。**

```mermaid
flowchart TB
  R["根 i=0 · 最小 when"]
  C1["i=1"]
  C2["i=2"]
  C3["i=3"]
  C4["i=4"]
  R --> C1
  R --> C2
  R --> C3
  R --> C4
  C1 --> G1["i=5..8"]
  C2 --> G2["i=9..12"]
  note["parent(i)=⌊(i−1)/4⌋"]
```

## 前置依赖

* CMake (>= 3.12)
* C++11 编译器（GCC / Clang / Apple Clang / MinGW / MSVC）

## 编译

```bash
./build.sh
```

或：

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Debug：

```bash
./build.sh Debug
```

产物：

* `heap_timer.h` — 库本体
* `build/bin/heap_timer_test` — 单元测试（默认，也可 `./heap_timer_test test`）/ 可选长时间自测 benchmark
* `build/bin/heap_timer_test_capacity` — 容量上限路径（通过 `HEAP_TIMER_MAX_SIZE` 覆盖）
* `build/bin/heap_timer_bench_compare` — HeapTimer 对比 `std::priority_queue`（可选 WheelTimer）

```bash
./build/bin/heap_timer_test              # 单元测试
./build/bin/heap_timer_test test         # 与默认相同
./build/bin/heap_timer_test_capacity     # 容量满时 Add 返回 0
```

单元测试覆盖冒烟与确定性边界：空堆、相同截止时间、取消/重复取消、`Update` 后新增/取消（无回调）、四叉堆上浮/下沉/删除顺序、移动构造/赋值、`Add(0)`、`NextDeadline` / `MsUntilNext`、`Clear()`。容量溢出单独成二进制，默认上限仍为 `INT32_MAX`。

长时间自测 benchmark（默认 / CI 不跑）：

```bash
./build/bin/heap_timer_test benchmark
```

对比基准（默认单元测试**不会**跑）：

```bash
./build/bin/heap_timer_bench_compare [N=100000] [cancel_count=N/2]
```

仅当 `HEAP_TIMER_WHEEL_TIMER_DIR` 指向含 `wheel_timer.h` 的目录，或本地存在 `../wheel_timer/wheel_timer.h` 时才会编译进 WheelTimer。GitHub CI 没有该兄弟仓库时仍能编译，并完成与 `std::priority_queue` 的对比。

### 对比基准样例

在本机测得（不代表你的机器）：

* 环境：Linux x86_64，8× Intel Xeon（虚拟机），GCC 14.2，`CMAKE_BUILD_TYPE=Release`
* 负载：`N=100000` 插入（混合未来截止时间）；取消 `50000`；触发 `N` 个已到期定时器
* 说明：优先队列的“取消”是懒删除（标记后在弹出时跳过）；HeapTimer/WheelTimer 的 `Del` 立即移除

| 实现 | 插入 | 取消 | 触发 |
|------|-------:|-------:|-----:|
| HeapTimer | 8.51 ms | 2.22 ms | 14.58 ms |
| `std::priority_queue` + 懒删除 | 2.70 ms | 1.69 ms | 11.63 ms |
| WheelTimer（本地兄弟仓） | 4.02 ms | 1.43 ms | 3.82 ms |

此处 WheelTimer 的触发使用 `Add(0)` 立即定时器（ready 列表），与长延时轮转级联的成本不同。

## 用法

```cpp
#include "heap_timer.h"

HeapTimer t;

// 添加两个 1000ms 延时的定时器
auto t1 = t.Add(1000);
auto t2 = t.Add(1000);

// 删除第二个
t.Del(t2);

// 等待 1000ms
std::this_thread::sleep_for(std::chrono::milliseconds(1000));

// 扫描到期：返回已到期的 id（此处为 t1）
auto ret = t.Update();
```

绝对截止时间：

```cpp
auto id = t.AddAt(HeapTimer::Clock::now() + std::chrono::milliseconds(50));
```

下一个到期时间（供事件循环休眠）与清空：

```cpp
HeapTimer::TimePoint when;
int64_t sleep_ms = 0;
if (t.NextDeadline(&when)) {
    // 堆根的绝对截止时间；可能已经 <= now。
}
if (t.MsUntilNext(&sleep_ms)) {
    // 距下一个截止时间的毫秒数；已到期则为 0。空堆返回 false。
    // std::this_thread::sleep_for(std::chrono::milliseconds(sleep_ms));
}

t.Clear();  // 丢弃全部定时器；Size()==0；id 计数继续递增
```

版本宏（供宿主检查 / 打包）：

```cpp
HEAP_TIMER_VERSION_STRING  // 例如 "1.0.0"
```

## 发布

在 `master` 上修改 `heap_timer.h` 中的 `HEAP_TIMER_VERSION_STRING` 并推送后，Release workflow 会打 tag 并发布包含头文件的 GitHub Release。

## 许可证

[MIT License](LICENSE)
