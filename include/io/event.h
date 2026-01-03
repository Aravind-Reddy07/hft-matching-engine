#pragma once

#include <string>

#include "common/enums.h"
#include "common/types.h"

namespace hft {

// ============================================================================
// Event structure - represents an incoming order event from the feed
// ============================================================================
struct Event {
    SeqNum seq = 0;            // Sequence number for deterministic ordering
    Timestamp timestamp = 0;   // Event timestamp
    std::string symbol;        // Symbol name (will be mapped to SymbolId)
    SymbolId symbol_id = 0;    // Numeric symbol ID (populated by engine)
    EventType type = EventType::ADD;
    OrderId order_id = 0;
    Side side = Side::BUY;
    Price price = 0;           // Price in integer ticks
    Qty qty = 0;

    // Default constructor
    Event() = default;

    // Constructor for ADD events
    static Event make_add(SeqNum seq, Timestamp ts, const std::string& sym, OrderId id, Side side,
                          Price price, Qty qty) {
        Event e;
        e.seq = seq;
        e.timestamp = ts;
        e.symbol = sym;
        e.type = EventType::ADD;
        e.order_id = id;
        e.side = side;
        e.price = price;
        e.qty = qty;
        return e;
    }

    // Constructor for CANCEL events
    static Event make_cancel(SeqNum seq, Timestamp ts, const std::string& sym, OrderId id) {
        Event e;
        e.seq = seq;
        e.timestamp = ts;
        e.symbol = sym;
        e.type = EventType::CANCEL;
        e.order_id = id;
        return e;
    }

    // Constructor for MODIFY events
    static Event make_modify(SeqNum seq, Timestamp ts, const std::string& sym, OrderId id,
                             Side side, Price price, Qty qty) {
        Event e;
        e.seq = seq;
        e.timestamp = ts;
        e.symbol = sym;
        e.type = EventType::MODIFY;
        e.order_id = id;
        e.side = side;
        e.price = price;
        e.qty = qty;
        return e;
    }
};

// ============================================================================
// Trade structure - represents a matched trade
// ============================================================================
struct Trade {
    Timestamp timestamp = 0;
    SymbolId symbol_id = 0;
    std::string symbol;
    Price price = 0;
    Qty qty = 0;
    Side aggressor_side = Side::BUY;
    OrderId maker_order_id = 0;
    OrderId taker_order_id = 0;
    SeqNum seq = 0;  // Trade sequence number

    Trade() = default;

    Trade(Timestamp ts, SymbolId sym_id, const std::string& sym, Price p, Qty q, Side agg_side,
          OrderId maker_id, OrderId taker_id, SeqNum s = 0)
        : timestamp(ts),
          symbol_id(sym_id),
          symbol(sym),
          price(p),
          qty(q),
          aggressor_side(agg_side),
          maker_order_id(maker_id),
          taker_order_id(taker_id),
          seq(s) {}
};

// ============================================================================
// Level 1 (Top of Book) Update
// ============================================================================
struct L1Update {
    Timestamp timestamp = 0;
    SymbolId symbol_id = 0;
    std::string symbol;
    Price best_bid_price = INVALID_PRICE;
    Qty best_bid_qty = 0;
    Price best_ask_price = INVALID_PRICE;
    Qty best_ask_qty = 0;

    L1Update() = default;

    L1Update(Timestamp ts, SymbolId sym_id, const std::string& sym, Price bid_px, Qty bid_qty,
             Price ask_px, Qty ask_qty)
        : timestamp(ts),
          symbol_id(sym_id),
          symbol(sym),
          best_bid_price(bid_px),
          best_bid_qty(bid_qty),
          best_ask_price(ask_px),
          best_ask_qty(ask_qty) {}
};

// ============================================================================
// Sink interfaces for output
// ============================================================================
class ITradeSink {
public:
    virtual ~ITradeSink() = default;
    virtual void on_trade(const Trade& trade) = 0;
};

class IBookSink {
public:
    virtual ~IBookSink() = default;
    virtual void on_l1_update(const L1Update& update) = 0;
};

}  // namespace hft

