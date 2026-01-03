#include <gtest/gtest.h>

#include <vector>

#include "book/order_book.h"
#include "book/order_pool.h"

using namespace hft;

class OrderBookTest : public ::testing::Test {
protected:
    void SetUp() override {
        pool = std::make_unique<OrderPool>(1000);
        book = std::make_unique<OrderBook>(0, "TEST", *pool);

        // Collect trades
        book->set_trade_callback([this](const Trade& t) { trades.push_back(t); });
    }

    Event make_add(OrderId id, Side side, Price price, Qty qty, SeqNum seq = 0) {
        return Event::make_add(seq, 1000 + seq, "TEST", id, side, price, qty);
    }

    Event make_cancel(OrderId id, SeqNum seq = 0) {
        return Event::make_cancel(seq, 1000 + seq, "TEST", id);
    }

    Event make_modify(OrderId id, Side side, Price price, Qty qty, SeqNum seq = 0) {
        return Event::make_modify(seq, 1000 + seq, "TEST", id, side, price, qty);
    }

    std::unique_ptr<OrderPool> pool;
    std::unique_ptr<OrderBook> book;
    std::vector<Trade> trades;
};

// ============================================================================
// Basic Add Tests
// ============================================================================

TEST_F(OrderBookTest, AddSingleBuyOrder) {
    book->on_add(make_add(1, Side::BUY, 100, 50));

    EXPECT_EQ(book->best_bid_price(), 100);
    EXPECT_EQ(book->best_bid_qty(), 50);
    EXPECT_EQ(book->best_ask_price(), INVALID_PRICE);
    EXPECT_TRUE(book->has_order(1));
    EXPECT_EQ(trades.size(), 0);
}

TEST_F(OrderBookTest, AddSingleSellOrder) {
    book->on_add(make_add(1, Side::SELL, 100, 50));

    EXPECT_EQ(book->best_ask_price(), 100);
    EXPECT_EQ(book->best_ask_qty(), 50);
    EXPECT_EQ(book->best_bid_price(), INVALID_PRICE);
    EXPECT_TRUE(book->has_order(1));
    EXPECT_EQ(trades.size(), 0);
}

TEST_F(OrderBookTest, AddMultipleBuyOrdersDifferentPrices) {
    book->on_add(make_add(1, Side::BUY, 100, 50));
    book->on_add(make_add(2, Side::BUY, 105, 30));
    book->on_add(make_add(3, Side::BUY, 95, 40));

    // Best bid should be highest price
    EXPECT_EQ(book->best_bid_price(), 105);
    EXPECT_EQ(book->best_bid_qty(), 30);
    EXPECT_EQ(book->bid_level_count(), 3);
}

TEST_F(OrderBookTest, AddMultipleSellOrdersDifferentPrices) {
    book->on_add(make_add(1, Side::SELL, 110, 50));
    book->on_add(make_add(2, Side::SELL, 105, 30));
    book->on_add(make_add(3, Side::SELL, 115, 40));

    // Best ask should be lowest price
    EXPECT_EQ(book->best_ask_price(), 105);
    EXPECT_EQ(book->best_ask_qty(), 30);
    EXPECT_EQ(book->ask_level_count(), 3);
}

TEST_F(OrderBookTest, AddMultipleOrdersSamePrice) {
    book->on_add(make_add(1, Side::BUY, 100, 50, 1));
    book->on_add(make_add(2, Side::BUY, 100, 30, 2));
    book->on_add(make_add(3, Side::BUY, 100, 40, 3));

    EXPECT_EQ(book->best_bid_price(), 100);
    EXPECT_EQ(book->best_bid_qty(), 120);  // Sum of all qtys
    EXPECT_EQ(book->bid_level_count(), 1);
    EXPECT_EQ(book->total_order_count(), 3);
}

// ============================================================================
// FIFO Matching Tests
// ============================================================================

TEST_F(OrderBookTest, FIFOMatchingAtSamePrice) {
    // Add 3 buy orders at same price
    book->on_add(make_add(1, Side::BUY, 100, 20, 1));
    book->on_add(make_add(2, Side::BUY, 100, 30, 2));
    book->on_add(make_add(3, Side::BUY, 100, 25, 3));

    // Sell order that matches all
    book->on_add(make_add(4, Side::SELL, 100, 75, 4));

    // Should have 3 trades, matching in FIFO order
    ASSERT_EQ(trades.size(), 3);

    // First trade with order 1
    EXPECT_EQ(trades[0].maker_order_id, 1);
    EXPECT_EQ(trades[0].qty, 20);

    // Second trade with order 2
    EXPECT_EQ(trades[1].maker_order_id, 2);
    EXPECT_EQ(trades[1].qty, 30);

    // Third trade with order 3
    EXPECT_EQ(trades[2].maker_order_id, 3);
    EXPECT_EQ(trades[2].qty, 25);

    // Book should be empty
    EXPECT_EQ(book->best_bid_price(), INVALID_PRICE);
}

