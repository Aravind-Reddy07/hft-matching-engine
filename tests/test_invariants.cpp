#include <gtest/gtest.h>

#include <random>
#include <vector>

#include "book/order_book.h"
#include "book/order_pool.h"
#include "book/price_level.h"
#include "engine/matching_engine.h"

using namespace hft;

// ============================================================================
// Order Pool Invariant Tests
// ============================================================================

class OrderPoolInvariantTest : public ::testing::Test {
protected:
    void SetUp() override { pool = std::make_unique<OrderPool>(100); }

    std::unique_ptr<OrderPool> pool;
};

TEST_F(OrderPoolInvariantTest, AllocationDeallocationCycle) {
    std::vector<Order*> orders;

    // Allocate all
    for (size_t i = 0; i < 100; ++i) {
        Order* order = pool->allocate();
        ASSERT_NE(order, nullptr);
        orders.push_back(order);
    }

    // Pool should be full
    EXPECT_TRUE(pool->is_full());
    EXPECT_EQ(pool->allocate(), nullptr);

    // Deallocate all
    for (Order* order : orders) {
        pool->deallocate(order);
    }

    // Pool should be empty
    EXPECT_TRUE(pool->is_empty());
    EXPECT_EQ(pool->free_count(), 100);
}

TEST_F(OrderPoolInvariantTest, ReuseAfterDeallocation) {
    Order* order1 = pool->allocate();
    order1->id = 123;
    pool->deallocate(order1);

    // Reallocate - should get reset order
    Order* order2 = pool->allocate();
    EXPECT_EQ(order2->id, INVALID_ORDER_ID);  // Should be reset
}

TEST_F(OrderPoolInvariantTest, AllocatedCountInvariant) {
    std::vector<Order*> orders;

    // Random allocations and deallocations
    std::mt19937 rng(42);

    for (int i = 0; i < 1000; ++i) {
        if (orders.empty() || (rng() % 2 == 0 && orders.size() < 100)) {
            Order* order = pool->allocate();
            if (order) orders.push_back(order);
        } else {
            size_t idx = rng() % orders.size();
            pool->deallocate(orders[idx]);
            orders.erase(orders.begin() + idx);
        }

        // Invariant: allocated_count == orders.size()
        EXPECT_EQ(pool->allocated_count(), orders.size());
    }
}

// ============================================================================
// Price Level Invariant Tests
// ============================================================================

class PriceLevelInvariantTest : public ::testing::Test {
protected:
    void SetUp() override {
        pool = std::make_unique<OrderPool>(100);
        level = PriceLevel(100);
    }

    Order* make_order(OrderId id, Qty qty) {
        Order* order = pool->allocate();
        order->id = id;
        order->price = 100;
        order->qty = qty;
        order->filled_qty = 0;
        return order;
    }

    std::unique_ptr<OrderPool> pool;
    PriceLevel level;
};

TEST_F(PriceLevelInvariantTest, TotalQtyInvariant) {
    Order* o1 = make_order(1, 50);
    Order* o2 = make_order(2, 30);
    Order* o3 = make_order(3, 20);

    level.push_back(o1);
    EXPECT_EQ(level.total_qty, 50);

    level.push_back(o2);
    EXPECT_EQ(level.total_qty, 80);

    level.push_back(o3);
    EXPECT_EQ(level.total_qty, 100);

    // Remove middle
    level.remove(o2);
    EXPECT_EQ(level.total_qty, 70);

    // Remove head
    level.remove(o1);
    EXPECT_EQ(level.total_qty, 20);

    // Remove last
    level.remove(o3);
    EXPECT_EQ(level.total_qty, 0);
    EXPECT_TRUE(level.empty());
}

TEST_F(PriceLevelInvariantTest, FIFOOrder) {
    std::vector<Order*> orders;
    for (int i = 1; i <= 10; ++i) {
        Order* order = make_order(i, 10);
        level.push_back(order);
        orders.push_back(order);
    }

    // Pop and verify FIFO order
    for (int i = 0; i < 10; ++i) {
        EXPECT_EQ(level.front(), orders[i]);
        level.pop_front();
    }

    EXPECT_TRUE(level.empty());
}

TEST_F(PriceLevelInvariantTest, OrderCountInvariant) {
    for (int i = 1; i <= 5; ++i) {
        level.push_back(make_order(i, 10));
        EXPECT_EQ(level.order_count, i);
    }

    // Remove some
    Order* front = level.front();
    level.remove(front);
    EXPECT_EQ(level.order_count, 4);
}

