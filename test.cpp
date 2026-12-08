#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

#include "heap_timer.h"

#define ASSERT(x) \
    if (!(x)) { \
        std::cout << "Assertion failed " << #x << " on line " << __LINE__ << std::endl; \
        exit(1); \
    }

static std::string g_case;

static void expect_ids(const std::vector<HeapTimer::TimerId>& got,
                       const std::vector<HeapTimer::TimerId>& want) {
    if (got.size() != want.size() || got != want) {
        std::cout << "expect_ids failed in " << g_case
                  << " got.size=" << got.size() << " want.size=" << want.size() << std::endl;
        const size_t n = std::max(got.size(), want.size());
        for (size_t i = 0; i < n; i++) {
            const auto gv = i < got.size() ? got[i] : 0;
            const auto wv = i < want.size() ? want[i] : 0;
            if (gv != wv) {
                std::cout << "  [" << i << "] got=" << gv << " want=" << wv << std::endl;
            }
        }
    }
    ASSERT(got.size() == want.size());
    for (size_t i = 0; i < want.size(); i++) {
        ASSERT(got[i] == want[i]);
    }
}

static void expect_id_set(const std::vector<HeapTimer::TimerId>& got,
                          const std::vector<HeapTimer::TimerId>& want) {
    ASSERT(got.size() == want.size());
    std::unordered_set<HeapTimer::TimerId> got_set(got.begin(), got.end());
    std::unordered_set<HeapTimer::TimerId> want_set(want.begin(), want.end());
    ASSERT(got_set.size() == got.size());
    ASSERT(got_set == want_set);
}

