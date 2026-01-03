# System Invariants

This document specifies the invariants that must hold for the matching engine to be correct. These are enforced by debug-mode validation and tested extensively.

## Order Pool Invariants

### INV-POOL-1: Allocation Count
```
pool.allocated_count() + pool.free_count() == pool.capacity()
```
The sum of allocated and free slots always equals total capacity.

### INV-POOL-2: Freelist Consistency
```
For all idx in freelist: orders[idx].in_use == false
For all allocated Order*: order->in_use == true
```
Freelist only contains indices to unused order slots.

### INV-POOL-3: Pool Index Validity
```
For all Order* from pool: order->pool_index < capacity
                          &orders[order->pool_index] == order
```
Every order's pool_index correctly identifies its slot.

## Price Level Invariants

### INV-LEVEL-1: Total Quantity
```
level.total_qty == sum(order.remaining_qty() for order in level)
```
The cached total quantity equals the sum of all order quantities.

### INV-LEVEL-2: Order Count
```
level.order_count == count of orders in level.head→tail chain
```
The order count matches the actual linked list length.

### INV-LEVEL-3: Price Consistency
```
For all Order* in level: order->price == level.price
```
All orders at a price level have matching prices.

### INV-LEVEL-4: Back Pointer
```
For all Order* in level: order->level == &level
```
Orders know which level they belong to.

### INV-LEVEL-5: Doubly-Linked List
```
head->prev == nullptr
tail->next == nullptr
For all Order* o in middle: o->prev->next == o && o->next->prev == o
```
The linked list is properly connected.

### INV-LEVEL-6: Empty State
```
(level.empty()) <=> (level.head == nullptr && level.tail == nullptr)
                <=> (level.order_count == 0)
                <=> (level.total_qty == 0)
```
Empty state is consistent across all indicators.

## Order Book Invariants

### INV-BOOK-1: No Crossed Book
```
If !bids.empty() && !asks.empty():
    best_bid_price() < best_ask_price()
```
The book cannot have bids >= asks (would have matched).

### INV-BOOK-2: Index Completeness
```
For all Order* in any level: order_index.contains(order->id)
                             order_index[order->id] == order
```
Every resting order is in the index.

### INV-BOOK-3: Index Exclusivity
```
For all (id, ptr) in order_index: ptr is in exactly one price level
```
Orders cannot exist in multiple places.

### INV-BOOK-4: Symbol Consistency
```
For all Order* in book: order->symbol_id == book.symbol_id()
```
All orders belong to this book's symbol.

### INV-BOOK-5: No Empty Levels
```
For all levels in bids/asks: !level.empty()
```
Empty price levels are removed immediately.

### INV-BOOK-6: Non-Negative Quantities
```
For all orders: order->qty >= 0
                order->filled_qty >= 0
                order->remaining_qty() >= 0
For all levels: level.total_qty >= 0
```
No negative quantities anywhere.

### INV-BOOK-7: Fill Validity
```
For all orders: order->filled_qty <= order->qty
```
Cannot be overfilled.

### INV-BOOK-8: Bid Ordering
```
For any two adjacent levels in bids: level1.price > level2.price
```
Bids are in descending price order (best = highest first).

### INV-BOOK-9: Ask Ordering
```
For any two adjacent levels in asks: level1.price < level2.price
```
Asks are in ascending price order (best = lowest first).

## Matching Engine Invariants

### INV-ENGINE-1: Symbol Registry
```
For all (name, id) in symbol_to_id:
    id < id_to_symbol.size()
    id_to_symbol[id] == name
```
Symbol mapping is bidirectional and consistent.

### INV-ENGINE-2: Book Existence
```
For all SymbolId with registered symbol:
    books.contains(id) => book.symbol_id() == id
```
Book symbol IDs match their registry.

### INV-ENGINE-3: Shared Pool
```
For all orders in all books: order comes from engine.pool()
```
All orders use the engine's shared pool.

## Trade Output Invariants

### INV-TRADE-1: Price Validity
```
For all trades: trade.price is a valid price (not INVALID_PRICE)
```

### INV-TRADE-2: Quantity Validity
```
For all trades: trade.qty > 0
```
No zero-quantity trades.

### INV-TRADE-3: Order References
```
For all trades: maker_order_id != taker_order_id
```
An order cannot trade with itself.

### INV-TRADE-4: Trade Price
```
For BUY aggressor: trade.price == resting ask price
For SELL aggressor: trade.price == resting bid price
```
Trade occurs at the resting (maker) order's price.

### INV-TRADE-5: Sequence Monotonicity
```
For trades t1, t2: if t1 generated before t2, then t1.seq < t2.seq
```
Trade sequence numbers are strictly increasing.

## FIFO Invariants

### INV-FIFO-1: Time Priority
```
For orders A, B at same price where A arrived before B:
    A is matched before B (if both present when aggressor arrives)
```
Earlier orders have priority at the same price level.

### INV-FIFO-2: Modify Loses Priority
```
If order A modifies price from P1 to P2:
    A is at the back of P2's queue (loses time priority)
```
Price modification resets queue position.

## Determinism Invariants

### INV-DET-1: Reproducibility
```
For event sequence E:
    process(E) -> Trades T, Book State B
    process(E) -> Trades T', Book State B'
    T == T' && B == B'
```
Same input always produces same output.

### INV-DET-2: Sequence Ordering
```
Events are processed in sequence number order
```
File order determines processing order.

## Validation Functions

Debug-mode validation is implemented for key invariants:

```cpp
#ifdef DEBUG
// Order Book validation
bool OrderBook::validate() const {
    // INV-BOOK-1: No crossed book
    if (!bids_.empty() && !asks_.empty()) {
        if (best_bid_price() >= best_ask_price()) return false;
    }
    
    // INV-BOOK-2, INV-BOOK-3: Index consistency
    for (const auto& [id, order] : order_index_) {
        if (!order || order->id != id) return false;
        if (!order->level) return false;
    }
    
    // INV-BOOK-5: No empty levels, price consistency
    for (const auto& [price, level] : bids_) {
        if (level.empty()) return false;
        if (!level.validate()) return false;
    }
    // ... and asks
    
    return true;
}

// Price Level validation
bool PriceLevel::validate() const {
    Qty computed_qty = 0;
    size_t computed_count = 0;
    Order* prev = nullptr;
    
    for (Order* order = head; order; order = order->next) {
        // INV-LEVEL-5: Doubly-linked list
        if (order->prev != prev) return false;
        // INV-LEVEL-3: Price consistency
        if (order->price != price) return false;
        // INV-LEVEL-4: Back pointer
        if (order->level != this) return false;
        
        computed_qty += order->remaining_qty();
        ++computed_count;
        prev = order;
    }
    
    // INV-LEVEL-1, INV-LEVEL-2
    if (computed_qty != total_qty) return false;
    if (computed_count != order_count) return false;
    
    return true;
}
#endif
```

## Testing Strategy

1. **Unit Tests**: Test each invariant directly with specific scenarios
2. **Property Tests**: Random event sequences verified after each step
3. **Stress Tests**: High-volume random operations checking invariants
4. **Replay Tests**: Known input → expected output verification

