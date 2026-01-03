#include "book/order_pool.h"

#include <cassert>

namespace hft {

OrderPool::OrderPool(size_t capacity) : capacity_(capacity), free_count_(capacity) {
    // Pre-allocate all order slots
    orders_.resize(capacity);

    // Initialize each order's pool index
    for (size_t i = 0; i < capacity; ++i) {
        orders_[i].pool_index = i;
        orders_[i].in_use = false;
    }

    // Build freelist (stack of indices)
    // Push in reverse order so we allocate from index 0 first
    freelist_.reserve(capacity);
    for (size_t i = capacity; i > 0; --i) {
        freelist_.push_back(i - 1);
    }
}

Order* OrderPool::allocate() {
    if (free_count_ == 0) {
        return nullptr;  // Pool exhausted
    }

    // Pop from freelist
    size_t index = freelist_.back();
    freelist_.pop_back();
    --free_count_;

    Order* order = &orders_[index];
    order->reset();
    order->pool_index = index;
    order->in_use = true;

    return order;
}

Order* OrderPool::allocate(OrderId id, SymbolId symbol_id, Side side, Price price, Qty qty,
                           Timestamp timestamp, SeqNum seq) {
    Order* order = allocate();
    if (order) {
        order->init(id, symbol_id, side, price, qty, timestamp, seq);
    }
    return order;
}

void OrderPool::deallocate(Order* order) {
    assert(order != nullptr);
    assert(order->pool_index < capacity_);
    assert(order->in_use);
    assert(&orders_[order->pool_index] == order);  // Validate it's from this pool

    // Reset and return to freelist
    order->reset();
    freelist_.push_back(order->pool_index);
    ++free_count_;
}

}  // namespace hft