// Existing smoke coverage (some cases wait on the wall clock).
int test() {
    HeapTimer t;
    auto t1 = t.AddAt(HeapTimer::Clock::now() + std::chrono::milliseconds(1));
    auto t2 = t.AddAt(HeapTimer::Clock::now() + std::chrono::milliseconds(2));
    auto t3 = t.AddAt(HeapTimer::Clock::now() + std::chrono::hours(1));
    ASSERT(t.Size() == 3);

    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    auto ret = t.Update();
    ASSERT(ret.size() == 2);
    ASSERT(ret[0] == t1);
    ASSERT(ret[1] == t2);
    ASSERT(t.Size() == 1);

    auto ok = t.Del(t3);
    ASSERT(ok);
    ASSERT(t.Size() == 0);
    ASSERT(!t.Del(t3));
    ret = t.Update();
    ASSERT(ret.size() == 0);

    HeapTimer expired;
    auto z1 = expired.Add(0);
    auto z2 = expired.Add(0);
    auto z3 = expired.Add(0);
    ASSERT(expired.Del(z2));
    auto fired = expired.Update();
    ASSERT(fired.size() == 2);
    ASSERT(fired[0] == z1 || fired[0] == z3);
    ASSERT(expired.Size() == 0);

    HeapTimer order;
    const auto base = HeapTimer::Clock::now();
    std::vector<HeapTimer::TimerId> ids;
    for (int i = 0; i < 20; i++) {
        ids.push_back(order.AddAt(base + std::chrono::milliseconds(20 - i)));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    auto ordered = order.Update();
    ASSERT(ordered.size() == 20);
    for (int i = 0; i < 20; i++) {
        ASSERT(ordered[i] == ids[19 - i]);
    }

    HeapTimer src;
    auto id = src.Add(10000);
    HeapTimer dst = std::move(src);
    ASSERT(src.Size() == 0);
    ASSERT(dst.Size() == 1);
    ASSERT(!src.Del(id));
    ASSERT(dst.Del(id));
    ASSERT(dst.Size() == 0);

    auto after_move = src.Update();
    ASSERT(after_move.empty());
    ASSERT(src.Size() == 0);

    return 0;
}

// HeapTimer has no callback API: Update() returns expired ids, and the
// caller may Add/Del afterwards. These cases stay on a frozen time base
// so they do not depend on sleep.

int test_empty_heap() {
    HeapTimer t;
    ASSERT(t.Size() == 0);
    ASSERT(t.Update().empty());
    ASSERT(t.Update().empty());
    ASSERT(!t.Del(0));
    ASSERT(!t.Del(1));
    ASSERT(!t.Del(static_cast<HeapTimer::TimerId>(-1)));
    ASSERT(t.Size() == 0);

    auto past = HeapTimer::Clock::now() - std::chrono::seconds(1);
    auto id = t.AddAt(past);
    ASSERT(id != 0);
    ASSERT(t.Size() == 1);
    ASSERT(t.Del(id));
    ASSERT(t.Size() == 0);
    ASSERT(t.Update().empty());
    ASSERT(!t.Del(id));
    return 0;
}

int test_cancel_and_repeat() {
    HeapTimer t;
    const auto past = HeapTimer::Clock::now() - std::chrono::hours(1);
    const auto future = HeapTimer::Clock::now() + std::chrono::hours(1);

    ASSERT(!t.Del(0));
    ASSERT(!t.Del(42));

    auto a = t.AddAt(future + std::chrono::milliseconds(1));
    auto b = t.AddAt(future + std::chrono::milliseconds(2));
    auto c = t.AddAt(past + std::chrono::milliseconds(1));
    ASSERT(a != 0 && b != 0 && c != 0);
    ASSERT(a != b && b != c && a != c);
    ASSERT(t.Size() == 3);

    ASSERT(t.Del(a));
    ASSERT(!t.Del(a));
    ASSERT(!t.Del(a));
    ASSERT(t.Size() == 2);

    auto fired = t.Update();
    expect_ids(fired, {c});
    ASSERT(t.Size() == 1);
    ASSERT(!t.Del(c));
    ASSERT(t.Del(b));
    ASSERT(!t.Del(b));
    ASSERT(t.Size() == 0);
    ASSERT(t.Update().empty());
    return 0;
}

int test_same_deadline() {
    HeapTimer t;
    const auto due = HeapTimer::Clock::now() - std::chrono::seconds(2);
    const auto later = due + std::chrono::milliseconds(10);
    const auto latest = due + std::chrono::milliseconds(20);

    std::vector<HeapTimer::TimerId> same;
    for (int i = 0; i < 5; i++) {
        same.push_back(t.AddAt(due));
        ASSERT(same.back() != 0);
    }
    auto mid_a = t.AddAt(later);
    auto mid_b = t.AddAt(later);
    auto last = t.AddAt(latest);
    ASSERT(t.Size() == 8);

    // Equal deadlines are not promised to be FIFO. They must fire as a
    // group before any later deadline, without duplicates.
    auto fired = t.Update();
    ASSERT(fired.size() == 8);
    expect_id_set(std::vector<HeapTimer::TimerId>(fired.begin(), fired.begin() + 5), same);
    expect_id_set(std::vector<HeapTimer::TimerId>(fired.begin() + 5, fired.begin() + 7), {mid_a, mid_b});
    ASSERT(fired[7] == last);
    ASSERT(t.Size() == 0);

    HeapTimer u;
    auto x1 = u.AddAt(due);
    auto x2 = u.AddAt(due);
    auto x3 = u.AddAt(due);
    ASSERT(u.Del(x2));
    ASSERT(!u.Del(x2));
    auto left = u.Update();
    expect_id_set(left, {x1, x3});
    ASSERT(u.Size() == 0);
    return 0;
}

// Supported "reentrancy" pattern: handle Update() results by adding or
// cancelling other timers. A timer added while handling expired ids is
// visible only to a later Update(), even if it is already due.
int test_add_cancel_after_update() {
    HeapTimer t;
    const auto past = HeapTimer::Clock::now() - std::chrono::hours(1);
    const auto future = HeapTimer::Clock::now() + std::chrono::hours(1);

    auto a = t.AddAt(past + std::chrono::milliseconds(1));
    auto b = t.AddAt(past + std::chrono::milliseconds(2));
    auto c = t.AddAt(past + std::chrono::milliseconds(3));
    auto keep = t.AddAt(future + std::chrono::milliseconds(1));
    auto drop = t.AddAt(future + std::chrono::milliseconds(2));
    ASSERT(t.Size() == 5);

    auto fired = t.Update();
    expect_ids(fired, {a, b, c});
    ASSERT(t.Size() == 2);

    HeapTimer::TimerId added_due = 0;
    HeapTimer::TimerId added_future = 0;
    for (auto id : fired) {
        if (id == a) {
            added_due = t.AddAt(past + std::chrono::milliseconds(4));
            added_future = t.AddAt(future + std::chrono::milliseconds(3));
            ASSERT(added_due != 0 && added_future != 0);
        } else if (id == b) {
            ASSERT(t.Del(drop));
            ASSERT(!t.Del(drop));
        } else if (id == c) {
            ASSERT(!t.Del(a));
            ASSERT(!t.Del(b));
            ASSERT(!t.Del(c));
        }
    }

    ASSERT(t.Size() == 3);  // keep, added_due, added_future
    auto second = t.Update();
    expect_ids(second, {added_due});
    ASSERT(t.Size() == 2);
    ASSERT(t.Del(keep));
    ASSERT(t.Del(added_future));
    ASSERT(t.Size() == 0);
    ASSERT(t.Update().empty());
    return 0;
}

static std::vector<HeapTimer::TimerId> add_ranks(HeapTimer& t,
                                                 const HeapTimer::TimePoint& base,
                                                 const std::vector<int>& ranks) {
    int max_rank = 0;
    for (int rank : ranks) {
        max_rank = std::max(max_rank, rank);
    }
    std::vector<HeapTimer::TimerId> id_of(static_cast<size_t>(max_rank) + 1, 0);
    for (int rank : ranks) {
        id_of[static_cast<size_t>(rank)] = t.AddAt(base + std::chrono::milliseconds(rank));
        ASSERT(id_of[static_cast<size_t>(rank)] != 0);
    }
    return id_of;
}

static std::vector<HeapTimer::TimerId> ids_for_ranks(const std::vector<HeapTimer::TimerId>& id_of,
                                                     const std::vector<int>& ranks) {
    std::vector<HeapTimer::TimerId> out;
    out.reserve(ranks.size());
    for (int rank : ranks) {
        out.push_back(id_of[static_cast<size_t>(rank)]);
    }
    return out;
}

static void fire_remaining_in_rank_order(HeapTimer& t,
                                         const std::vector<HeapTimer::TimerId>& id_of,
                                         std::vector<int> ranks) {
    std::sort(ranks.begin(), ranks.end());
    auto fired = t.Update();
    expect_ids(fired, ids_for_ranks(id_of, ranks));
    ASSERT(t.Size() == 0);
    ASSERT(t.Update().empty());
}

int test_sift_and_delete_positions() {
    // 21 nodes fill a complete 3-level 4-ary heap: i=0; 1-4; 5-20.
    const int n = 21;
    std::vector<int> all_ranks;
    all_ranks.reserve(static_cast<size_t>(n));
    for (int i = 1; i <= n; i++) {
        all_ranks.push_back(i);
    }

    const auto due_base = HeapTimer::Clock::now() - std::chrono::hours(1);
    const auto future_base = HeapTimer::Clock::now() + std::chrono::hours(1);

    auto run_insert_order = [&](const char* name, std::vector<int> order) {
        g_case = name;
        HeapTimer t;
        auto id_of = add_ranks(t, due_base, order);
        ASSERT(t.Size() == static_cast<size_t>(n));
        fire_remaining_in_rank_order(t, id_of, all_ranks);
    };

    // Reverse insert forces repeated SiftUp to the root.
    std::vector<int> descending = all_ranks;
    std::reverse(descending.begin(), descending.end());
    run_insert_order("insert_descending", descending);

    // Forward insert mostly appends later keys as leaves.
    run_insert_order("insert_ascending", all_ranks);

    // Mixed order still has to fire in increasing deadline order.
    const std::vector<int> mixed = {
        11, 21, 1, 16, 5, 20, 2, 15, 8, 19, 3, 14, 9, 18, 4, 13, 10, 17, 6, 12, 7
    };
    run_insert_order("insert_mixed", mixed);

    auto run_deletes = [&](const char* name, const std::vector<int>& order, const std::vector<int>& drop) {
        g_case = name;
        HeapTimer t;
        auto id_of = add_ranks(t, due_base, order);
        std::unordered_set<int> dropped(drop.begin(), drop.end());
        for (int rank : drop) {
            ASSERT(t.Del(id_of[static_cast<size_t>(rank)]));
            ASSERT(!t.Del(id_of[static_cast<size_t>(rank)]));
        }
        ASSERT(t.Size() == static_cast<size_t>(n) - drop.size());
        std::vector<int> remain;
        for (int rank : all_ranks) {
            if (!dropped.count(rank)) {
                remain.push_back(rank);
            }
        }
        fire_remaining_in_rank_order(t, id_of, remain);
    };

    // Delete root-equivalent (earliest), last rank, mid-level and leaf ranks.
    run_deletes("delete_earliest_mixed", mixed, {1});
    run_deletes("delete_latest_ascending", all_ranks, {n});
    run_deletes("delete_latest_descending", descending, {n});
    run_deletes("delete_mixed_ranks", mixed, {2, 5, 9, 17, 21});
    run_deletes("delete_stride_ascending", all_ranks, {4, 8, 12, 16, 20});
    run_deletes("delete_stride_descending", descending, {1, 3, 7, 10, 14, 18});

    // Shrink to one node from the middle, then fire.
    {
        HeapTimer t;
        g_case = "shrink_to_one";
        auto id_of = add_ranks(t, due_base, mixed);
        for (int rank = 1; rank <= n; rank++) {
            if (rank != 13) {
                ASSERT(t.Del(id_of[static_cast<size_t>(rank)]));
            }
        }
        ASSERT(t.Size() == 1);
        expect_ids(t.Update(), {id_of[13]});
        ASSERT(t.Size() == 0);
    }

    // Heap property: a future root must not hide a due child after deletes.
    {
        HeapTimer t;
        g_case = "heap_property_future_root";
        std::vector<int> future_ranks = {100, 110, 120, 130, 140, 150, 160};
        auto future_ids = add_ranks(t, future_base, future_ranks);
        auto due_ids = add_ranks(t, due_base, {1, 2, 3, 8, 9, 15});
        ASSERT(t.Del(future_ids[130]));
        ASSERT(t.Del(due_ids[8]));
        auto fired = t.Update();
        expect_ids(fired, ids_for_ranks(due_ids, {1, 2, 3, 9, 15}));
        ASSERT(t.Size() == 6);
        ASSERT(t.Update().empty());
        ASSERT(t.Del(future_ids[100]));
        ASSERT(t.Size() == 5);
        ASSERT(t.Update().empty());
    }

    // Delete then insert earlier and later due keys; fire order must update.
    {
        HeapTimer t;
        g_case = "delete_then_reinsert";
        auto id_of = add_ranks(t, due_base, mixed);
        ASSERT(t.Del(id_of[4]));
        ASSERT(t.Del(id_of[16]));
        auto early = t.AddAt(due_base + std::chrono::milliseconds(0));
        auto mid = t.AddAt(due_base + std::chrono::milliseconds(12) + std::chrono::microseconds(1));
        auto late = t.AddAt(due_base + std::chrono::milliseconds(30));
        ASSERT(t.Size() == static_cast<size_t>(n) - 2 + 3);

        std::vector<HeapTimer::TimerId> want;
        want.push_back(early);
        for (int rank = 1; rank <= n; rank++) {
            if (rank == 4 || rank == 16) {
                continue;
            }
            want.push_back(id_of[static_cast<size_t>(rank)]);
            if (rank == 12) {
                want.push_back(mid);
            }
        }
        want.push_back(late);
        expect_ids(t.Update(), want);
        ASSERT(t.Size() == 0);
    }
    return 0;
}

int test_move_assign() {
    const auto past = HeapTimer::Clock::now() - std::chrono::seconds(5);
    const auto future = HeapTimer::Clock::now() + std::chrono::hours(1);

    HeapTimer src;
    auto due = src.AddAt(past);
    auto keep = src.AddAt(future);
    ASSERT(src.Size() == 2);

    HeapTimer dst;
    auto leftover = dst.AddAt(past + std::chrono::milliseconds(1));
    ASSERT(dst.Size() == 1);

    dst = std::move(src);
    ASSERT(src.Size() == 0);
    ASSERT(dst.Size() == 2);
    ASSERT(!src.Del(due));
    ASSERT(!src.Del(keep));
    ASSERT(src.Update().empty());

    // Timer ids are per-instance and may reuse the same numbers. After the
    // move, dst must hold only src's timers (due, keep), not leftover.
    (void)leftover;
    expect_ids(dst.Update(), {due});
    ASSERT(dst.Size() == 1);
    ASSERT(dst.Del(keep));
    ASSERT(dst.Size() == 0);
    ASSERT(dst.Update().empty());
    return 0;
}

int test_move_ctor() {
    const auto past = HeapTimer::Clock::now() - std::chrono::seconds(2);
    const auto future = HeapTimer::Clock::now() + std::chrono::hours(1);

    HeapTimer src;
    auto due = src.AddAt(past);
    auto keep = src.AddAt(future);
    ASSERT(src.Size() == 2);

    HeapTimer dst(std::move(src));
    ASSERT(src.Size() == 0);
    ASSERT(dst.Size() == 2);
    ASSERT(!src.Del(due));
    ASSERT(!src.Del(keep));
    ASSERT(src.Update().empty());

    expect_ids(dst.Update(), {due});
    ASSERT(dst.Size() == 1);
    ASSERT(dst.Del(keep));
    ASSERT(dst.Size() == 0);
    ASSERT(dst.Update().empty());
    return 0;
}

int test_delay_zero() {
    HeapTimer t;
    auto z1 = t.Add(0);
    auto z2 = t.Add(0);
    auto z3 = t.Add(0);
    ASSERT(z1 != 0 && z2 != 0 && z3 != 0);
    ASSERT(t.Size() == 3);

    // delay_ms == 0 is already due for the next Update().
    auto fired = t.Update();
    expect_id_set(fired, {z1, z2, z3});
    ASSERT(t.Size() == 0);
    ASSERT(t.Update().empty());

    auto keep = t.Add(0);
    auto drop = t.Add(0);
    ASSERT(t.Del(drop));
    ASSERT(!t.Del(drop));
    expect_ids(t.Update(), {keep});
    ASSERT(t.Size() == 0);
    return 0;
}


int test_next_deadline() {
    HeapTimer t;
    HeapTimer::TimePoint when{};
    int64_t ms = -1;

    ASSERT(!t.NextDeadline(&when));
    ASSERT(!t.MsUntilNext(&ms));
    ASSERT(!t.NextDeadline(nullptr));
    ASSERT(!t.MsUntilNext(nullptr));

    const auto future = HeapTimer::Clock::now() + std::chrono::hours(1);
    const auto near = future + std::chrono::milliseconds(10);
    const auto far = future + std::chrono::milliseconds(1000);
    auto near_id = t.AddAt(near);
    auto far_id = t.AddAt(far);
    ASSERT(near_id != 0 && far_id != 0);
    ASSERT(t.Size() == 2);

    ASSERT(t.NextDeadline(&when));
    ASSERT(when == near);
    ASSERT(t.MsUntilNext(&ms));
    ASSERT(ms > 0);

    ASSERT(t.Del(near_id));
    ASSERT(t.NextDeadline(&when));
    ASSERT(when == far);

    const auto past = HeapTimer::Clock::now() - std::chrono::seconds(2);
    auto due = t.AddAt(past);
    ASSERT(due != 0);
    ASSERT(t.NextDeadline(&when));
    ASSERT(when == past);
    ASSERT(t.MsUntilNext(&ms));
    ASSERT(ms == 0);

    expect_ids(t.Update(), {due});
    ASSERT(t.NextDeadline(&when));
    ASSERT(when == far);

    t.Clear();
    ASSERT(!t.NextDeadline(&when));
    ASSERT(!t.MsUntilNext(&ms));
    return 0;
}

int test_clear() {
    HeapTimer t;
    const auto past = HeapTimer::Clock::now() - std::chrono::seconds(1);
    const auto future = HeapTimer::Clock::now() + std::chrono::hours(1);

    auto a = t.AddAt(past);
    auto b = t.AddAt(future);
    auto c = t.AddAt(future + std::chrono::milliseconds(1));
    ASSERT(a != 0 && b != 0 && c != 0);
    ASSERT(t.Size() == 3);

    t.Clear();
    ASSERT(t.Size() == 0);
    ASSERT(t.Update().empty());
    ASSERT(!t.Del(a));
    ASSERT(!t.Del(b));
    ASSERT(!t.Del(c));

    HeapTimer::TimePoint when{};
    int64_t ms = 0;
    ASSERT(!t.NextDeadline(&when));
    ASSERT(!t.MsUntilNext(&ms));

    // Ids keep incrementing after Clear (no reuse on this instance).
    auto d = t.AddAt(past);
    auto e = t.AddAt(future);
    ASSERT(d != 0 && e != 0);
    ASSERT(d > c);
    ASSERT(e > d);
    ASSERT(t.Size() == 2);
    expect_ids(t.Update(), {d});
    ASSERT(t.Del(e));
    ASSERT(t.Size() == 0);

    t.Clear();
    t.Clear();
    ASSERT(t.Size() == 0);
    auto f = t.Add(0);
    ASSERT(f > e);
    expect_ids(t.Update(), {f});
    return 0;
}

int benchmark() {
    HeapTimer t;
    std::unordered_set<HeapTimer::TimerId> ids;

    auto begin = std::chrono::steady_clock::now();
    for (int i = 0; i < 1000000; i++) {
        auto id = t.Add(1000);
        ids.insert(id);
    }
    ASSERT(t.Size() == 1000000);
    std::cout << "add 1000000 timers cost " << std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - begin).count() << "ms" << std::endl;

    HeapTimer del_bench;
    std::vector<HeapTimer::TimerId> del_ids;
    del_ids.reserve(1000000);
    for (int i = 0; i < 1000000; i++) {
        del_ids.push_back(del_bench.Add(1000));
    }
    begin = std::chrono::steady_clock::now();
    for (auto id: del_ids) {
        auto ok = del_bench.Del(id);
        ASSERT(ok);
    }
    ASSERT(del_bench.Size() == 0);
    std::cout << "del 1000000 timers cost " << std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - begin).count() << "ms" << std::endl;

    std::this_thread::sleep_for(std::chrono::milliseconds(1000));

    begin = std::chrono::steady_clock::now();
    auto ret = t.Update();
    std::cout << "update cost " << std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - begin).count() << "ms" << std::endl;

    for (auto id: ret) {
        ASSERT(ids.find(id) != ids.end());
        ids.erase(id);
    }
    ASSERT(ids.empty());
    ASSERT(t.Size() == 0);

    std::unordered_map<HeapTimer::TimerId, std::chrono::steady_clock::time_point> id_time;
    int count = 0;
    std::map<int64_t, int> diffs;
    while (true) {
        if (count >= 100000) {
            if (id_time.empty()) {
                break;
            }
        } else {
            auto random_time = rand() % 100000 + 100;
            auto now = std::chrono::steady_clock::now();
            auto id = t.Add(random_time);
            id_time[id] = now + std::chrono::milliseconds(random_time);
        }
        count = count + 1;

        auto expired = t.Update();
        auto now = std::chrono::steady_clock::now();
        for (auto id: expired) {
            auto it = id_time.find(id);
            ASSERT(it != id_time.end());
            auto expect_time_ms = it->second;
            auto diff = now - expect_time_ms;
            diffs[std::chrono::duration_cast<std::chrono::milliseconds>(diff).count()]++;
            if (id % 10000 == 0) {
                std::cout << "tid " << id << " diff " << std::chrono::duration_cast<std::chrono::milliseconds>(diff)
                        .count() << "ms" << std::endl;
            }
            ASSERT(now >= expect_time_ms);
            id_time.erase(it);
        }
    }

    for (auto& it: diffs) {
        std::cout << "diff " << it.first << "ms count " << it.second << std::endl;
    }

    std::cout << "benchmark passed" << std::endl;
    return 0;
}

