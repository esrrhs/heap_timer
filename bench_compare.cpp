#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <queue>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "heap_timer.h"

#ifdef HEAP_TIMER_HAVE_WHEEL_TIMER
#ifndef WHEEL_TIMER_ENABLE_TEST_CLOCK
#define WHEEL_TIMER_ENABLE_TEST_CLOCK
#endif
#include "wheel_timer.h"
#endif

namespace {

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;
using Ms = std::chrono::milliseconds;

struct Timer {
    Clock::time_point start = Clock::now();

    double elapsed_ms() const {
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    }
};

// std::priority_queue cannot erase arbitrary entries. Cancel uses lazy deletion
// (mark id cancelled; skip on pop). That is the usual PQ pattern and is noted
// in the printed results — HeapTimer Del is a true O(log n) remove.
class PqTimer {
public:
    using TimerId = uint64_t;

    TimerId AddAt(TimePoint when) {
        TimerId id = ++next_id_;
        heap_.push(Node{when, id});
        live_[id] = when;
        return id;
    }

    TimerId Add(uint32_t delay_ms) {
        return AddAt(Clock::now() + Ms(delay_ms));
    }

    bool Del(TimerId id) {
        auto it = live_.find(id);
        if (it == live_.end()) {
            return false;
        }
        live_.erase(it);
        cancelled_.insert(id);
        return true;
    }

    std::vector<TimerId> Update() {
        auto now = Clock::now();
        std::vector<TimerId> fired;
        while (!heap_.empty()) {
            const Node top = heap_.top();
            if (cancelled_.count(top.id)) {
                heap_.pop();
                cancelled_.erase(top.id);
                continue;
            }
            if (top.when > now) {
                break;
            }
            heap_.pop();
            live_.erase(top.id);
            fired.push_back(top.id);
        }
        return fired;
    }

    size_t Size() const {
        return live_.size();
    }

private:
    struct Node {
        TimePoint when;
        TimerId id;
        bool operator<(const Node& o) const {
            // min-heap via greater-when first
            if (when != o.when) {
                return when > o.when;
            }
            return id > o.id;
        }
    };

