#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace mdma {

template <typename T, size_t N>
class SpscRing {
    static_assert((N & (N - 1)) == 0, "N must be power of 2");

public:
    SpscRing() : head_(0), tail_(0) {}

    bool push(const T& v) {
        auto h = head_.load(std::memory_order_relaxed);
        auto n = (h + 1) & (N - 1);
        if (n == tail_.load(std::memory_order_acquire)) return false;
        buf_[h] = v;
        head_.store(n, std::memory_order_release);
        return true;
    }

    bool pop(T& out) {
        auto t = tail_.load(std::memory_order_relaxed);
        if (t == head_.load(std::memory_order_acquire)) return false;
        out = buf_[t];
        tail_.store((t + 1) & (N - 1), std::memory_order_release);
        return true;
    }

    bool empty() const {
        return head_.load(std::memory_order_acquire) == tail_.load(std::memory_order_acquire);
    }

    size_t size() const {
        auto h = head_.load(std::memory_order_acquire);
        auto t = tail_.load(std::memory_order_acquire);
        return (h - t) & (N - 1);
    }

    size_t capacity() const { return N - 1; }

    void clear() {
        tail_.store(head_.load(std::memory_order_relaxed), std::memory_order_release);
    }

private:
    T buf_[N];
    std::atomic<uint32_t> head_;
    std::atomic<uint32_t> tail_;
};

} // namespace mdma