#pragma once

#include <cstddef>

#include "common/enums.h"
#include "common/types.h"

namespace hft {

// Forward declaration
struct PriceLevel;

// ============================================================================
// Order structure with intrusive list pointers
// Designed for O(1) insertion and removal within a price level's FIFO queue
// ============================================================================
struct Order {
    // Core order fields
    OrderId id = INVALID_ORDER_ID;
    SymbolId symbol_id = INVALID_SYMBOL_ID;
    Side side = Side::BUY;
    Price price = 0;
    Qty qty = 0;
    Qty filled_qty = 0;
    Timestamp timestamp = 0;
    SeqNum seq = 0;
    OrderStatus status = OrderStatus::NEW;

    // Intrusive doubly-linked list pointers for FIFO queue within price level
    Order* prev = nullptr;
    Order* next = nullptr;

    // Pointer to the price level this order belongs to (for O(1) level access)
    PriceLevel* level = nullptr;

    // Pool management
    size_t pool_index = 0;  // Index in the order pool
    bool in_use = false;    // Whether this order slot is currently allocated

    // ========================================================================
    // Accessors
    // ========================================================================

    // Remaining quantity available to fill
    Qty remaining_qty() const { return qty - filled_qty; }

    // Check if order is fully filled
    bool is_filled() const { return filled_qty >= qty; }

    // Check if order has any fills
    bool is_partially_filled() const { return filled_qty > 0 && filled_qty < qty; }

    // ========================================================================
    // Reset for pool reuse
    // ========================================================================
    void reset() {
        id = INVALID_ORDER_ID;
        symbol_id = INVALID_SYMBOL_ID;
        side = Side::BUY;
        price = 0;
        qty = 0;
        filled_qty = 0;
        timestamp = 0;
        seq = 0;
        status = OrderStatus::NEW;
        prev = nullptr;
        next = nullptr;
        level = nullptr;
        in_use = false;
    }

    // ========================================================================
    // Initialize from event data
    // ========================================================================
    void init(OrderId order_id, SymbolId sym_id, Side s, Price p, Qty q, Timestamp ts, SeqNum sn) {
        id = order_id;
        symbol_id = sym_id;
        side = s;
        price = p;
        qty = q;
        filled_qty = 0;
        timestamp = ts;
        seq = sn;
        status = OrderStatus::NEW;
        prev = nullptr;
        next = nullptr;
        level = nullptr;
        in_use = true;
    }

    // ========================================================================
    // Apply a fill
    // ========================================================================
    void fill(Qty fill_qty) {
        filled_qty += fill_qty;
        if (filled_qty >= qty) {
            status = OrderStatus::FILLED;
        } else {
            status = OrderStatus::PARTIALLY_FILLED;
        }
    }
};

}  // namespace hft

