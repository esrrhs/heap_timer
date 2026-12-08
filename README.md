# HeapTimer

[<img src="https://img.shields.io/github/license/esrrhs/heap_timer">](https://github.com/esrrhs/heap_timer)
[<img src="https://img.shields.io/github/languages/top/esrrhs/heap_timer">](https://github.com/esrrhs/heap_timer)
[<img src="https://img.shields.io/github/actions/workflow/status/esrrhs/heap_timer/cmake.yml?branch=master">](https://github.com/esrrhs/heap_timer/actions)
[<img src="https://img.shields.io/github/v/release/esrrhs/heap_timer">](https://github.com/esrrhs/heap_timer/releases)

> **Header-only C++ 4-ary heap timer with monotonic deadlines and O(log n) add/delete/update.**

[English](README.md) | [Chinese](README_CN.md)

---

## Overview

**HeapTimer** is a small, dependency-free timer wheel alternative based on a **4-ary min-heap**, inspired by the [Golang 4-ary heap timer](https://github.com/golang/go/blob/release-branch.go1.3/src/pkg/runtime/time.goc).

Drop in a single header (`heap_timer.h`). No libraries to link.

## Features

* **Header-only**: one file, C++11, no third-party deps
* **4-ary heap**: fewer tree levels than a binary heap for large timer sets
* **Monotonic clock**: deadlines use `std::chrono::steady_clock` (millisecond delays via `Add`)
* **O(log n) ops**: `Add` / `AddAt` / `Del` / `Update`
* **Value-backed heap**: timer nodes live in a contiguous array; `timer_map_` stores `id → index` (no per-timer `shared_ptr`)
* **Peek / clear**: `NextDeadline` / `MsUntilNext` for event-loop sleep, plus `Clear()`
* **Move-only**: not copyable and **not thread-safe**

## Semantics

* **Caller-driven**: there is no callback and no built-in repeating timer. Poll `Update()` yourself; to repeat, `Add` again after an id expires.
* **Equal deadlines**: timers with the same `when` fire as a group before later deadlines, but **FIFO among ties is not guaranteed**.
* **Timer ids**: per-instance counters starting at 1 (`uint64_t`). After move-assign/move-ctor, different instances may reuse the same numeric id.
* **Capacity**: when the heap size reaches `HEAP_TIMER_MAX_SIZE` (default `INT32_MAX`), `Add` / `AddAt` return `0` and leave the heap unchanged.
* **Clock / precision**: monotonic `steady_clock`; `Add(delay_ms)` uses whole milliseconds.

## Algorithm Demo

Interactive visualization of the **4-ary min-heap** timer — open and click around:

**[▶ Online algorithm demo](https://esrrhs.github.io/heap_timer/)**

(Same file also works locally: [`docs/heap_timer_demo.html`](docs/heap_timer_demo.html) — single file, no build, no CDN.)

The demo mirrors the operations in `heap_timer.h`:

- **Insert Add / AddAt**: append a `TimerNode { when, id }` at `heap_size_`, record `id → index` in `timer_map_`, then **SiftUp** along parents `(i−1)/4` (map indices stay in sync).
- **Update**: while root `when ≤ now`, pop root (swap last → index 0, **SiftDown**), erase from `timer_map_`, collect expired ids.
- **Delete Del**: look up the index in `timer_map_`, erase it, swap last into the hole, then **SiftUp** and **SiftDown** on that index (same as C++).
- **Sift**: children of `i` are `i×4+1 … i×4+4`; SiftDown picks the minimum among up to four children.
- **Step sift**: enable **Step sift** to pause on every SiftUp/SiftDown swap and on delete hole-fill (also used by ▶ Run demo).

> Real code is header-only C++ (`steady_clock`, `delay_ms`). The demo uses abstract time units for teaching and can play each sift swap one step at a time. **Not thread-safe.**

```mermaid
flowchart TB
  R["root i=0 · min when"]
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

## Prerequisites

* CMake (>= 3.12)
* C++11 compiler (GCC / Clang / Apple Clang / MinGW / MSVC)

## Build

```bash
./build.sh
```

Or:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Debug:

```bash
./build.sh Debug
```

Artifacts:

* `heap_timer.h` — the library
* `build/bin/heap_timer_test` — unit tests (default, also `./heap_timer_test test`) / optional long self-benchmark
* `build/bin/heap_timer_test_capacity` — capacity-limit path (`HEAP_TIMER_MAX_SIZE` override)
* `build/bin/heap_timer_bench_compare` — HeapTimer vs `std::priority_queue` (+ optional WheelTimer)

```bash
./build/bin/heap_timer_test              # unit tests
./build/bin/heap_timer_test test         # same as default
./build/bin/heap_timer_test_capacity     # Add returns 0 at capacity
```

Unit tests cover smoke cases plus deterministic boundaries: empty heap, equal deadlines, cancel / repeated cancel, add/cancel after `Update` (no callbacks), 4-ary sift/delete ordering, move construct/assign, `Add(0)`, `NextDeadline` / `MsUntilNext`, and `Clear()`. Capacity overflow is a separate binary so the default max size stays `INT32_MAX`.

Long self-benchmark (not run by default / CI):

```bash
./build/bin/heap_timer_test benchmark
```

Compare benchmark (default unit tests do **not** run this):

```bash
./build/bin/heap_timer_bench_compare [N=100000] [cancel_count=N/2]
```

`WheelTimer` is linked only when `HEAP_TIMER_WHEEL_TIMER_DIR` points at a tree with `wheel_timer.h`, or when `../wheel_timer/wheel_timer.h` exists locally. GitHub CI has no that sibling repo; the binary still builds and compares against `std::priority_queue`.

### Sample compare numbers

Measured on this box (not a claim about your machine):

* Host: Linux x86_64, 8× Intel Xeon (VM), GCC 14.2, `CMAKE_BUILD_TYPE=Release`
* Workload: `N=100000` inserts with mixed future deadlines; cancel `50000`; fire `N` already-due timers
* Note: PQ “cancel” is lazy mark+skip on pop; HeapTimer/WheelTimer `Del` removes immediately

| Impl | insert | cancel | fire |
|------|-------:|-------:|-----:|
| HeapTimer | 8.51 ms | 2.22 ms | 14.58 ms |
| `std::priority_queue` + lazy del | 2.70 ms | 1.69 ms | 11.63 ms |
| WheelTimer (local sibling) | 4.02 ms | 1.43 ms | 3.82 ms |

WheelTimer fire here uses `Add(0)` immediate timers (ready list), so it is not the same cascade cost as long-delay wheel traffic.

## Usage

```cpp
#include "heap_timer.h"

HeapTimer t;

// add two timers with 1000ms delay
auto t1 = t.Add(1000);
auto t2 = t.Add(1000);

// delete the second timer
t.Del(t2);

// wait for 1000ms
std::this_thread::sleep_for(std::chrono::milliseconds(1000));

// update: returns expired timer ids (here: t1)
auto ret = t.Update();
```

Absolute deadlines:

```cpp
auto id = t.AddAt(HeapTimer::Clock::now() + std::chrono::milliseconds(50));
```

Next deadline (for event-loop sleep) and clear:

```cpp
HeapTimer::TimePoint when;
int64_t sleep_ms = 0;
if (t.NextDeadline(&when)) {
    // Absolute root deadline; may already be <= now.
}
if (t.MsUntilNext(&sleep_ms)) {
    // Milliseconds until root; 0 if already due. False when empty.
    // std::this_thread::sleep_for(std::chrono::milliseconds(sleep_ms));
}

t.Clear();  // drop all timers; Size()==0; ids keep incrementing
```

Version macros (for host checks / packaging):

```cpp
HEAP_TIMER_VERSION_STRING  // e.g. "1.0.0"
```

## Release

Pushing a change to `HEAP_TIMER_VERSION_STRING` in `heap_timer.h` on `master` triggers the Release workflow, which tags and publishes a GitHub Release with the header package.

## License

[MIT License](LICENSE)
