#include <gtest/gtest.h>

#include <vector>

#include "engine/matching_engine.h"
#include "io/csv_reader.h"

using namespace hft;

class MatchingEngineTest : public ::testing::Test {
protected:
    void SetUp() override {
        engine = std::make_unique<MatchingEngine>(10000);
        engine->enable_internal_collection(true);
    }

    std::unique_ptr<MatchingEngine> engine;
};

// ============================================================================
// Symbol Management Tests
// ============================================================================

TEST_F(MatchingEngineTest, RegisterSymbol) {
    SymbolId id1 = engine->register_symbol("FOO");
    SymbolId id2 = engine->register_symbol("BAR");
    SymbolId id3 = engine->register_symbol("FOO");  // Duplicate

    EXPECT_EQ(id1, 0);
    EXPECT_EQ(id2, 1);
    EXPECT_EQ(id3, 0);  // Same as first registration
    EXPECT_EQ(engine->symbol_count(), 2);
}

TEST_F(MatchingEngineTest, GetSymbolName) {
    engine->register_symbol("FOO");
    engine->register_symbol("BAR");

    EXPECT_EQ(engine->get_symbol_name(0), "FOO");
    EXPECT_EQ(engine->get_symbol_name(1), "BAR");
    EXPECT_EQ(engine->get_symbol_name(999), "");  // Invalid
}

// ============================================================================
// Event Routing Tests
// ============================================================================

TEST_F(MatchingEngineTest, EventRoutingToCorrectBook) {
    Event e1 = Event::make_add(1, 1000, "FOO", 1, Side::BUY, 100, 50);
    Event e2 = Event::make_add(2, 1001, "BAR", 2, Side::BUY, 200, 30);

    engine->on_event(e1);
    engine->on_event(e2);

    OrderBook* foo_book = engine->get_book("FOO");
    OrderBook* bar_book = engine->get_book("BAR");

    ASSERT_NE(foo_book, nullptr);
    ASSERT_NE(bar_book, nullptr);

    EXPECT_EQ(foo_book->best_bid_price(), 100);
    EXPECT_EQ(bar_book->best_bid_price(), 200);
}

TEST_F(MatchingEngineTest, ProcessEvents) {
    std::vector<Event> events = {
        Event::make_add(1, 1000, "FOO", 1, Side::BUY, 100, 50),
        Event::make_add(2, 1001, "FOO", 2, Side::SELL, 100, 30),
    };

    engine->process_events(events);

    EXPECT_EQ(engine->events_processed(), 2);
    EXPECT_EQ(engine->trades_generated(), 1);
    EXPECT_EQ(engine->trades().size(), 1);
}

// ============================================================================
// Trade Output Tests
// ============================================================================

TEST_F(MatchingEngineTest, TradeGeneration) {
    Event e1 = Event::make_add(1, 1000, "FOO", 1, Side::BUY, 100, 50);
    Event e2 = Event::make_add(2, 1001, "FOO", 2, Side::SELL, 100, 30);

    engine->on_event(e1);
    engine->on_event(e2);

    ASSERT_EQ(engine->trades().size(), 1);
    const Trade& trade = engine->trades()[0];

    EXPECT_EQ(trade.symbol, "FOO");
    EXPECT_EQ(trade.price, 100);
    EXPECT_EQ(trade.qty, 30);
    EXPECT_EQ(trade.maker_order_id, 1);
    EXPECT_EQ(trade.taker_order_id, 2);
    EXPECT_EQ(trade.aggressor_side, Side::SELL);
}

TEST_F(MatchingEngineTest, L1Updates) {
    Event e1 = Event::make_add(1, 1000, "FOO", 1, Side::BUY, 100, 50);
    Event e2 = Event::make_add(2, 1001, "FOO", 2, Side::SELL, 110, 30);

    engine->on_event(e1);
    engine->on_event(e2);

    EXPECT_GE(engine->l1_updates().size(), 2);  // At least 2 updates
}

// ============================================================================
// Multi-Symbol Tests
// ============================================================================