TEST_F(OrderBookTest, PartialFill) {
    // Resting order with 100 qty
    book->on_add(make_add(1, Side::BUY, 100, 100, 1));

    // Incoming order with 30 qty
    book->on_add(make_add(2, Side::SELL, 100, 30, 2));

    // Should have one trade
    ASSERT_EQ(trades.size(), 1);
    EXPECT_EQ(trades[0].qty, 30);
    EXPECT_EQ(trades[0].maker_order_id, 1);
    EXPECT_EQ(trades[0].taker_order_id, 2);

    // Remaining order should still be in book
    EXPECT_TRUE(book->has_order(1));
    EXPECT_EQ(book->best_bid_qty(), 70);

    // Incoming order consumed, not in book
    EXPECT_FALSE(book->has_order(2));
}

TEST_F(OrderBookTest, PartialFillResting) {
    // Resting order with 30 qty
    book->on_add(make_add(1, Side::BUY, 100, 30, 1));

    // Incoming order with 100 qty
    book->on_add(make_add(2, Side::SELL, 100, 100, 2));

    // Should have one trade
    ASSERT_EQ(trades.size(), 1);
    EXPECT_EQ(trades[0].qty, 30);

    // Resting order fully filled
    EXPECT_FALSE(book->has_order(1));

    // Incoming order partially filled, rest is in book
    EXPECT_TRUE(book->has_order(2));
    EXPECT_EQ(book->best_ask_qty(), 70);
}

// ============================================================================
// Cancel Tests
// ============================================================================

TEST_F(OrderBookTest, CancelSingleOrder) {
    book->on_add(make_add(1, Side::BUY, 100, 50));
    EXPECT_TRUE(book->has_order(1));

    book->on_cancel(make_cancel(1));
    EXPECT_FALSE(book->has_order(1));
    EXPECT_EQ(book->best_bid_price(), INVALID_PRICE);
}

TEST_F(OrderBookTest, CancelMiddleOfQueue) {
    // Add A, B, C at same price
    book->on_add(make_add(1, Side::BUY, 100, 20, 1));
    book->on_add(make_add(2, Side::BUY, 100, 30, 2));
    book->on_add(make_add(3, Side::BUY, 100, 25, 3));

    // Cancel B
    book->on_cancel(make_cancel(2));

    // Total qty should be A + C
    EXPECT_EQ(book->best_bid_qty(), 45);
    EXPECT_TRUE(book->has_order(1));
    EXPECT_FALSE(book->has_order(2));
    EXPECT_TRUE(book->has_order(3));

    // Now match to verify FIFO (A then C)
    book->on_add(make_add(4, Side::SELL, 100, 45, 4));

    ASSERT_EQ(trades.size(), 2);
    EXPECT_EQ(trades[0].maker_order_id, 1);  // A first
    EXPECT_EQ(trades[0].qty, 20);
    EXPECT_EQ(trades[1].maker_order_id, 3);  // C second (B was cancelled)
    EXPECT_EQ(trades[1].qty, 25);
}

TEST_F(OrderBookTest, CancelNonExistentOrder) {
    // Should not crash
    book->on_cancel(make_cancel(999));
    EXPECT_EQ(book->total_order_count(), 0);
}

TEST_F(OrderBookTest, CancelBestBidUpdatesL1) {
    book->on_add(make_add(1, Side::BUY, 100, 50, 1));
    book->on_add(make_add(2, Side::BUY, 95, 30, 2));

    EXPECT_EQ(book->best_bid_price(), 100);

    book->on_cancel(make_cancel(1));

    // Best bid should now be 95
    EXPECT_EQ(book->best_bid_price(), 95);
    EXPECT_EQ(book->best_bid_qty(), 30);
}

// ============================================================================
// Modify Tests
// ============================================================================

TEST_F(OrderBookTest, ModifyReduceQty) {
    book->on_add(make_add(1, Side::BUY, 100, 100));
    EXPECT_EQ(book->best_bid_qty(), 100);

    // Reduce qty to 50
    book->on_modify(make_modify(1, Side::BUY, 100, 50));
    EXPECT_EQ(book->best_bid_qty(), 50);
    EXPECT_TRUE(book->has_order(1));
}

