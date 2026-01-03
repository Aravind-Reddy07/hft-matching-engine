#include "book/order_book.h"

#include <cassert>

namespace hft {

OrderBook::OrderBook(SymbolId symbol_id, const std::string& symbol, OrderPool& pool)
    : symbol_id_(symbol_id), symbol_(symbol), pool_(pool) {}

// ============================================================================
// Event handlers
// ============================================================================

void OrderBook::on_add(const Event& event) {
    // Allocate order from pool
    Order* order =
        pool_.allocate(event.order_id, symbol_id_, event.side, event.price, event.qty,
                       event.timestamp, event.seq);

    if (!order) {
        // Pool exhausted - in production, this would be an error condition
        return;
    }

    // Save best prices before matching
    Price old_best_bid = best_bid_price();
    Price old_best_ask = best_ask_price();

    // Attempt to match
    if (event.side == Side::BUY) {
        match_buy(order, event.timestamp);
    } else {
        match_sell(order, event.timestamp);
    }

    // If order still has remaining qty, add to book
    if (order->remaining_qty() > 0) {
        add_to_book(order);
    } else {
        // Order fully filled - return to pool
        pool_.deallocate(order);
    }

    // Check for L1 update
    check_and_emit_l1(old_best_bid, old_best_ask);
}

void OrderBook::on_cancel(const Event& event) {
    auto it = order_index_.find(event.order_id);
    if (it == order_index_.end()) {
        // Order not found - already filled or never existed
        return;
    }

    Order* order = it->second;
    Price old_best_bid = best_bid_price();
    Price old_best_ask = best_ask_price();

    // Remove from book
    remove_from_book(order);

    // Return to pool
    pool_.deallocate(order);

    // Check for L1 update
    check_and_emit_l1(old_best_bid, old_best_ask);
}

void OrderBook::on_modify(const Event& event) {
    auto it = order_index_.find(event.order_id);
    if (it == order_index_.end()) {
        // Order not found
        return;
    }

    Order* order = it->second;
    Price old_best_bid = best_bid_price();
    Price old_best_ask = best_ask_price();

    // Check if price is changing
    if (event.price != order->price) {
        // Price change = cancel + add (loses time priority)
        // First remove from book
        Side side = order->side;
        remove_from_book(order);
        pool_.deallocate(order);

        // Create new event for add
        Event add_event = event;
        add_event.type = EventType::ADD;
        add_event.side = side;

        // Process as new add
        on_add(add_event);
        return;
    }

    // Qty-only change
    if (event.qty < order->remaining_qty()) {
        // Reduce qty - allowed in place (keeps time priority)
        Qty reduction = order->remaining_qty() - event.qty;

        // Update order qty
        order->qty = order->filled_qty + event.qty;

        // Update level qty
        if (order->level) {
            order->level->total_qty -= reduction;
        }

        // Check for L1 update
        check_and_emit_l1(old_best_bid, old_best_ask);
    }
    // Note: qty increase would typically be treated as cancel+add too
    // For simplicity, we only support qty decrease here
}

// ============================================================================
// Book state queries
// ============================================================================

Price OrderBook::best_bid_price() const {
    if (bids_.empty()) return INVALID_PRICE;
    return bids_.begin()->first;
}

Qty OrderBook::best_bid_qty() const {
    if (bids_.empty()) return 0;
    return bids_.begin()->second.total_qty;
}

Price OrderBook::best_ask_price() const {
    if (asks_.empty()) return INVALID_PRICE;
    return asks_.begin()->first;
}

Qty OrderBook::best_ask_qty() const {
    if (asks_.empty()) return 0;
    return asks_.begin()->second.total_qty;
}

bool OrderBook::has_order(OrderId id) const {
    return order_index_.find(id) != order_index_.end();
}

Order* OrderBook::get_order(OrderId id) {
    auto it = order_index_.find(id);
    return it != order_index_.end() ? it->second : nullptr;
}

const Order* OrderBook::get_order(OrderId id) const {
    auto it = order_index_.find(id);
    return it != order_index_.end() ? it->second : nullptr;
}

L1Update OrderBook::get_l1() const {
    return L1Update(0, symbol_id_, symbol_, best_bid_price(), best_bid_qty(), best_ask_price(),
                    best_ask_qty());
}

// ============================================================================
// Internal matching logic
// ============================================================================

Qty OrderBook::match_buy(Order* order, Timestamp ts) {
    Qty total_matched = 0;

    // Match against asks (sorted lowest first)
    while (order->remaining_qty() > 0 && !asks_.empty()) {
        auto& [ask_price, level] = *asks_.begin();

        // Check if we can match (buy price >= ask price)
        if (order->price < ask_price) {
            break;  // No more matching possible
        }

        // Match against orders at this level (FIFO)
        while (order->remaining_qty() > 0 && !level.empty()) {
            Order* maker = level.front();
            Qty match_qty = std::min(order->remaining_qty(), maker->remaining_qty());

            // Apply fills
            order->fill(match_qty);
            maker->fill(match_qty);
            level.update_qty_after_fill(match_qty);
            total_matched += match_qty;

            // Emit trade
            emit_trade(ts, ask_price, match_qty, Side::BUY, maker->id, order->id);

            // Remove fully filled maker
            if (maker->is_filled()) {
                level.remove(maker);
                order_index_.erase(maker->id);
                pool_.deallocate(maker);
            }
        }

        // Remove empty level
        if (level.empty()) {
            asks_.erase(asks_.begin());
        }
    }

    return total_matched;
}

Qty OrderBook::match_sell(Order* order, Timestamp ts) {
    Qty total_matched = 0;

    // Match against bids (sorted highest first due to greater<> comparator)
    while (order->remaining_qty() > 0 && !bids_.empty()) {
        auto& [bid_price, level] = *bids_.begin();

        // Check if we can match (sell price <= bid price)
        if (order->price > bid_price) {
            break;  // No more matching possible
        }

        // Match against orders at this level (FIFO)
        while (order->remaining_qty() > 0 && !level.empty()) {
            Order* maker = level.front();
            Qty match_qty = std::min(order->remaining_qty(), maker->remaining_qty());

            // Apply fills
            order->fill(match_qty);
            maker->fill(match_qty);
            level.update_qty_after_fill(match_qty);
            total_matched += match_qty;

            // Emit trade
            emit_trade(ts, bid_price, match_qty, Side::SELL, maker->id, order->id);

            // Remove fully filled maker
            if (maker->is_filled()) {
                level.remove(maker);
                order_index_.erase(maker->id);
                pool_.deallocate(maker);
            }
        }

        // Remove empty level
        if (level.empty()) {
            bids_.erase(bids_.begin());
        }
    }

    return total_matched;
}

void OrderBook::add_to_book(Order* order) {
    if (order->side == Side::BUY) {
        auto& level = bids_[order->price];
        if (level.price == 0) {
            level.price = order->price;
        }
        level.push_back(order);
    } else {
        auto& level = asks_[order->price];
        if (level.price == 0) {
            level.price = order->price;
        }
        level.push_back(order);
    }

    order_index_[order->id] = order;
}

void OrderBook::remove_from_book(Order* order) {
    if (!order->level) {
        // Order not in book
        order_index_.erase(order->id);
        return;
    }

    Price price = order->price;
    Side side = order->side;
    PriceLevel* level = order->level;

    // Remove from level
    level->remove(order);

    // Remove from index
    order_index_.erase(order->id);

    // Cleanup empty level
    cleanup_level(side, price);
}

void OrderBook::cleanup_level(Side side, Price price) {
    if (side == Side::BUY) {
        auto it = bids_.find(price);
        if (it != bids_.end() && it->second.empty()) {
            bids_.erase(it);
        }
    } else {
        auto it = asks_.find(price);
        if (it != asks_.end() && it->second.empty()) {
            asks_.erase(it);
        }
    }
}

void OrderBook::check_and_emit_l1(Price old_best_bid, Price old_best_ask) {
    if (!l1_callback_) return;

    Price new_best_bid = best_bid_price();
    Price new_best_ask = best_ask_price();

    // Only emit if top of book changed
    if (new_best_bid != old_best_bid || new_best_ask != old_best_ask) {
        l1_callback_(get_l1());
    }
}

void OrderBook::emit_trade(Timestamp ts, Price price, Qty qty, Side aggressor_side,
                           OrderId maker_id, OrderId taker_id) {
    if (trade_callback_) {
        // Sequence will be assigned by MatchingEngine for global monotonicity
        trade_callback_(
            Trade(ts, symbol_id_, symbol_, price, qty, aggressor_side, maker_id, taker_id, 0));
    }
}

// ============================================================================
// Validation (debug mode)
// ============================================================================

#ifdef DEBUG
bool OrderBook::validate() const {
    // Check: every order in index exists in book
    for (const auto& [id, order] : order_index_) {
        if (!order) return false;
        if (order->id != id) return false;
        if (!order->level) return false;
        if (order->symbol_id != symbol_id_) return false;
    }

    // Check: best bid < best ask (unless one side empty)
    if (!bids_.empty() && !asks_.empty()) {
        if (best_bid_price() >= best_ask_price()) return false;
    }

    // Check: no negative quantities
    for (const auto& [price, level] : bids_) {
        if (!level.validate()) return false;
    }
    for (const auto& [price, level] : asks_) {
        if (!level.validate()) return false;
    }

    return true;
}
#endif

}  // namespace hft

