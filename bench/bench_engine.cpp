#include <benchmark/benchmark.h>

#include <iostream>
#include <random>
#include <vector>

#include "common/time.h"
#include "engine/matching_engine.h"
#include "io/event.h"

using namespace hft;

// ============================================================================
// Event Generation Utilities
// ============================================================================

class EventGenerator {
public:
    explicit EventGenerator(uint32_t seed = 42) : rng_(seed), next_id_(1) {}

    // Generate a random ADD event
    Event random_add(const std::string& symbol, Price base_price, Price spread) {
        Side side = (rng_() % 2 == 0) ? Side::BUY : Side::SELL;
        Price offset = rng_() % spread;
        Price price = (side == Side::BUY) ? (base_price - offset) : (base_price + offset);
        Qty qty = 1 + (rng_() % 100);

        auto seq = next_id_++;
        auto ts = seq * 1000;
        auto oid = seq;
        return Event::make_add(seq, ts, symbol, oid, side, price, qty);
    }

    // Generate a crossing ADD event (will trade)
    Event crossing_add(const std::string& symbol, Side side, Price price) {
        Qty qty = 1 + (rng_() % 50);
        auto seq = next_id_++;
        auto ts = seq * 1000;
        auto oid = seq;
        return Event::make_add(seq, ts, symbol, oid, side, price, qty);
    }

    // Generate a CANCEL event
    Event cancel(const std::string& symbol, OrderId id) {
        auto seq = next_id_++;
        auto ts = seq * 1000;
        return Event::make_cancel(seq, ts, symbol, id);
    }

    // Generate a batch of events with specified characteristics
    std::vector<Event> generate_batch(size_t count, const std::string& symbol,
                                       double crossing_rate = 0.1, double cancel_rate = 0.05) {
        std::vector<Event> events;
        events.reserve(count);

        std::vector<OrderId> active_orders;
        Price base_price = 10000;
        Price spread = 10;

        for (size_t i = 0; i < count; ++i) {
            double r = static_cast<double>(rng_()) / rng_.max();

            if (r < cancel_rate && !active_orders.empty()) {
                // Cancel
                size_t idx = rng_() % active_orders.size();
                events.push_back(cancel(symbol, active_orders[idx]));
                active_orders.erase(active_orders.begin() + idx);
            } else if (r < cancel_rate + crossing_rate) {
                // Crossing order
                Side side = (rng_() % 2 == 0) ? Side::BUY : Side::SELL;
                Price price = (side == Side::BUY) ? (base_price + spread + 5)
                                                  : (base_price - spread - 5);
                events.push_back(crossing_add(symbol, side, price));
            } else {
                // Regular add
                Event e = random_add(symbol, base_price, spread);
                events.push_back(e);
                active_orders.push_back(e.order_id);
            }
        }

        return events;
    }

private:
    std::mt19937 rng_;
    OrderId next_id_;
};

// ============================================================================
// Benchmark: Add Orders (No Matching)
// ============================================================================

static void BM_AddOrders(benchmark::State& state) {
    size_t batch_size = state.range(0);

    for (auto _ : state) {
        state.PauseTiming();

        MatchingEngine engine(batch_size + 1000);
        engine.enable_internal_collection(false);

        EventGenerator gen;
        auto events = gen.generate_batch(batch_size, "FOO", 0.0, 0.0);  // No crossing, no cancel

        state.ResumeTiming();

        engine.process_events(events);
    }

    state.SetItemsProcessed(state.iterations() * batch_size);
    state.SetLabel("events/sec");
}

BENCHMARK(BM_AddOrders)->Range(1000, 1000000)->Unit(benchmark::kMillisecond);

// ============================================================================
// Benchmark: Mixed Workload (Add + Match + Cancel)
// ============================================================================

static void BM_MixedWorkload(benchmark::State& state) {
    size_t batch_size = state.range(0);

    for (auto _ : state) {
        state.PauseTiming();

        MatchingEngine engine(batch_size + 1000);
        engine.enable_internal_collection(false);

        EventGenerator gen;
        // 10% crossing (trades), 5% cancels
        auto events = gen.generate_batch(batch_size, "FOO", 0.10, 0.05);

        state.ResumeTiming();

        engine.process_events(events);
    }

    state.SetItemsProcessed(state.iterations() * batch_size);
}

BENCHMARK(BM_MixedWorkload)->Range(1000, 1000000)->Unit(benchmark::kMillisecond);

// ============================================================================
// Benchmark: High Crossing Rate (Lots of Trades)
// ============================================================================