TEST_F(MatchingEngineTest, MultiSymbolIsolation) {
    // FOO trades
    Event e1 = Event::make_add(1, 1000, "FOO", 1, Side::BUY, 100, 50);
    Event e2 = Event::make_add(2, 1001, "FOO", 2, Side::SELL, 100, 50);

    // BAR no trades (different prices)
    Event e3 = Event::make_add(3, 1002, "BAR", 3, Side::BUY, 95, 50);
    Event e4 = Event::make_add(4, 1003, "BAR", 4, Side::SELL, 100, 50);

    engine->on_event(e1);
    engine->on_event(e2);
    engine->on_event(e3);
    engine->on_event(e4);

    EXPECT_EQ(engine->trades_generated(), 1);

    // Check book states
    OrderBook* foo = engine->get_book("FOO");
    OrderBook* bar = engine->get_book("BAR");

    EXPECT_EQ(foo->best_bid_price(), INVALID_PRICE);  // All matched
    EXPECT_EQ(bar->best_bid_price(), 95);             // Still has spread
    EXPECT_EQ(bar->best_ask_price(), 100);
}

// ============================================================================
// CSV Parsing Tests
// ============================================================================

TEST_F(MatchingEngineTest, CSVParsing) {
    std::string csv_content = R"(seq,timestamp,symbol,event,order_id,side,price,qty
1,1700000000000,FOO,ADD,1001,B,10100,50
2,1700000000001,FOO,ADD,1002,S,10120,20
3,1700000000002,FOO,ADD,1003,B,10130,30)";

    auto events = CSVReader::parse_string(csv_content);

    ASSERT_EQ(events.size(), 3);

    EXPECT_EQ(events[0].seq, 1);
    EXPECT_EQ(events[0].symbol, "FOO");
    EXPECT_EQ(events[0].type, EventType::ADD);
    EXPECT_EQ(events[0].order_id, 1001);
    EXPECT_EQ(events[0].side, Side::BUY);
    EXPECT_EQ(events[0].price, 10100);
    EXPECT_EQ(events[0].qty, 50);

    EXPECT_EQ(events[2].side, Side::BUY);
    EXPECT_EQ(events[2].price, 10130);
}

TEST_F(MatchingEngineTest, CSVCancelParsing) {
    std::string csv_content = R"(seq,timestamp,symbol,event,order_id,side,price,qty
1,1700000000000,FOO,CANCEL,1001,,,)";

    auto events = CSVReader::parse_string(csv_content);

    ASSERT_EQ(events.size(), 1);
    EXPECT_EQ(events[0].type, EventType::CANCEL);
    EXPECT_EQ(events[0].order_id, 1001);
}

// ============================================================================
// Replay Integration Test
// ============================================================================

TEST_F(MatchingEngineTest, ReplayScenario) {
    std::string csv_content = R"(seq,timestamp,symbol,event,order_id,side,price,qty
1,1000,FOO,ADD,1,B,100,50
2,1001,FOO,ADD,2,B,100,30
3,1002,FOO,ADD,3,B,100,20
4,1003,FOO,ADD,4,S,100,80
5,1004,FOO,CANCEL,3,,,)";

    auto events = CSVReader::parse_string(csv_content);
    engine->process_events(events);

    // Order 4 (sell 80) should match:
    // - Order 1 (buy 50) fully
    // - Order 2 (buy 30) fully
    // Total: 80 matched

    EXPECT_EQ(engine->trades().size(), 2);
    EXPECT_EQ(engine->trades()[0].maker_order_id, 1);
    EXPECT_EQ(engine->trades()[0].qty, 50);
    EXPECT_EQ(engine->trades()[1].maker_order_id, 2);
    EXPECT_EQ(engine->trades()[1].qty, 30);

    // Order 3 cancel should succeed but order already would have been matched
    // Actually order 3 was at same price - let me recheck
    // Orders 1,2,3 are all at price 100, sell 4 matches 80 qty
    // With FIFO: 1 (50) + 2 (30) = 80
    // Order 3 (20) remains, then cancel removes it

    OrderBook* book = engine->get_book("FOO");
    EXPECT_FALSE(book->has_order(3));  // Cancelled
}

