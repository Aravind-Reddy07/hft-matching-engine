#pragma once

#include <cassert>
#include <cstddef>
#include <vector>

#include "book/order.h"
#include "common/types.h"

namespace hft {

// ============================================================================
// OrderPool - Fixed-capacity memory pool for Order objects
// Provides O(1) allocation and deallocation with no heap allocations in hot path
// Uses a freelist (stack) of available slot indices
// ============================================================================
class OrderPool {
public:
    // Default capacity - 1 million orders
    static constexpr size_t DEFAULT_CAPACITY = 1'000'000;

    explicit OrderPool(size_t capacity = DEFAULT_CAPACITY);
    ~OrderPool() = default;

    // Non-copyable, non-movable (owns the memory)
    OrderPool(const OrderPool&) = delete;
    OrderPool& operator=(const OrderPool&) = delete;
    OrderPool(OrderPool&&) = delete;
    OrderPool& operator=(OrderPool&&) = delete;

    // ========================================================================
    // Allocation
    // ========================================================================

    // Allocate a new order from the pool
    // Returns nullptr if pool is exhausted
    Order* allocate();

    // Allocate and initialize an order
    Order* allocate(OrderId id, SymbolId symbol_id, Side side, Price price, Qty qty,
                    Timestamp timestamp, SeqNum seq);

    // ========================================================================
    // Deallocation
    // ========================================================================

    // Return an order to the pool
    void deallocate(Order* order);

    // ========================================================================
    // Pool state queries
    // ========================================================================

    // Number of orders currently allocated
    size_t allocated_count() const { return capacity_ - free_count_; }

    // Number of free slots available
    size_t free_count() const { return free_count_; }

    // Total capacity
    size_t capacity() const { return capacity_; }

    // Check if pool is exhausted
    bool is_full() const { return free_count_ == 0; }

    // Check if pool is empty (no orders allocated)
    bool is_empty() const { return free_count_ == capacity_; }

    // ========================================================================
    // Direct access (for iteration/debugging)
    // ========================================================================

    // Get order by pool index
    Order* get(size_t index) {
        assert(index < capacity_);
        return &orders_[index];
    }

    const Order* get(size_t index) const {
        assert(index < capacity_);
        return &orders_[index];
    }

private:
    std::vector<Order> orders_;        // Pre-allocated order storage
    std::vector<size_t> freelist_;     // Stack of free slot indices
    size_t capacity_;                  // Total capacity
    size_t free_count_;                // Number of free slots
};

}  // namespace hft

