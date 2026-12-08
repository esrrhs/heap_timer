#pragma once

#include <chrono>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <utility>
#include <vector>

// Version is manually bumped when a release is intended (watched by release.yml).
#define HEAP_TIMER_VERSION_MAJOR 1
#define HEAP_TIMER_VERSION_MINOR 0
#define HEAP_TIMER_VERSION_PATCH 0
#define HEAP_TIMER_VERSION_STRING "1.0.0"

// Default capacity matches int32 heap indices. Tests may override with a
// smaller HEAP_TIMER_MAX_SIZE before including this header.
#ifndef HEAP_TIMER_MAX_SIZE
#define HEAP_TIMER_MAX_SIZE (std::numeric_limits<int32_t>::max())
#endif

class HeapTimer {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;
    using TimerId = uint64_t;

    HeapTimer() = default;
    ~HeapTimer() = default;

    HeapTimer(const HeapTimer&) = delete;
    HeapTimer& operator=(const HeapTimer&) = delete;

    HeapTimer(HeapTimer&& other) noexcept
        : timer_id_(other.timer_id_),
          heap_(std::move(other.heap_)),
          heap_size_(other.heap_size_),
          timer_map_(std::move(other.timer_map_)) {
        other.timer_id_ = 0;
        other.heap_size_ = 0;
    }

    HeapTimer& operator=(HeapTimer&& other) noexcept {
        if (this != &other) {
            timer_id_ = other.timer_id_;
            heap_ = std::move(other.heap_);
            heap_size_ = other.heap_size_;
            timer_map_ = std::move(other.timer_map_);
            other.timer_id_ = 0;
            other.heap_size_ = 0;
        }
        return *this;
    }

    // Not thread-safe. delay_ms is relative to a monotonic clock.
    TimerId Add(uint32_t delay_ms) {
        return AddAt(Clock::now() + std::chrono::milliseconds(delay_ms));
    }

    TimerId AddAt(TimePoint when) {
        if (heap_size_ >= static_cast<size_t>(HEAP_TIMER_MAX_SIZE)) {
            return 0;
        }
        if (heap_size_ >= heap_.size()) {
            size_t n = 16;
            if (n <= heap_.size()) {
                n = heap_.size() * 3 / 2;
            }
            heap_.resize(n);
        }
        const TimerId id = ++timer_id_;
        const int32_t i = static_cast<int32_t>(heap_size_++);
        heap_[static_cast<size_t>(i)].when = when;
        heap_[static_cast<size_t>(i)].id = id;
        timer_map_[id] = i;
        SiftUp(i);
        return id;
    }

    bool Del(TimerId id) {
        auto it = timer_map_.find(id);
        if (it == timer_map_.end()) {
            return false;
        }
        const int32_t i = it->second;
        if (i < 0 || static_cast<size_t>(i) >= heap_size_ ||
            heap_[static_cast<size_t>(i)].id != id) {
            return false;
        }

        timer_map_.erase(it);

        heap_size_--;
        if (static_cast<size_t>(i) == heap_size_) {
            // Removed the last slot; nothing to sift.
        } else {
            heap_[static_cast<size_t>(i)] = heap_[heap_size_];
            timer_map_[heap_[static_cast<size_t>(i)].id] = i;
            SiftUp(i);
            SiftDown(i);
        }

        return true;
    }

    std::vector<TimerId> Update() {
        const auto now = Clock::now();
        std::vector<TimerId> ret;
        while (heap_size_ > 0) {
            if (heap_[0].when > now) {
                break;
            }

            const TimerId id = heap_[0].id;
            timer_map_.erase(id);

            heap_size_--;
            if (heap_size_ > 0) {
                heap_[0] = heap_[heap_size_];
                timer_map_[heap_[0].id] = 0;
                SiftDown(0);
            }

            ret.push_back(id);
        }

        return ret;
    }

    // Drop every timer. Size() becomes 0; old ids Del to false; Update is empty.
    // Timer ids keep incrementing (not reset), so ids are not reused on this
    // instance after Clear.
    void Clear() {
        heap_size_ = 0;
        timer_map_.clear();
    }

    // False when empty. On true, *out is the absolute deadline of the heap
    // root (may already be <= Clock::now()). out must be non-null.
    bool NextDeadline(TimePoint* out) const {
        if (heap_size_ == 0 || out == nullptr) {
            return false;
        }
        *out = heap_[0].when;
        return true;
    }

    // False when empty. On true, *out_ms is whole milliseconds from
    // Clock::now() until the next deadline, clamped to 0 when already due.
    // out_ms must be non-null.
    bool MsUntilNext(int64_t* out_ms) const {
        if (heap_size_ == 0 || out_ms == nullptr) {
            return false;
        }
        const auto now = Clock::now();
        const auto diff = heap_[0].when - now;
        int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(diff).count();
        if (ms < 0) {
            ms = 0;
        }
        *out_ms = ms;
        return true;
    }

    size_t Size() const {
        return heap_size_;
    }

private:
    void SetIndex(int32_t i) {
        timer_map_[heap_[static_cast<size_t>(i)].id] = i;
    }

    void SiftUp(int32_t i) {
        const TimerNode tmp = heap_[static_cast<size_t>(i)];
        while (i > 0) {
            const int32_t p = (i - 1) / 4;
            if (tmp.when >= heap_[static_cast<size_t>(p)].when) {
                break;
            }
            heap_[static_cast<size_t>(i)] = heap_[static_cast<size_t>(p)];
            SetIndex(i);
            i = p;
        }
        heap_[static_cast<size_t>(i)] = tmp;
        SetIndex(i);
    }

    void SiftDown(int32_t i) {
        const TimerNode tmp = heap_[static_cast<size_t>(i)];
        while (true) {
            int32_t c = i * 4 + 1;
            int32_t c3 = c + 2;
            if (c < 0 || static_cast<size_t>(c) >= heap_size_) {
                break;
            }
            auto w = heap_[static_cast<size_t>(c)].when;
            if (static_cast<size_t>(c + 1) < heap_size_ &&
                heap_[static_cast<size_t>(c + 1)].when < w) {
                w = heap_[static_cast<size_t>(c + 1)].when;
                c++;
            }
            if (c3 >= 0 && static_cast<size_t>(c3) < heap_size_) {
                auto w3 = heap_[static_cast<size_t>(c3)].when;
                if (static_cast<size_t>(c3 + 1) < heap_size_ &&
                    heap_[static_cast<size_t>(c3 + 1)].when < w3) {
                    w3 = heap_[static_cast<size_t>(c3 + 1)].when;
                    c3++;
                }
                if (w3 < w) {
                    w = w3;
                    c = c3;
                }
            }
            if (w >= tmp.when) {
                break;
            }
            heap_[static_cast<size_t>(i)] = heap_[static_cast<size_t>(c)];
            SetIndex(i);
            i = c;
        }
        heap_[static_cast<size_t>(i)] = tmp;
        SetIndex(i);
    }

    struct TimerNode {
        TimePoint when{};
        TimerId id = 0;
    };

    TimerId timer_id_ = 0;
    std::vector<TimerNode> heap_;
    size_t heap_size_ = 0;
    std::unordered_map<TimerId, int32_t> timer_map_;
};
