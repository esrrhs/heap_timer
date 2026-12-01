#include <chrono>
#include <cstdint>
#include <iostream>

// Keep this tiny so the capacity-limit path is tested without allocating INT32_MAX nodes.
#define HEAP_TIMER_MAX_SIZE 3
#include "heap_timer.h"

#define ASSERT(x) \
    if (!(x)) { \
        std::cout << "Assertion failed " << #x << " on line " << __LINE__ << std::endl; \
        return 1; \
    }

int main() {
    HeapTimer t;
    const auto past = HeapTimer::Clock::now() - std::chrono::seconds(1);
    auto a = t.AddAt(past);
    auto b = t.AddAt(past);
    auto c = t.AddAt(past);
    ASSERT(a != 0 && b != 0 && c != 0);
    ASSERT(t.Size() == 3);

    auto overflow = t.AddAt(past);
    ASSERT(overflow == 0);
    ASSERT(t.Size() == 3);

    auto overflow_delay = t.Add(0);
    ASSERT(overflow_delay == 0);
    ASSERT(t.Size() == 3);

    ASSERT(t.Del(b));
    ASSERT(t.Size() == 2);
    auto again = t.AddAt(past);
    ASSERT(again != 0);
    ASSERT(t.Size() == 3);
    ASSERT(t.Add(1) == 0);

    std::cout << "ok  capacity_limit" << std::endl;
    return 0;
}
