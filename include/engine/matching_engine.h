#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "book/order_book.h"
#include "book/order_pool.h"
#include "common/types.h"
#include "io/event.h"

namespace hft {

// ============================================================================
// MatchingEngine - Routes events to per-symbol order books
// Single-threaded for determinism
// ============================================================================
class MatchingEngine {
public:
    // ========================================================================
    // Constructor
    // ========================================================================
    explicit MatchingEngine(size_t pool_capacity = OrderPool::DEFAULT_CAPACITY);
    ~MatchingEngine() = default;

    // Non-copyable, non-movable
    MatchingEngine(const MatchingEngine&) = delete;
    MatchingEngine& operator=(const MatchingEngine&) = delete;
    MatchingEngine(MatchingEngine&&) = delete;
    MatchingEngine& operator=(MatchingEngine&&) = delete;

    // ========================================================================
    // Event processing
    // ========================================================================

    // Process a single event - main entry point
    void on_event(Event& event);

    // Process a batch of events
    void process_events(std::vector<Event>& events);

    // ========================================================================
    // Output sinks
    // ========================================================================
    void set_trade_sink(ITradeSink* sink) { trade_sink_ = sink; }
    void set_book_sink(IBookSink* sink) { book_sink_ = sink; }

    // ========================================================================
    // Symbol management
    // ========================================================================

    // Register a new symbol (returns symbol ID)
    SymbolId register_symbol(const std::string& symbol);

    // Get symbol ID (registers if not exists)
    SymbolId get_or_register_symbol(const std::string& symbol);

    // Get symbol name by ID
    const std::string& get_symbol_name(SymbolId id) const;

    // Check if symbol is registered
    bool has_symbol(const std::string& symbol) const;

    // Get number of registered symbols
    size_t symbol_count() const { return symbol_to_id_.size(); }

    // ========================================================================
    // Order book access
    // ========================================================================

    // Get order book for a symbol (returns nullptr if not found)
    OrderBook* get_book(SymbolId symbol_id);
    OrderBook* get_book(const std::string& symbol);
    const OrderBook* get_book(SymbolId symbol_id) const;

    // ========================================================================
    // State queries
    // ========================================================================

    // Get the order pool
    OrderPool& pool() { return pool_; }
    const OrderPool& pool() const { return pool_; }

    // Get all trades produced (if using internal collection)
    const std::vector<Trade>& trades() const { return trades_; }

    // Get all L1 updates produced (if using internal collection)
    const std::vector<L1Update>& l1_updates() const { return l1_updates_; }

    // Clear collected outputs
    void clear_outputs();

    // Statistics
    uint64_t events_processed() const { return events_processed_; }
    uint64_t trades_generated() const { return trades_generated_; }

    // ========================================================================
    // Internal collection mode (for testing/replay)
    // ========================================================================
    void enable_internal_collection(bool enable) { collect_internally_ = enable; }

private:
    // ========================================================================
    // Internal helpers
    // ========================================================================

    // Get or create order book for symbol
    OrderBook& get_or_create_book(SymbolId symbol_id, const std::string& symbol);

    // Handle trade output
    void on_trade(const Trade& trade);

    // Handle L1 update output
    void on_l1_update(const L1Update& update);

    // ========================================================================
    // Data members
    // ========================================================================

    // Memory pool for all orders
    OrderPool pool_;

    // Symbol registry
    std::unordered_map<std::string, SymbolId> symbol_to_id_;
    std::vector<std::string> id_to_symbol_;
    SymbolId next_symbol_id_ = 0;

    // Order books by symbol ID
    std::unordered_map<SymbolId, std::unique_ptr<OrderBook>> books_;

    // Output sinks
    ITradeSink* trade_sink_ = nullptr;
    IBookSink* book_sink_ = nullptr;

    // Internal collection for testing/replay
    bool collect_internally_ = true;
    std::vector<Trade> trades_;
    std::vector<L1Update> l1_updates_;

    // Global trade sequence counter (monotonic across all symbols)
    SeqNum trade_seq_ = 0;

    // Statistics
    uint64_t events_processed_ = 0;
    uint64_t trades_generated_ = 0;
};

}  // namespace hft

