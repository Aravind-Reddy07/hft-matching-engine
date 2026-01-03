# Architecture Overview

## System Architecture

The HFT Matching Engine is designed as a single-threaded, deterministic order matching system. The architecture prioritizes:

1. **Correctness**: Exact price-time priority matching
2. **Determinism**: Reproducible results from the same input
3. **Performance**: Minimal latency, maximum throughput
4. **Testability**: Clear interfaces and invariants

## Component Diagram

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                              REPLAY DRIVER (main.cpp)                        │
│  ┌─────────────┐                                           ┌──────────────┐ │
│  │ CSV Reader  │ ──reads──> Events ──feeds──> Engine ──>   │ Trade Log    │ │
│  └─────────────┘                                           │ L1 Log       │ │
│                                                            └──────────────┘ │
└─────────────────────────────────────────────────────────────────────────────┘
                                      │
                                      ▼
┌─────────────────────────────────────────────────────────────────────────────┐
│                           MATCHING ENGINE                                    │
│                                                                              │
│  ┌──────────────────────────────────────────────────────────────────────┐   │
│  │                         Symbol Registry                               │   │
│  │  symbol_to_id_: unordered_map<string, SymbolId>                      │   │
│  │  id_to_symbol_: vector<string>                                        │   │
│  └──────────────────────────────────────────────────────────────────────┘   │
│                                      │                                       │
│  ┌───────────────────────────────────┼───────────────────────────────────┐  │
│  │                     Order Books (per symbol)                          │  │
│  │                                                                        │  │
│  │  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐                   │  │
│  │  │  OrderBook  │  │  OrderBook  │  │  OrderBook  │  ...              │  │
│  │  │    FOO      │  │    BAR      │  │    BAZ      │                   │  │
│  │  └─────────────┘  └─────────────┘  └─────────────┘                   │  │
│  └────────────────────────────────────────────────────────────────────────┘  │
│                                                                              │
│  ┌──────────────────────────────────────────────────────────────────────┐   │
│  │                         Order Pool                                    │   │
│  │  Shared across all books - pre-allocated Order objects               │   │
│  └──────────────────────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Order Book Structure

Each OrderBook maintains:

```
OrderBook
│
├── bids_: map<Price, PriceLevel, greater<Price>>
│   │      Sorted by descending price (best bid = highest price)
│   │
│   ├── PriceLevel @ 105  ──> Order ↔ Order ↔ Order (FIFO queue)
│   ├── PriceLevel @ 104
│   └── PriceLevel @ 103
│
├── asks_: map<Price, PriceLevel>
│   │      Sorted by ascending price (best ask = lowest price)
│   │
│   ├── PriceLevel @ 106  ──> Order ↔ Order (FIFO queue)
│   ├── PriceLevel @ 107
│   └── PriceLevel @ 108
│
└── order_index_: unordered_map<OrderId, Order*>
           O(1) lookup for cancel/modify operations
```

## Data Flow

### Add Order Flow

```
Event(ADD) 
    │
    ▼
MatchingEngine.on_event()
    │
    ├── Resolve symbol to SymbolId
    ├── Get or create OrderBook
    │
    ▼
OrderBook.on_add()
    │
    ├── Allocate Order from pool
    ├── Check for crossing (can we match?)
    │   │
    │   ├── YES: match_buy() or match_sell()
    │   │         │
    │   │         ├── Walk opposing price levels
    │   │         ├── Match FIFO at each level
    │   │         ├── Generate Trade records
    │   │         └── Remove filled orders
    │   │
    │   └── NO: Add remaining qty to book
    │           │
    │           ├── Insert into price level FIFO
    │           └── Add to order_index
    │
    └── Emit L1 update if top-of-book changed
```

### Cancel Order Flow

```
Event(CANCEL)
    │
    ▼
MatchingEngine.on_event()
    │
    ▼
OrderBook.on_cancel()
    │
    ├── Lookup in order_index O(1)
    │
    ├── FOUND:
    │   ├── Remove from PriceLevel.queue O(1) via intrusive list
    │   ├── Remove from order_index
    │   ├── Return Order to pool
    │   └── Cleanup empty price level
    │
    └── NOT FOUND: No-op (already filled or never existed)
```

