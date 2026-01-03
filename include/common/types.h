#pragma once

#include <cstdint>
#include <limits>

namespace hft {

// ============================================================================
// Core type aliases for the matching engine
// All prices are in integer ticks to ensure determinism (no floating point)
// ============================================================================

using OrderId = uint64_t;
using SymbolId = uint32_t;
using Price = int64_t;      // Signed to support negative tick values if needed
using Qty = uint32_t;
using Timestamp = uint64_t; // Nanoseconds or microseconds from epoch
using SeqNum = uint64_t;    // Sequence number for deterministic ordering

// Invalid/sentinel values
constexpr OrderId INVALID_ORDER_ID = 0;
constexpr SymbolId INVALID_SYMBOL_ID = std::numeric_limits<SymbolId>::max();
constexpr Price INVALID_PRICE = std::numeric_limits<Price>::max();
constexpr Price MIN_PRICE = std::numeric_limits<Price>::min();
constexpr Price MAX_PRICE = std::numeric_limits<Price>::max() - 1;

// ============================================================================
// Price conversion utilities
// ============================================================================

// Convert decimal price to ticks (e.g., 101.25 with tick_size=0.01 -> 10125)
constexpr Price price_to_ticks(double price, double tick_size = 0.01) {
    return static_cast<Price>(price / tick_size + 0.5);
}

// Convert ticks back to decimal price
constexpr double ticks_to_price(Price ticks, double tick_size = 0.01) {
    return static_cast<double>(ticks) * tick_size;
}

}  // namespace hft

