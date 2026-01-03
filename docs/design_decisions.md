# Design Decisions

This document explains the key design decisions made in implementing the HFT Matching Engine.

## 1. Integer Prices (Ticks)

**Decision**: Use `int64_t` for prices instead of `double`.

**Rationale**:
- **Determinism**: Floating-point arithmetic can produce different results on different hardware, compilers, or optimization levels
- **Speed**: Integer comparison is faster than floating-point comparison
- **Precision**: No accumulation of rounding errors
- **Industry Practice**: Real exchanges use fixed-point or integer tick prices

**Trade-off**: Requires conversion at input/output boundaries.

**Example**:
```cpp
// Price 101.25 with tick size 0.01 = 10125 ticks
Price price = 10125;  // Not 101.25
```

## 2. Pre-allocated Order Pool

**Decision**: Use a fixed-size pool of Order objects with a freelist allocator.

**Rationale**:
- **No heap allocation in hot path**: `new`/`delete` have unpredictable latency
- **Predictable memory layout**: Better cache behavior
- **No fragmentation**: Pool is contiguous
- **O(1) allocation**: Just pop from freelist

**Trade-off**: Must choose capacity upfront; pool exhaustion is a failure mode.

**Implementation**:
```cpp
class OrderPool {
    vector<Order> orders_;      // Pre-allocated
    vector<size_t> freelist_;   // Stack of free indices
    
    Order* allocate() {
        size_t idx = freelist_.back();
        freelist_.pop_back();
        return &orders_[idx];
    }
    
    void deallocate(Order* order) {
        freelist_.push_back(order->pool_index);
    }
};
```

## 3. Intrusive Doubly-Linked List for FIFO Queues

**Decision**: Orders contain `prev`/`next` pointers; PriceLevel has `head`/`tail`.

**Rationale**:
- **O(1) removal from any position**: Essential for cancel operations
- **No iterator invalidation**: Unlike `std::list` with external nodes
- **Cache-friendly traversal**: Orders are from contiguous pool
- **Zero allocation**: Pointers are part of Order struct

**Trade-off**: Orders can only be in one queue at a time.

**Alternative Considered**: `std::deque<Order*>` - rejected because removal from middle is O(n).

## 4. `std::map` for Price Levels

**Decision**: Use `std::map<Price, PriceLevel>` for bid/ask price level storage.

**Rationale**:
- **Ordered iteration**: Natural for walking through price levels
- **O(log n) operations**: Acceptable for number of price levels
- **Iterator stability**: Important during matching loop

**Trade-offs**:
- Tree nodes are scattered in memory (not cache-friendly)
- Higher constant factor than flat arrays

**Alternatives Considered**:
- `boost::container::flat_map`: Better cache locality but O(n) insert/delete
- Fixed array indexed by price: Fast but constrains price range
- Skip list: Similar complexity but more code

**Future Optimization**: For symbols with tight price ranges, a ring buffer indexed by price offset could provide O(1) operations.

## 5. Hash Map for Order Index

**Decision**: Use `std::unordered_map<OrderId, Order*>` for O(1) cancel/modify lookup.

**Rationale**:
- **O(1) average case**: Critical for cancel-heavy workloads
- **Direct pointer storage**: No additional indirection
- **Standard library**: Well-tested, portable

**Trade-off**: Worst-case O(n) on hash collision; unordered iteration.

## 6. Single-Threaded Matching Core

**Decision**: The matching engine is strictly single-threaded.

**Rationale**:
- **Determinism**: Multi-threaded matching has race conditions
- **Simplicity**: Easier to understand, test, and debug
- **Correctness**: Matches how real exchanges operate
- **Sufficient performance**: Single thread can handle millions of events/sec

**Trade-off**: Limited to single-core performance.

**Production Design**: Would use separate threads for:
- Feed parsing (multi-threaded if needed)
- Matching (single-threaded, this engine)
- Trade publishing (async I/O)

Lock-free SPSC queues between threads.

## 7. Modify as Cancel + Add

**Decision**: Price changes on modify result in cancel+add (losing time priority).

**Rationale**:
- **Industry standard**: Most exchanges work this way
- **Fair**: Prevents gaming by modifying to better price without losing queue position
- **Simple**: Reuses existing add/cancel logic

**Optimization**: Qty decrease only does not require cancel+add.

## 8. Callbacks for Output

**Decision**: Use `std::function` callbacks for trade and L1 output.

**Rationale**:
- **Decoupling**: Engine doesn't know about output destinations
- **Flexibility**: Can redirect to files, network, or in-memory buffers
- **Testing**: Easy to capture output in tests

**Trade-off**: Small overhead from std::function indirection.

**Alternative**: Interface classes (`ITradeSink`) - used in combination for type erasure.

## 9. Buffered Output (No I/O in Hot Path)

**Decision**: TradeLog and L1Log buffer outputs, flushing periodically.

**Rationale**:
- **Latency**: I/O in matching loop would dominate latency
- **Throughput**: Batched writes are more efficient
- **Determinism**: I/O timing doesn't affect matching

**Trade-off**: Trade loss risk if crash before flush.

**Production**: Would add write-ahead log or journal for durability.

## 10. CSV Input Format

**Decision**: Simple CSV for event input; binary optional.

**Rationale**:
- **Human readable**: Easy to create test cases
- **Debugging**: Can inspect input/output files
- **Simplicity**: No protocol complexity

**Trade-off**: Parsing overhead; not suitable for production feeds.

**Future**: Add binary format reader (ITCH-like) for realistic benchmarks.

## 11. Debug-Only Validation

**Decision**: Invariant checks compiled only in debug mode (`#ifdef DEBUG`).

**Rationale**:
- **Zero overhead in release**: No runtime cost
- **Comprehensive checking**: Can afford expensive validations
- **Early bug detection**: Fail fast during development

**Implementation**:
```cpp
#ifdef DEBUG
bool OrderBook::validate() const {
    // Check all invariants - O(n) or worse
    ...
}
#endif
```

## 12. Symbol as String with ID Mapping

**Decision**: Symbols are strings externally, mapped to `uint32_t` IDs internally.

**Rationale**:
- **Flexibility**: Accept any symbol format from input
- **Performance**: Integer comparison and hashing internally
- **Memory**: Fixed-size IDs in Order struct

**Trade-off**: String storage for mapping; one-time lookup cost per event.

## Summary Table

| Decision | Alternative | Why Chosen |
|----------|-------------|------------|
| Integer prices | Float | Determinism, speed |
| Order pool | new/delete | Predictable latency |
| Intrusive list | std::list | O(1) cancel |
| std::map levels | flat_map | Iterator stability |
| unordered_map index | std::map | O(1) lookup |
| Single-threaded | Multi-threaded | Determinism |
| Cancel+Add modify | In-place modify | Industry standard |
| Callbacks output | Direct I/O | Decoupling |
| Buffered I/O | Direct writes | Latency |
| CSV input | Binary only | Debugging ease |

