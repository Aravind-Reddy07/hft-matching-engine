#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string>

#include "common/time.h"
#include "engine/matching_engine.h"
#include "io/csv_reader.h"
#include "io/trade_log.h"

using namespace hft;

void print_usage(const char* program) {
    std::cerr << "Usage: " << program << " <input_events.csv> [output_trades.csv] [output_l1.csv]\n"
              << "\n"
              << "HFT Matching Engine Replay Driver\n"
              << "\n"
              << "Arguments:\n"
              << "  input_events.csv   - Input event file (required)\n"
              << "  output_trades.csv  - Output trades file (optional)\n"
              << "  output_l1.csv      - Output L1 updates file (optional)\n"
              << "\n"
              << "Example:\n"
              << "  " << program << " data/sample_events.csv trades.csv l1.csv\n";
}

void print_statistics(const MatchingEngine& engine, double elapsed_sec, size_t event_count) {
    std::cout << "\n"
              << "========================================\n"
              << "          REPLAY STATISTICS             \n"
              << "========================================\n";

    std::cout << std::fixed << std::setprecision(2);

    std::cout << "Events processed:    " << engine.events_processed() << "\n"
              << "Trades generated:    " << engine.trades_generated() << "\n"
              << "Symbols:             " << engine.symbol_count() << "\n"
              << "Orders in pool:      " << engine.pool().allocated_count() << "\n"
              << "\n"
              << "Elapsed time:        " << elapsed_sec * 1000.0 << " ms\n"
              << "Throughput:          " << (event_count / elapsed_sec) << " events/sec\n";

    if (event_count > 0) {
        double latency_us = (elapsed_sec * 1e6) / event_count;
        std::cout << "Avg latency:         " << latency_us << " us/event\n";
    }

    std::cout << "========================================\n";
}

void print_book_state(const MatchingEngine& engine) {
    std::cout << "\n"
              << "========================================\n"
              << "          FINAL BOOK STATE              \n"
              << "========================================\n";

    for (SymbolId sym_id = 0; sym_id < engine.symbol_count(); ++sym_id) {
        const OrderBook* book = engine.get_book(sym_id);
        if (!book) continue;

        std::cout << "\nSymbol: " << book->symbol() << "\n";

        auto l1 = book->get_l1();
        if (l1.best_bid_price != INVALID_PRICE) {
            std::cout << "  Best Bid: " << l1.best_bid_price << " x " << l1.best_bid_qty << "\n";
        } else {
            std::cout << "  Best Bid: (empty)\n";
        }

        if (l1.best_ask_price != INVALID_PRICE) {
            std::cout << "  Best Ask: " << l1.best_ask_price << " x " << l1.best_ask_qty << "\n";
        } else {
            std::cout << "  Best Ask: (empty)\n";
        }

        std::cout << "  Bid levels: " << book->bid_level_count() << "\n"
                  << "  Ask levels: " << book->ask_level_count() << "\n"
                  << "  Total orders: " << book->total_order_count() << "\n";
    }
}

void print_trades(const std::vector<Trade>& trades, size_t max_trades = 20) {
    if (trades.empty()) {
        std::cout << "\nNo trades generated.\n";
        return;
    }

    std::cout << "\n"
              << "========================================\n"
              << "          TRADES                        \n"
              << "========================================\n";

    std::cout << std::setw(6) << "Seq" << std::setw(16) << "Timestamp" << std::setw(8) << "Symbol"
              << std::setw(10) << "Price" << std::setw(8) << "Qty" << std::setw(6) << "Side"
              << std::setw(12) << "Maker" << std::setw(12) << "Taker" << "\n";
    std::cout << std::string(78, '-') << "\n";

    size_t count = std::min(trades.size(), max_trades);
    for (size_t i = 0; i < count; ++i) {
        const auto& t = trades[i];
        std::cout << std::setw(6) << t.seq << std::setw(16) << t.timestamp << std::setw(8)
                  << t.symbol << std::setw(10) << t.price << std::setw(8) << t.qty << std::setw(6)
                  << side_to_char(t.aggressor_side) << std::setw(12) << t.maker_order_id
                  << std::setw(12) << t.taker_order_id << "\n";
    }

    if (trades.size() > max_trades) {
        std::cout << "... (" << (trades.size() - max_trades) << " more trades)\n";
    }
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    std::string input_file = argv[1];
    std::string trade_output_file = argc > 2 ? argv[2] : "";
    std::string l1_output_file = argc > 3 ? argv[3] : "";

    std::cout << "HFT Matching Engine - Replay Driver\n"
              << "====================================\n"
              << "Input file: " << input_file << "\n";

    // ========================================================================
    // Load events
    // ========================================================================
    std::cout << "Loading events...\n";

    CSVReader reader;
    if (!reader.open(input_file)) {
        std::cerr << "Error: " << reader.last_error() << "\n";
        return 1;
    }

    reader.skip_header();
    auto events = reader.read_all();
    reader.close();

    std::cout << "Loaded " << events.size() << " events.\n";

    if (events.empty()) {
        std::cerr << "No events to process.\n";
        return 1;
    }

    // ========================================================================
    // Set up engine and output sinks
    // ========================================================================
    MatchingEngine engine;

    TradeLog trade_log;
    L1Log l1_log;

    if (!trade_output_file.empty()) {
        if (trade_log.open(trade_output_file)) {
            engine.set_trade_sink(&trade_log);
            std::cout << "Trade output: " << trade_output_file << "\n";
        } else {
            std::cerr << "Warning: Could not open trade output file.\n";
        }
    }

    if (!l1_output_file.empty()) {
        if (l1_log.open(l1_output_file)) {
            engine.set_book_sink(&l1_log);
            std::cout << "L1 output: " << l1_output_file << "\n";
        } else {
            std::cerr << "Warning: Could not open L1 output file.\n";
        }
    }

    // ========================================================================
    // Run replay
    // ========================================================================
    std::cout << "\nProcessing events...\n";

    Timer timer;
    engine.process_events(events);
    double elapsed = timer.elapsed_sec();

    // ========================================================================
    // Output results
    // ========================================================================
    trade_log.close();
    l1_log.close();

    print_statistics(engine, elapsed, events.size());
    print_book_state(engine);
    print_trades(engine.trades());

    return 0;
}