static int run_unit_tests() {
    struct Case {
        const char* name;
        int (*fn)();
    };
    const Case cases[] = {
        {"basic", test},
        {"empty_heap", test_empty_heap},
        {"cancel_and_repeat", test_cancel_and_repeat},
        {"same_deadline", test_same_deadline},
        {"add_cancel_after_update", test_add_cancel_after_update},
        {"sift_and_delete_positions", test_sift_and_delete_positions},
        {"move_assign", test_move_assign},
        {"move_ctor", test_move_ctor},
        {"delay_zero", test_delay_zero},
        {"next_deadline", test_next_deadline},
        {"clear", test_clear},
    };

    int passed = 0;
    const int total = static_cast<int>(sizeof(cases) / sizeof(cases[0]));
    for (int i = 0; i < total; i++) {
        cases[i].fn();
        std::cout << "ok  " << cases[i].name << std::endl;
        passed++;
    }
    std::cout << passed << " unit test groups passed" << std::endl;
    return 0;
}

int main(int argc, char** argv) {
    const std::string arg = (argc > 1) ? argv[1] : std::string();
    if (arg == "-h" || arg == "--help") {
        std::cout << "usage: heap_timer_test [test|benchmark]\n"
                  << "  test       run unit tests (default)\n"
                  << "  benchmark  run unit tests, then the long benchmark\n";
        return 0;
    }
    if (!arg.empty() && arg != "test" && arg != "benchmark") {
        std::cout << "unknown argument: " << arg << "\n"
                  << "usage: heap_timer_test [test|benchmark]\n";
        return 1;
    }

    // Default CI/smoke path, also: ./heap_timer_test test
    run_unit_tests();
    std::cout << "unit tests passed" << std::endl;

    // Run: ./heap_timer_test benchmark
    if (arg == "benchmark") {
        return benchmark();
    }
    return 0;
}