// ============================================================================
// Order Pool Tests
// ============================================================================

TEST_F(MatchingEngineTest, OrderPoolUsage) {
    // Add many orders
    for (int i = 1; i <= 100; ++i) {
        Event e = Event::make_add(i, 1000 + i, "FOO", i, Side::BUY, 100 - i, 10);
        engine->on_event(e);
    }

    EXPECT_EQ(engine->pool().allocated_count(), 100);

    // Cancel half
    for (int i = 1; i <= 50; ++i) {
        Event e = Event::make_cancel(i + 100, 2000 + i, "FOO", i);
        engine->on_event(e);
    }

    EXPECT_EQ(engine->pool().allocated_count(), 50);
}

// ============================================================================
// Statistics Tests
// ============================================================================

TEST_F(MatchingEngineTest, Statistics) {
    Event e1 = Event::make_add(1, 1000, "FOO", 1, Side::BUY, 100, 50);
    Event e2 = Event::make_add(2, 1001, "FOO", 2, Side::SELL, 100, 30);
    Event e3 = Event::make_cancel(3, 1002, "FOO", 1);

    engine->on_event(e1);
    engine->on_event(e2);
    engine->on_event(e3);

    EXPECT_EQ(engine->events_processed(), 3);
    EXPECT_EQ(engine->trades_generated(), 1);
    EXPECT_EQ(engine->symbol_count(), 1);
}

TEST_F(MatchingEngineTest, ClearOutputs) {
    Event e1 = Event::make_add(1, 1000, "FOO", 1, Side::BUY, 100, 50);
    Event e2 = Event::make_add(2, 1001, "FOO", 2, Side::SELL, 100, 30);

    engine->on_event(e1);
    engine->on_event(e2);

    EXPECT_EQ(engine->trades().size(), 1);

    engine->clear_outputs();

    EXPECT_EQ(engine->trades().size(), 0);
    EXPECT_EQ(engine->trades_generated(), 1);  // Counter not reset
}

// ============================================================================
// Golden Test - Replay sample_events.csv and validate against expected trades
// ============================================================================