static void BM_HighCrossing(benchmark::State& state) {
    size_t batch_size = state.range(0);

    for (auto _ : state) {
        state.PauseTiming();

        MatchingEngine engine(batch_size + 1000);
        engine.enable_internal_collection(false);

        EventGenerator gen;
        // 30% crossing rate - very active market
        auto events = gen.generate_batch(batch_size, "FOO", 0.30, 0.05);

        state.ResumeTiming();

        engine.process_events(events);
    }

    state.SetItemsProcessed(state.iterations() * batch_size);
}

BENCHMARK(BM_HighCrossing)->Range(1000, 100000)->Unit(benchmark::kMillisecond);

// ============================================================================
// Benchmark: Cancel-Heavy Workload
// ============================================================================

static void BM_CancelHeavy(benchmark::State& state) {
    size_t batch_size = state.range(0);

    for (auto _ : state) {
        state.PauseTiming();

        MatchingEngine engine(batch_size + 1000);
        engine.enable_internal_collection(false);

        EventGenerator gen;
        // 30% cancels - simulating market maker behavior
        auto events = gen.generate_batch(batch_size, "FOO", 0.05, 0.30);

        state.ResumeTiming();

        engine.process_events(events);
    }

    state.SetItemsProcessed(state.iterations() * batch_size);
}

BENCHMARK(BM_CancelHeavy)->Range(1000, 100000)->Unit(benchmark::kMillisecond);

// ============================================================================
// Benchmark: Multi-Symbol
// ============================================================================

static void BM_MultiSymbol(benchmark::State& state) {
    size_t batch_size = state.range(0);
    size_t num_symbols = 10;

    for (auto _ : state) {
        state.PauseTiming();

        MatchingEngine engine(batch_size * num_symbols + 1000);
        engine.enable_internal_collection(false);

        std::vector<Event> all_events;
        all_events.reserve(batch_size * num_symbols);

        EventGenerator gen;
        for (size_t sym = 0; sym < num_symbols; ++sym) {
            std::string symbol = "SYM" + std::to_string(sym);
            auto events = gen.generate_batch(batch_size, symbol, 0.10, 0.05);
            all_events.insert(all_events.end(), events.begin(), events.end());
        }

        // Shuffle to interleave symbols
        std::mt19937 rng(42);
        std::shuffle(all_events.begin(), all_events.end(), rng);

        state.ResumeTiming();

        engine.process_events(all_events);
    }

    state.SetItemsProcessed(state.iterations() * batch_size * num_symbols);
}

BENCHMARK(BM_MultiSymbol)->Range(1000, 100000)->Unit(benchmark::kMillisecond);

// ============================================================================
// Benchmark: Order Pool Allocation
// ============================================================================

static void BM_OrderPoolAlloc(benchmark::State& state) {
    size_t pool_size = state.range(0);

    for (auto _ : state) {
        OrderPool pool(pool_size);

        std::vector<Order*> orders;
        orders.reserve(pool_size);

        // Allocate all
        for (size_t i = 0; i < pool_size; ++i) {
            orders.push_back(pool.allocate());
        }

        // Deallocate all
        for (Order* order : orders) {
            pool.deallocate(order);
        }
    }

    state.SetItemsProcessed(state.iterations() * pool_size * 2);  // alloc + dealloc
}

BENCHMARK(BM_OrderPoolAlloc)->Range(1000, 1000000)->Unit(benchmark::kMillisecond);

// ============================================================================
// Benchmark: Latency per Event
// ============================================================================

static void BM_EventLatency(benchmark::State& state) {
    MatchingEngine engine(100000);
    engine.enable_internal_collection(false);

    EventGenerator gen;
    auto events = gen.generate_batch(100000, "FOO", 0.10, 0.05);
    size_t idx = 0;

    for (auto _ : state) {
        engine.on_event(events[idx % events.size()]);
        ++idx;
    }

    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_EventLatency)->Unit(benchmark::kNanosecond);

// ============================================================================
// Custom Main for Additional Reporting
// ============================================================================

int main(int argc, char** argv) {
    std::cout << "HFT Matching Engine Benchmark Suite\n";
    std::cout << "====================================\n";
    std::cout << "Build: ";
#ifdef NDEBUG
    std::cout << "Release (-O3)\n";
#else
    std::cout << "Debug\n";
#endif
    std::cout << "\n";

    benchmark::Initialize(&argc, argv);
    benchmark::RunSpecifiedBenchmarks();
    benchmark::Shutdown();

    return 0;
}