// ============================================================================
// Order Book Invariant Tests
// ============================================================================

class OrderBookInvariantTest : public ::testing::Test {
protected:
    void SetUp() override {
        pool = std::make_unique<OrderPool>(1000);
        book = std::make_unique<OrderBook>(0, "TEST", *pool);
    }

    Event make_add(OrderId id, Side side, Price price, Qty qty) {
        auto s = seq++;
        auto ts = 1000 + s;
        return Event::make_add(s, ts, "TEST", id, side, price, qty);
    }

    Event make_cancel(OrderId id) {
        auto s = seq++;
        auto ts = 1000 + s;
        return Event::make_cancel(s, ts, "TEST", id);
    }

    std::unique_ptr<OrderPool> pool;
    std::unique_ptr<OrderBook> book;
    SeqNum seq = 0;
};

TEST_F(OrderBookInvariantTest, BestBidLessThanBestAsk) {
    // Add spread
    book->on_add(make_add(1, Side::BUY, 100, 50));
    book->on_add(make_add(2, Side::SELL, 110, 50));

    // Invariant: best_bid < best_ask
    EXPECT_LT(book->best_bid_price(), book->best_ask_price());

    // Add more orders
    book->on_add(make_add(3, Side::BUY, 105, 30));
    book->on_add(make_add(4, Side::SELL, 115, 30));

    EXPECT_LT(book->best_bid_price(), book->best_ask_price());
}

TEST_F(OrderBookInvariantTest, NoNegativeQuantities) {
    book->on_add(make_add(1, Side::BUY, 100, 50));
    book->on_add(make_add(2, Side::SELL, 100, 30));

    // Partial fill should not result in negative qty
    EXPECT_GE(book->best_bid_qty(), 0);
}

TEST_F(OrderBookInvariantTest, OrderIndexConsistency) {
    // Add orders - use non-crossing prices to ensure orders remain in book
    // BUY orders at 90-94, SELL orders at 110-114 (no crossing)
    for (int i = 1; i <= 10; ++i) {
        Side side = (i % 2 == 0) ? Side::BUY : Side::SELL;
        Price price = (side == Side::BUY) ? (90 + i) : (110 + i);
        book->on_add(make_add(i, side, price, 10));
    }

    // All orders should be findable (none crossed)
    for (int i = 1; i <= 10; ++i) {
        EXPECT_TRUE(book->has_order(i));
        Order* order = book->get_order(i);
        EXPECT_NE(order, nullptr);
        EXPECT_EQ(order->id, i);
    }

    // Cancel some
    for (int i = 1; i <= 5; ++i) {
        book->on_cancel(make_cancel(i));
        EXPECT_FALSE(book->has_order(i));
    }

    // Remaining should still be findable
    for (int i = 6; i <= 10; ++i) {
        EXPECT_TRUE(book->has_order(i));
    }
}

// ============================================================================
// Random Stress Test
// ============================================================================

TEST_F(OrderBookInvariantTest, RandomOperationsInvariant) {
    std::mt19937 rng(12345);
    std::vector<OrderId> active_orders;
    OrderId next_id = 1;

    for (int i = 0; i < 1000; ++i) {
        int op = rng() % 3;

        if (op == 0 || active_orders.empty()) {
            // Add order
            Side side = (rng() % 2 == 0) ? Side::BUY : Side::SELL;
            Price price = 90 + (rng() % 20);  // Prices 90-109
            Qty qty = 1 + (rng() % 100);

            book->on_add(make_add(next_id, side, price, qty));
            active_orders.push_back(next_id);
            ++next_id;
        } else if (op == 1) {
            // Cancel random order
            size_t idx = rng() % active_orders.size();
            book->on_cancel(make_cancel(active_orders[idx]));
            active_orders.erase(active_orders.begin() + idx);
        } else {
            // Add crossing order
            Side side = (rng() % 2 == 0) ? Side::BUY : Side::SELL;
            Price price;
            if (side == Side::BUY) {
                price = 110 + (rng() % 10);  // Will cross asks
            } else {
                price = 80 + (rng() % 10);  // Will cross bids
            }
            Qty qty = 1 + (rng() % 50);

            book->on_add(make_add(next_id, side, price, qty));
            ++next_id;
        }

        // Invariants after each operation:

        // 1. If both sides have orders, best_bid < best_ask
        if (book->best_bid_price() != INVALID_PRICE &&
            book->best_ask_price() != INVALID_PRICE) {
            EXPECT_LT(book->best_bid_price(), book->best_ask_price())
                << "Invariant violated at iteration " << i;
        }

        // 2. All quantities are non-negative
        EXPECT_GE(book->best_bid_qty(), 0);
        EXPECT_GE(book->best_ask_qty(), 0);
    }
}

