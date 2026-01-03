#pragma once

#include <chrono>
#include <cstdint>

#include "common/types.h"

namespace hft {

// ============================================================================
// High-resolution timing utilities for benchmarking
// ============================================================================

class Timer {
public:
    using Clock = std::chrono::high_resolution_clock;
    using TimePoint = Clock::time_point;
    using Duration = std::chrono::nanoseconds;

    Timer() : start_(Clock::now()) {}

    void reset() { start_ = Clock::now(); }

    // Returns elapsed time in nanoseconds
    uint64_t elapsed_ns() const {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start_).count();
    }

    // Returns elapsed time in microseconds
    uint64_t elapsed_us() const {
        return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start_).count();
    }

    // Returns elapsed time in milliseconds
    uint64_t elapsed_ms() const {
        return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start_).count();
    }

    // Returns elapsed time in seconds (as double for precision)
    double elapsed_sec() const {
        return std::chrono::duration<double>(Clock::now() - start_).count();
    }

private:
    TimePoint start_;
};

// Get current timestamp as nanoseconds since epoch
inline Timestamp now_ns() {
    return static_cast<Timestamp>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::high_resolution_clock::now().time_since_epoch())
            .count());
}

// Get current timestamp as microseconds since epoch
inline Timestamp now_us() {
    return static_cast<Timestamp>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::high_resolution_clock::now().time_since_epoch())
            .count());
}

}  // namespace hft

