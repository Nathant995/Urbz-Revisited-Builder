#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
namespace perfio {
inline std::atomic<uint64_t> calls{0}, bytes{0}, ns{0}, stalls{0};
struct Scope {
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    uint32_t count = 0;
    ~Scope() {
        auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();
        calls.fetch_add(1, std::memory_order_relaxed);
        bytes.fetch_add(count, std::memory_order_relaxed);
        ns.fetch_add(uint64_t(elapsed), std::memory_order_relaxed);
        if (elapsed >= 4000000) stalls.fetch_add(1, std::memory_order_relaxed);
    }
};
}