## Memory Layout

### Order Pool

```
┌─────────────────────────────────────────────────────────────┐
│                      OrderPool                               │
│                                                              │
│  orders_: vector<Order>  [Pre-allocated, fixed size]        │
│  ┌─────┬─────┬─────┬─────┬─────┬─────┬─────┬─────┐         │
│  │  0  │  1  │  2  │  3  │  4  │  5  │ ... │ N-1 │         │
│  └─────┴─────┴─────┴─────┴─────┴─────┴─────┴─────┘         │
│    ▲           ▲     ▲     ▲     ▲                          │
│    │           │     │     │     │                          │
│  in_use    in_use  free  in_use  free                       │
│                                                              │
│  freelist_: vector<size_t>  [Stack of free indices]         │
│  ┌───┬───┬───┐                                              │
│  │ 4 │ 2 │...│  ← pop to allocate, push to deallocate      │
│  └───┴───┴───┘                                              │
└─────────────────────────────────────────────────────────────┘
```

### Intrusive FIFO List

```
PriceLevel (price = 100)
│
├── head ─────┐
│             ▼
│      ┌─────────────┐     ┌─────────────┐     ┌─────────────┐
│      │   Order A   │ ◄──►│   Order B   │ ◄──►│   Order C   │
│      │  id=1001    │     │  id=1002    │     │  id=1003    │
│      │  qty=50     │     │  qty=30     │     │  qty=20     │
│      │  prev=null  │     │  prev=A     │     │  prev=B     │
│      │  next=B     │     │  next=C     │     │  next=null  │
│      │  level=this │     │  level=this │     │  level=this │
│      └─────────────┘     └─────────────┘     └─────────────┘
│                                                      ▲
└── tail ──────────────────────────────────────────────┘

total_qty = 100 (50 + 30 + 20)
order_count = 3
```

## Matching Algorithm

### Buy Order Matching (match_buy)

```
while (remaining_qty > 0 && !asks_.empty()):
    best_ask_level = asks_.begin()
    
    if (order.price < best_ask_level.price):
        break  # No more crossing possible
    
    while (remaining_qty > 0 && !best_ask_level.empty()):
        maker = best_ask_level.front()
        match_qty = min(remaining_qty, maker.remaining_qty)
        
        # Apply fills
        order.fill(match_qty)
        maker.fill(match_qty)
        
        # Emit trade at maker's price
        emit_trade(price=maker.price, qty=match_qty, 
                   aggressor=BUY, maker=maker.id, taker=order.id)
        
        if maker.is_filled():
            remove(maker)
            deallocate(maker)
    
    if best_ask_level.empty():
        asks_.erase(best_ask_level)
```

### Sell Order Matching (match_sell)

Same algorithm but against bids (highest first).

## Thread Safety

This implementation is **intentionally single-threaded** for the matching core:

- **Determinism**: Multi-threaded matching introduces race conditions
- **Simplicity**: Easier to reason about and test
- **Correctness**: Matches real exchange behavior

In production systems, threading would be:
- **Feed thread**: Parse incoming messages
- **Matching thread**: Single-threaded core (this implementation)
- **Output thread**: Write trades, publish updates

Communication between threads via lock-free SPSC queues.

## Error Handling

The engine follows a "fail-silent" approach for invalid operations:

- **Cancel unknown order**: Ignored (order may have already filled)
- **Modify unknown order**: Ignored
- **Pool exhaustion**: Returns nullptr (caller should handle)

In production, these would be logged and potentially trigger alerts.

## Extensibility Points

1. **Binary Feed**: Implement `IBinaryReader` interface
2. **Order Types**: Add IOC, FOK, etc. to matching logic
3. **L2 Publishing**: Extend `IBookSink` for depth updates
4. **Persistence**: Add order/trade journal
5. **Network Output**: Implement async trade publisher