// ============================================================================
// Matching Engine Invariant Tests
// ============================================================================

class MatchingEngineInvariantTest : public ::testing::Test {
protected:
    void SetUp() override { engine = std::make_unique<MatchingEngine>(10000); }

    std::unique_ptr<MatchingEngine> engine;
};

TEST_F(MatchingEngineInvariantTest, SymbolIsolation) {
    // Events for different symbols should not affect each other
    Event e1 = Event::make_add(1, 1000, "FOO", 1, Side::BUY, 100, 50);
    Event e2 = Event::make_add(2, 1001, "BAR", 2, Side::SELL, 100, 50);
    Event e3 = Event::make_add(3, 1002, "FOO", 3, Side::SELL, 100, 30);

    engine->on_event(e1);
    engine->on_event(e2);
    engine->on_event(e3);

    // FOO should have traded, BAR should not
    OrderBook* foo = engine->get_book("FOO");
    OrderBook* bar = engine->get_book("BAR");

    EXPECT_EQ(foo->best_bid_qty(), 20);  // 50 - 30
    EXPECT_EQ(bar->best_ask_qty(), 50);  // Untouched
}

TEST_F(MatchingEngineInvariantTest, TradeCountMatchesEvents) {
    // Every match should produce exactly one trade per fill
    Event e1 = Event::make_add(1, 1000, "FOO", 1, Side::BUY, 100, 100);
    Event e2 = Event::make_add(2, 1001, "FOO", 2, Side::BUY, 100, 100);
    Event e3 = Event::make_add(3, 1002, "FOO", 3, Side::SELL, 100, 150);

    engine->on_event(e1);
    engine->on_event(e2);
    engine->on_event(e3);

    // Should produce 2 trades (one for each resting order matched)
    EXPECT_EQ(engine->trades().size(), 2);
    EXPECT_EQ(engine->trades()[0].qty + engine->trades()[1].qty, 150);
}

TEST_F(MatchingEngineInvariantTest, DeterministicReplay) {
    // Same events should produce same outputs
    auto run_replay = [](MatchingEngine& eng) {
        std::vector<Event> events = {
            Event::make_add(1, 1000, "FOO", 1, Side::BUY, 100, 50),
            Event::make_add(2, 1001, "FOO", 2, Side::BUY, 100, 30),
            Event::make_add(3, 1002, "FOO", 3, Side::SELL, 110, 20),
            Event::make_add(4, 1003, "FOO", 4, Side::SELL, 100, 60),
            Event::make_cancel(5, 1004, "FOO", 2),
        };
        eng.process_events(events);
    };

    MatchingEngine engine1(1000);
    MatchingEngine engine2(1000);

    run_replay(engine1);
    run_replay(engine2);

    // Same trades
    ASSERT_EQ(engine1.trades().size(), engine2.trades().size());
    for (size_t i = 0; i < engine1.trades().size(); ++i) {
        EXPECT_EQ(engine1.trades()[i].price, engine2.trades()[i].price);
        EXPECT_EQ(engine1.trades()[i].qty, engine2.trades()[i].qty);
        EXPECT_EQ(engine1.trades()[i].maker_order_id, engine2.trades()[i].maker_order_id);
        EXPECT_EQ(engine1.trades()[i].taker_order_id, engine2.trades()[i].taker_order_id);
    }

    // Same final book state
    OrderBook* book1 = engine1.get_book("FOO");
    OrderBook* book2 = engine2.get_book("FOO");

    EXPECT_EQ(book1->best_bid_price(), book2->best_bid_price());
    EXPECT_EQ(book1->best_bid_qty(), book2->best_bid_qty());
    EXPECT_EQ(book1->best_ask_price(), book2->best_ask_price());
    EXPECT_EQ(book1->best_ask_qty(), book2->best_ask_qty());
}

