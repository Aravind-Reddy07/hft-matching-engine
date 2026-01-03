#include "engine/matching_engine.h"

#include <algorithm>
#include <cassert>

namespace hft {

MatchingEngine::MatchingEngine(size_t pool_capacity) : pool_(pool_capacity) {}

// ============================================================================
// Event processing
// ============================================================================

void MatchingEngine::on_event(Event& event) {
    // Resolve symbol to ID
    event.symbol_id = get_or_register_symbol(event.symbol);

    // Get or create order book
    OrderBook& book = get_or_create_book(event.symbol_id, event.symbol);

    // Route to appropriate handler
    switch (event.type) {
        case EventType::ADD:
            book.on_add(event);
            break;
        case EventType::CANCEL:
            book.on_cancel(event);
            break;
        case EventType::MODIFY:
            book.on_modify(event);
            break;
    }

    ++events_processed_;
}

void MatchingEngine::process_events(std::vector<Event>& events) {
    for (auto& event : events) {
        on_event(event);
    }
}

// ============================================================================
// Symbol management
// ============================================================================

SymbolId MatchingEngine::register_symbol(const std::string& symbol) {
    auto it = symbol_to_id_.find(symbol);
    if (it != symbol_to_id_.end()) {
        return it->second;  // Already registered
    }

    SymbolId id = next_symbol_id_++;
    symbol_to_id_[symbol] = id;
    id_to_symbol_.push_back(symbol);

    return id;
}

SymbolId MatchingEngine::get_or_register_symbol(const std::string& symbol) {
    return register_symbol(symbol);
}

const std::string& MatchingEngine::get_symbol_name(SymbolId id) const {
    static const std::string empty;
    if (id >= id_to_symbol_.size()) return empty;
    return id_to_symbol_[id];
}

bool MatchingEngine::has_symbol(const std::string& symbol) const {
    return symbol_to_id_.find(symbol) != symbol_to_id_.end();
}

// ============================================================================
// Order book access
// ============================================================================

OrderBook* MatchingEngine::get_book(SymbolId symbol_id) {
    auto it = books_.find(symbol_id);
    return it != books_.end() ? it->second.get() : nullptr;
}

OrderBook* MatchingEngine::get_book(const std::string& symbol) {
    auto it = symbol_to_id_.find(symbol);
    if (it == symbol_to_id_.end()) return nullptr;
    return get_book(it->second);
}

const OrderBook* MatchingEngine::get_book(SymbolId symbol_id) const {
    auto it = books_.find(symbol_id);
    return it != books_.end() ? it->second.get() : nullptr;
}

// ============================================================================
// Internal helpers
// ============================================================================

OrderBook& MatchingEngine::get_or_create_book(SymbolId symbol_id, const std::string& symbol) {
    auto it = books_.find(symbol_id);
    if (it != books_.end()) {
        return *it->second;
    }

    // Create new book
    auto book = std::make_unique<OrderBook>(symbol_id, symbol, pool_);

    // Set up callbacks
    book->set_trade_callback([this](const Trade& trade) { on_trade(trade); });
    book->set_l1_callback([this](const L1Update& update) { on_l1_update(update); });

    auto& ref = *book;
    books_[symbol_id] = std::move(book);

    return ref;
}

void MatchingEngine::on_trade(const Trade& trade) {
    ++trades_generated_;

    // Assign global monotonic trade sequence
    Trade sequenced_trade = trade;
    sequenced_trade.seq = ++trade_seq_;

    // Send to external sink if set
    if (trade_sink_) {
        trade_sink_->on_trade(sequenced_trade);
    }

    // Collect internally if enabled
    if (collect_internally_) {
        trades_.push_back(sequenced_trade);
    }
}

void MatchingEngine::on_l1_update(const L1Update& update) {
    // Send to external sink if set
    if (book_sink_) {
        book_sink_->on_l1_update(update);
    }

    // Collect internally if enabled
    if (collect_internally_) {
        l1_updates_.push_back(update);
    }
}

void MatchingEngine::clear_outputs() {
    trades_.clear();
    l1_updates_.clear();
}

}  // namespace hft