TEST_F(MatchingEngineTest, GoldenTestSampleReplay) {
    // Expected trades from data/sample_expected_trades.csv
    // These are the exact trades that should be produced from sample_events.csv
    struct ExpectedTrade {
        SeqNum seq;
        Timestamp timestamp;
        std::string symbol;
        Price price;
        Qty qty;
        Side aggressor_side;
        OrderId maker_order_id;
        OrderId taker_order_id;
    };

    std::vector<ExpectedTrade> expected = {
        {1, 1700000000007, "FOO", 10110, 60, Side::SELL, 1007, 1008},
        {2, 1700000000009, "FOO", 10120, 20, Side::BUY, 1002, 1009},
        {3, 1700000000009, "FOO", 10120, 15, Side::BUY, 1006, 1009},
        {4, 1700000000009, "FOO", 10130, 15, Side::BUY, 1004, 1009},
        {5, 1700000000011, "FOO", 10110, 40, Side::SELL, 1007, 1010},
        {6, 1700000000011, "FOO", 10100, 40, Side::SELL, 1001, 1010},
        {7, 1700000000015, "BAR", 5005, 30, Side::SELL, 2003, 2004},
        {8, 1700000000017, "FOO", 10130, 10, Side::BUY, 1004, 1011},
        {9, 1700000000018, "FOO", 10150, 30, Side::SELL, 1011, 1012},
        {10, 1700000000019, "BAR", 5010, 50, Side::BUY, 2002, 2005},
    };

    // Replay sample events (inline to avoid file path issues in tests)
    std::string events_csv = R"(seq,timestamp,symbol,event,order_id,side,price,qty
1,1700000000000,FOO,ADD,1001,B,10100,50
2,1700000000001,FOO,ADD,1002,S,10120,20
3,1700000000002,FOO,ADD,1003,B,10090,30
4,1700000000003,FOO,ADD,1004,S,10130,25
5,1700000000004,FOO,ADD,1005,B,10100,40
6,1700000000005,FOO,ADD,1006,S,10120,15
7,1700000000006,FOO,ADD,1007,B,10110,100
8,1700000000007,FOO,ADD,1008,S,10110,60
9,1700000000008,FOO,CANCEL,1003,,,
10,1700000000009,FOO,ADD,1009,B,10130,50
11,1700000000010,FOO,MODIFY,1005,B,10095,20
12,1700000000011,FOO,ADD,1010,S,10100,80
13,1700000000012,BAR,ADD,2001,B,5000,100
14,1700000000013,BAR,ADD,2002,S,5010,50
15,1700000000014,BAR,ADD,2003,B,5005,75
16,1700000000015,BAR,ADD,2004,S,5005,30
17,1700000000016,FOO,CANCEL,1001,,,
18,1700000000017,FOO,ADD,1011,B,10150,40
19,1700000000018,FOO,ADD,1012,S,10080,30
20,1700000000019,BAR,ADD,2005,B,5020,60)";

    auto events = CSVReader::parse_string(events_csv);
    ASSERT_EQ(events.size(), 20) << "Should parse 20 events";

    engine->process_events(events);

    // Validate trade count
    const auto& trades = engine->trades();
    ASSERT_EQ(trades.size(), expected.size())
        << "Expected " << expected.size() << " trades, got " << trades.size();

    // Validate each trade matches expected
    for (size_t i = 0; i < expected.size(); ++i) {
        const auto& t = trades[i];
        const auto& e = expected[i];

        EXPECT_EQ(t.seq, e.seq) << "Trade " << i << " seq mismatch";
        EXPECT_EQ(t.timestamp, e.timestamp) << "Trade " << i << " timestamp mismatch";
        EXPECT_EQ(t.symbol, e.symbol) << "Trade " << i << " symbol mismatch";
        EXPECT_EQ(t.price, e.price) << "Trade " << i << " price mismatch";
        EXPECT_EQ(t.qty, e.qty) << "Trade " << i << " qty mismatch";
        EXPECT_EQ(t.aggressor_side, e.aggressor_side) << "Trade " << i << " aggressor_side mismatch";
        EXPECT_EQ(t.maker_order_id, e.maker_order_id) << "Trade " << i << " maker_order_id mismatch";
        EXPECT_EQ(t.taker_order_id, e.taker_order_id) << "Trade " << i << " taker_order_id mismatch";
    }
}

TEST_F(MatchingEngineTest, GlobalTradeSequenceAcrossSymbols) {
    // Verify trade sequence is globally monotonic across symbols
    std::vector<Event> events = {
        Event::make_add(1, 1000, "FOO", 1, Side::BUY, 100, 50),
        Event::make_add(2, 1001, "BAR", 2, Side::BUY, 200, 50),
        Event::make_add(3, 1002, "FOO", 3, Side::SELL, 100, 30),  // Trade in FOO
        Event::make_add(4, 1003, "BAR", 4, Side::SELL, 200, 20),  // Trade in BAR
        Event::make_add(5, 1004, "FOO", 5, Side::SELL, 100, 20),  // Another trade in FOO
    };

    engine->process_events(events);

    ASSERT_EQ(engine->trades().size(), 3);

    // Sequences should be 1, 2, 3 (globally monotonic)
    EXPECT_EQ(engine->trades()[0].seq, 1);  // FOO trade
    EXPECT_EQ(engine->trades()[0].symbol, "FOO");

    EXPECT_EQ(engine->trades()[1].seq, 2);  // BAR trade
    EXPECT_EQ(engine->trades()[1].symbol, "BAR");

    EXPECT_EQ(engine->trades()[2].seq, 3);  // FOO trade again
    EXPECT_EQ(engine->trades()[2].symbol, "FOO");
}