TEST_F(OrderBookTest, ModifyPriceChangeLoosesPriority) {
    // Add two orders at different prices
    book->on_add(make_add(1, Side::BUY, 100, 50, 1));
    book->on_add(make_add(2, Side::BUY, 100, 30, 2));

    // Modify order 1 to different price (becomes cancel + add)
    book->on_modify(make_modify(1, Side::BUY, 100, 50, 3));

    // Actually let's test price change
    book->on_add(make_add(3, Side::BUY, 95, 40, 3));

    // Modify order 3 to price 100 - should lose priority to orders 1, 2
    book->on_modify(make_modify(3, Side::BUY, 100, 40, 4));

    // Now sell to match - should hit 1, then 2, then 3
    book->on_add(make_add(4, Side::SELL, 100, 120, 5));

    ASSERT_EQ(trades.size(), 3);
    EXPECT_EQ(trades[0].maker_order_id, 1);
    EXPECT_EQ(trades[1].maker_order_id, 2);
    EXPECT_EQ(trades[2].maker_order_id, 3);
}

// ============================================================================
// Crossing Logic Tests
// ============================================================================

TEST_F(OrderBookTest, BuyCrossesAsk) {
    // Add sell order at 100
    book->on_add(make_add(1, Side::SELL, 100, 50));

    // Add buy order at 105 (crosses)
    book->on_add(make_add(2, Side::BUY, 105, 30));

    // Should match at ask price (100)
    ASSERT_EQ(trades.size(), 1);
    EXPECT_EQ(trades[0].price, 100);
    EXPECT_EQ(trades[0].qty, 30);
    EXPECT_EQ(trades[0].aggressor_side, Side::BUY);

    // Remaining sell should be 20
    EXPECT_EQ(book->best_ask_qty(), 20);
}

TEST_F(OrderBookTest, SellCrossesBid) {
    // Add buy order at 100
    book->on_add(make_add(1, Side::BUY, 100, 50));

    // Add sell order at 95 (crosses)
    book->on_add(make_add(2, Side::SELL, 95, 30));

    // Should match at bid price (100)
    ASSERT_EQ(trades.size(), 1);
    EXPECT_EQ(trades[0].price, 100);
    EXPECT_EQ(trades[0].qty, 30);
    EXPECT_EQ(trades[0].aggressor_side, Side::SELL);

    // Remaining bid should be 20
    EXPECT_EQ(book->best_bid_qty(), 20);
}

TEST_F(OrderBookTest, CrossMultipleLevels) {
    // Add multiple sell levels
    book->on_add(make_add(1, Side::SELL, 100, 20, 1));
    book->on_add(make_add(2, Side::SELL, 105, 30, 2));
    book->on_add(make_add(3, Side::SELL, 110, 25, 3));

    // Buy order that crosses all levels
    book->on_add(make_add(4, Side::BUY, 115, 100, 4));

    // Should have 3 trades at increasing prices
    ASSERT_EQ(trades.size(), 3);
    EXPECT_EQ(trades[0].price, 100);
    EXPECT_EQ(trades[0].qty, 20);
    EXPECT_EQ(trades[1].price, 105);
    EXPECT_EQ(trades[1].qty, 30);
    EXPECT_EQ(trades[2].price, 110);
    EXPECT_EQ(trades[2].qty, 25);

    // Remaining buy order in book at 115
    EXPECT_EQ(book->best_bid_price(), 115);
    EXPECT_EQ(book->best_bid_qty(), 25);  // 100 - 20 - 30 - 25
}

TEST_F(OrderBookTest, NoCrossWhenPricesDontMatch) {
    book->on_add(make_add(1, Side::BUY, 95, 50));
    book->on_add(make_add(2, Side::SELL, 100, 30));

    // No trades - spread exists
    EXPECT_EQ(trades.size(), 0);
    EXPECT_EQ(book->best_bid_price(), 95);
    EXPECT_EQ(book->best_ask_price(), 100);
}

// ============================================================================
// Edge Cases
// ============================================================================

TEST_F(OrderBookTest, ExactPriceMatch) {
    book->on_add(make_add(1, Side::BUY, 100, 50));
    book->on_add(make_add(2, Side::SELL, 100, 50));

    // Exact match
    ASSERT_EQ(trades.size(), 1);
    EXPECT_EQ(trades[0].price, 100);
    EXPECT_EQ(trades[0].qty, 50);

    // Book should be empty
    EXPECT_EQ(book->best_bid_price(), INVALID_PRICE);
    EXPECT_EQ(book->best_ask_price(), INVALID_PRICE);
}

TEST_F(OrderBookTest, ZeroQtyAfterModify) {
    book->on_add(make_add(1, Side::BUY, 100, 50));

    // Modify to zero qty
    book->on_modify(make_modify(1, Side::BUY, 100, 0));

    // Order should effectively be gone
    EXPECT_EQ(book->best_bid_qty(), 0);
}