    TimerId next_id_ = 0;
    std::priority_queue<Node> heap_;
    std::unordered_map<TimerId, TimePoint> live_;
    std::unordered_set<TimerId> cancelled_;
};

template <typename Fn>
double time_ms(Fn&& fn) {
    Timer t;
    fn();
    return t.elapsed_ms();
}

void print_row(const std::string& name, double insert_ms, double cancel_ms, double fire_ms) {
    std::cout << name
              << "  insert=" << insert_ms << "ms"
              << "  cancel=" << cancel_ms << "ms"
              << "  fire=" << fire_ms << "ms"
              << std::endl;
}

struct Workload {
    int n = 100000;
    int cancel_count = 50000;
};

Workload parse_workload(int argc, char** argv) {
    Workload w;
    if (argc > 1) {
        w.n = std::max(1, std::atoi(argv[1]));
    }
    if (argc > 2) {
        w.cancel_count = std::max(0, std::atoi(argv[2]));
    }
    if (w.cancel_count > w.n) {
        w.cancel_count = w.n;
    }
    return w;
}

void bench_heap_timer(const Workload& w) {
    const auto future = Clock::now() + std::chrono::hours(1);
    std::vector<HeapTimer::TimerId> ids;
    ids.reserve(static_cast<size_t>(w.n));

    HeapTimer insert_t;
    double insert_ms = time_ms([&] {
        for (int i = 0; i < w.n; i++) {
            // Spread deadlines so the 4-ary heap actually sifts.
            ids.push_back(insert_t.AddAt(future + Ms(i % 1000)));
        }
    });

    HeapTimer cancel_t;
    std::vector<HeapTimer::TimerId> cancel_ids;
    cancel_ids.reserve(static_cast<size_t>(w.n));
    for (int i = 0; i < w.n; i++) {
        cancel_ids.push_back(cancel_t.AddAt(future + Ms(i % 1000)));
    }
    double cancel_ms = time_ms([&] {
        for (int i = 0; i < w.cancel_count; i++) {
            cancel_t.Del(cancel_ids[static_cast<size_t>(i)]);
        }
    });

    HeapTimer fire_t;
    const auto past = Clock::now() - std::chrono::seconds(1);
    for (int i = 0; i < w.n; i++) {
        fire_t.AddAt(past + Ms(i % 1000));
    }
    double fire_ms = time_ms([&] {
        auto fired = fire_t.Update();
        if (static_cast<int>(fired.size()) != w.n) {
            std::cerr << "HeapTimer fire size mismatch\n";
            std::exit(1);
        }
    });

    print_row("HeapTimer", insert_ms, cancel_ms, fire_ms);
}

void bench_pq_timer(const Workload& w) {
    const auto future = Clock::now() + std::chrono::hours(1);
    std::vector<PqTimer::TimerId> ids;
    ids.reserve(static_cast<size_t>(w.n));

    PqTimer insert_t;
    double insert_ms = time_ms([&] {
        for (int i = 0; i < w.n; i++) {
            ids.push_back(insert_t.AddAt(future + Ms(i % 1000)));
        }
    });

    PqTimer cancel_t;
    std::vector<PqTimer::TimerId> cancel_ids;
    cancel_ids.reserve(static_cast<size_t>(w.n));
    for (int i = 0; i < w.n; i++) {
        cancel_ids.push_back(cancel_t.AddAt(future + Ms(i % 1000)));
    }
    double cancel_ms = time_ms([&] {
        for (int i = 0; i < w.cancel_count; i++) {
            cancel_t.Del(cancel_ids[static_cast<size_t>(i)]);
        }
    });

    PqTimer fire_t;
    const auto past = Clock::now() - std::chrono::seconds(1);
    for (int i = 0; i < w.n; i++) {
        fire_t.AddAt(past + Ms(i % 1000));
    }
    double fire_ms = time_ms([&] {
        auto fired = fire_t.Update();
        if (static_cast<int>(fired.size()) != w.n) {
            std::cerr << "PqTimer fire size mismatch\n";
            std::exit(1);
        }
    });

    print_row("std::priority_queue+lazy_del", insert_ms, cancel_ms, fire_ms);
}

#ifdef HEAP_TIMER_HAVE_WHEEL_TIMER
static TimePoint g_wheel_now;

static TimePoint wheel_now_fn() {
    return g_wheel_now;
}

void bench_wheel_timer(const Workload& w) {
    g_wheel_now = Clock::now();

    // Insert far-future timers (delay large enough to stay on the wheel).
    WheelTimer insert_t(wheel_now_fn);
    double insert_ms = time_ms([&] {
        for (int i = 0; i < w.n; i++) {
            // 10s.. ~ delays; tick is 10ms so these stay pending.
            insert_t.Add(10000 + static_cast<uint32_t>(i % 1000));
        }
    });

    g_wheel_now = Clock::now();
    WheelTimer cancel_t(wheel_now_fn);
    std::vector<uint32_t> cancel_ids;
    cancel_ids.reserve(static_cast<size_t>(w.n));
    for (int i = 0; i < w.n; i++) {
        cancel_ids.push_back(cancel_t.Add(10000 + static_cast<uint32_t>(i % 1000)));
    }
    double cancel_ms = time_ms([&] {
        for (int i = 0; i < w.cancel_count; i++) {
            cancel_t.Del(cancel_ids[static_cast<size_t>(i)]);
        }
    });

    g_wheel_now = Clock::now();
    WheelTimer fire_t(wheel_now_fn);
    for (int i = 0; i < w.n; i++) {
        // Immediate timers expire on the next Update without needing tick advance.
        fire_t.Add(0);
    }
    double fire_ms = time_ms([&] {
        auto fired = fire_t.Update();
        if (static_cast<int>(fired.size()) != w.n) {
            std::cerr << "WheelTimer fire size mismatch got=" << fired.size() << "\n";
            std::exit(1);
        }
    });

    print_row("WheelTimer", insert_ms, cancel_ms, fire_ms);
}
#endif

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && (std::string(argv[1]) == "-h" || std::string(argv[1]) == "--help")) {
        std::cout << "usage: heap_timer_bench_compare [N=100000] [cancel_count=N/2]\n"
                  << "Compares HeapTimer vs std::priority_queue (lazy delete)"
#ifdef HEAP_TIMER_HAVE_WHEEL_TIMER
                  << " vs WheelTimer"
#endif
                  << ".\n";
        return 0;
    }

    Workload w = parse_workload(argc, argv);
    if (argc <= 2) {
        w.cancel_count = w.n / 2;
    }

    std::cout << "compare N=" << w.n << " cancel=" << w.cancel_count
              << " (Release-ish; times in ms)\n";
    std::cout << "notes: PQ cancel is lazy mark+skip; HeapTimer/WheelTimer Del removes now.\n";
#ifdef HEAP_TIMER_HAVE_WHEEL_TIMER
    std::cout << "WheelTimer enabled (HEAP_TIMER_HAVE_WHEEL_TIMER).\n";
#else
    std::cout << "WheelTimer skipped (set HEAP_TIMER_WHEEL_TIMER_DIR or place ../wheel_timer).\n";
#endif

    bench_heap_timer(w);
    bench_pq_timer(w);
#ifdef HEAP_TIMER_HAVE_WHEEL_TIMER
    bench_wheel_timer(w);
#endif
    return 0;
}
