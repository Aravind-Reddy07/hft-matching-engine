#pragma once

#include <cassert>

#include "book/order.h"
#include "common/types.h"

namespace hft {

// ============================================================================
// PriceLevel - FIFO queue of orders at a specific price
// Uses intrusive doubly-linked list for O(1) insertion and removal
// ============================================================================
struct PriceLevel {
    Price price = 0;           // Price of this level
    Qty total_qty = 0;         // Sum of remaining qty of all orders at this level
    size_t order_count = 0;    // Number of orders at this level

    // Intrusive list head/tail pointers
    Order* head = nullptr;     // First order (front of queue)
    Order* tail = nullptr;     // Last order (back of queue)

    // ========================================================================
    // Constructors
    // ========================================================================
    PriceLevel() = default;

    explicit PriceLevel(Price p) : price(p) {}

    // ========================================================================
    // Queue operations - all O(1)
    // ========================================================================

    // Add order to back of FIFO queue
    void push_back(Order* order) {
        assert(order != nullptr);
        assert(order->price == price);

        order->level = this;
        order->prev = tail;
        order->next = nullptr;

        if (tail) {
            tail->next = order;
        } else {
            head = order;  // First order in queue
        }
        tail = order;

        total_qty += order->remaining_qty();
        ++order_count;
    }

    // Remove order from queue (works for any position)
    void remove(Order* order) {
        assert(order != nullptr);
        assert(order->level == this);

        // Update total quantity
        total_qty -= order->remaining_qty();
        --order_count;

        // Unlink from list
        if (order->prev) {
            order->prev->next = order->next;
        } else {
            head = order->next;  // Was first in queue
        }

        if (order->next) {
            order->next->prev = order->prev;
        } else {
            tail = order->prev;  // Was last in queue
        }

        // Clear order's level pointer
        order->prev = nullptr;
        order->next = nullptr;
        order->level = nullptr;
    }

    // Get front order without removing
    Order* front() const { return head; }

    // Pop front order from queue
    Order* pop_front() {
        if (!head) return nullptr;

        Order* order = head;
        remove(order);
        return order;
    }

    // ========================================================================
    // State queries
    // ========================================================================

    bool empty() const { return head == nullptr; }

    // Update quantity after a partial fill (doesn't remove order)
    void update_qty_after_fill(Qty filled_qty) {
        assert(total_qty >= filled_qty);
        total_qty -= filled_qty;
    }

    // ========================================================================
    // Validation (debug mode)
    // ========================================================================
#ifdef DEBUG
    bool validate() const {
        Qty computed_qty = 0;
        size_t computed_count = 0;
        Order* prev = nullptr;

        for (Order* order = head; order != nullptr; order = order->next) {
            // Check back pointer
            if (order->prev != prev) return false;
            // Check level pointer
            if (order->level != this) return false;
            // Check price
            if (order->price != price) return false;

            computed_qty += order->remaining_qty();
            ++computed_count;
            prev = order;
        }

        // Check tail
        if (tail != prev) return false;

        // Check totals
        if (computed_qty != total_qty) return false;
        if (computed_count != order_count) return false;

        return true;
    }
#endif
};

}  // namespace hft

