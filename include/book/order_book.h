#pragma once

#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "book/order.h"
#include "book/order_pool.h"
#include "book/price_level.h"
#include "common/enums.h"
#include "common/types.h"
#include "io/event.h"

namespace hft {

// ============================================================================
// OrderBook - Per-symbol order book with price-time priority matching
// ============================================================================
class OrderBook {
public:
    // Callback types for trade and book updates
    using TradeCallback = std::function<void(const Trade&)>;
    using L1Callback = std::function<void(const L1Update&)>;

    // ========================================================================
    // Constructor
    // ========================================================================
    OrderBook(SymbolId symbol_id, const std::string& symbol, OrderPool& pool);
    ~OrderBook() = default;

    // Non-copyable
    OrderBook(const OrderBook&) = delete;
    OrderBook& operator=(const OrderBook&) = delete;

    // Movable
    OrderBook(OrderBook&&) = default;
    OrderBook& operator=(OrderBook&&) = default;

    // ========================================================================
    // Event handlers
    // ========================================================================
    void on_add(const Event& event);
    void on_cancel(const Event& event);
    void on_modify(const Event& event);

    // ========================================================================
    // Callbacks
    // ========================================================================
    void set_trade_callback(TradeCallback cb) { trade_callback_ = std::move(cb); }
    void set_l1_callback(L1Callback cb) { l1_callback_ = std::move(cb); }

    // ========================================================================
    // Book state queries
    // ========================================================================

    // Best bid price (highest bid), returns INVALID_PRICE if no bids
    Price best_bid_price() const;
    Qty best_bid_qty() const;

    // Best ask price (lowest ask), returns INVALID_PRICE if no asks
    Price best_ask_price() const;
    Qty best_ask_qty() const;

    // Check if order exists
    bool has_order(OrderId id) const;

    // Get order by ID (returns nullptr if not found)
    Order* get_order(OrderId id);
    const Order* get_order(OrderId id) const;

    // Get current L1 snapshot
    L1Update get_l1() const;

    // Symbol info
    SymbolId symbol_id() const { return symbol_id_; }
    const std::string& symbol() const { return symbol_; }

    // Book depth
    size_t bid_level_count() const { return bids_.size(); }
    size_t ask_level_count() const { return asks_.size(); }
    size_t total_order_count() const { return order_index_.size(); }

    // ========================================================================
    // Validation (debug mode)
    // ========================================================================
#ifdef DEBUG
    bool validate() const;
#endif

private:
    // ========================================================================
    // Internal matching logic
    // ========================================================================

    // Match incoming buy order against asks
    Qty match_buy(Order* order, Timestamp ts);

    // Match incoming sell order against bids
    Qty match_sell(Order* order, Timestamp ts);

    // Add remaining order to book
    void add_to_book(Order* order);

    // Remove order from book
    void remove_from_book(Order* order);

    // Remove empty price levels
    void cleanup_level(Side side, Price price);

    // Emit L1 update if top of book changed
    void check_and_emit_l1(Price old_best_bid, Price old_best_ask);

    // Generate trade record
    void emit_trade(Timestamp ts, Price price, Qty qty, Side aggressor_side, OrderId maker_id,
                    OrderId taker_id);

    // ========================================================================
    // Data members
    // ========================================================================

    SymbolId symbol_id_;
    std::string symbol_;
    OrderPool& pool_;

    // Price levels: map price -> PriceLevel
    // For bids: we want highest price first, so we use greater<> comparator
    // For asks: we want lowest price first, so we use default less<> comparator
    std::map<Price, PriceLevel, std::greater<Price>> bids_;  // Highest first
    std::map<Price, PriceLevel> asks_;                       // Lowest first

    // O(1) order lookup by ID
    std::unordered_map<OrderId, Order*> order_index_;

    // Callbacks
    TradeCallback trade_callback_;
    L1Callback l1_callback_;
};

}  // namespace hft

