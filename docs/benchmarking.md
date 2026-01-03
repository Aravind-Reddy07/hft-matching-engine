# Benchmarking Guide

This document describes how to benchmark the HFT Matching Engine and interpret results.

## Build for Benchmarking

Always benchmark release builds with optimizations:

```bash
cmake -DCMAKE_BUILD_TYPE=Release ..
make -j$(nproc) bench_engine
```

The release build uses:
- `-O3`: Maximum optimization
- `-march=native`: Use CPU-specific instructions
- `-DNDEBUG`: Disable debug checks and assertions

## Running Benchmarks

### Basic Run

```bash
./bench_engine
```

### With CPU Pinning (Linux)

Pin to a single CPU to avoid migration overhead:

```bash
taskset -c 2 ./bench_engine
```

### Filter Specific Benchmarks

```bash
./bench_engine --benchmark_filter=BM_MixedWorkload
./bench_engine --benchmark_filter=BM_.*Latency
```

### Output to JSON

```bash
./bench_engine --benchmark_out=results.json --benchmark_out_format=json
```

## Benchmark Descriptions

### BM_AddOrders

**What it measures**: Throughput of adding orders without any matching (no crossing).

**Scenario**: All orders are placed away from the spread, so no trades occur.

**Use case**: Measures baseline order insertion cost.

**Expected result**: Highest throughput (~5-10M events/sec).

### BM_MixedWorkload

**What it measures**: Realistic mixed workload with adds, cancels, and matches.

**Scenario**: 
- ~85% regular adds (no immediate match)
- ~10% crossing adds (trigger trades)
- ~5% cancels

**Use case**: Typical market behavior simulation.

**Expected result**: Moderate throughput (~2-5M events/sec).

### BM_HighCrossing

**What it measures**: Performance under heavy matching load.

**Scenario**: 30% of orders cross immediately, generating trades.

**Use case**: Active market or during market opens.

**Expected result**: Lower throughput due to matching work (~1-3M events/sec).

### BM_CancelHeavy

**What it measures**: Cancel performance (O(1) verification).

**Scenario**: 30% cancel rate, simulating market maker behavior.

**Use case**: Validates that cancel lookup is truly O(1).

**Expected result**: High throughput, similar to add-only (~3-6M events/sec).

### BM_MultiSymbol

**What it measures**: Overhead of symbol routing.

**Scenario**: Events spread across 10 different symbols.

**Use case**: Validates per-symbol order book isolation.

**Expected result**: Slightly lower than single-symbol due to routing.

### BM_OrderPoolAlloc

**What it measures**: Pure allocation/deallocation cost.

**Scenario**: Allocate then deallocate all pool slots.

**Use case**: Validates O(1) pool operations.

**Expected result**: Very high throughput (~50M+ ops/sec).

### BM_EventLatency

**What it measures**: Per-event latency in nanoseconds.

**Scenario**: Process events one at a time, measuring each.

**Use case**: Tail latency analysis.

**Expected result**: Sub-microsecond average (~100-500 ns).

## Interpreting Results

### Google Benchmark Output

```
-----------------------------------------------------------------
Benchmark                       Time             CPU   Iterations
-----------------------------------------------------------------
BM_AddOrders/1000            0.15 ms         0.15 ms         4500
BM_AddOrders/10000           1.20 ms         1.20 ms          580
BM_AddOrders/100000          12.5 ms         12.5 ms           56
BM_AddOrders/1000000          125 ms          125 ms            6
```

- **Time**: Wall-clock time for one iteration
- **CPU**: CPU time (usually same as wall-clock for single-threaded)
- **Iterations**: How many times the benchmark ran
- **ItemsProcessed**: Events per second (when SetItemsProcessed is used)

### Calculating Throughput

```
events_per_sec = batch_size / (time_ms / 1000)

Example:
  batch_size = 1,000,000
  time = 125 ms = 0.125 sec
  throughput = 1,000,000 / 0.125 = 8,000,000 events/sec
```

### Expected Performance Ranges

| Metric | Debug Build | Release Build |
|--------|-------------|---------------|
| Add throughput | 100K-500K/s | 5M-10M/s |
| Mixed throughput | 50K-200K/s | 2M-5M/s |
| Cancel latency | 1-10 μs | 50-200 ns |
| Per-event latency | 2-20 μs | 100-500 ns |

## Environment Considerations

### Factors Affecting Results

1. **CPU Frequency**: Benchmark with performance governor
   ```bash
   sudo cpupower frequency-set -g performance
   ```

2. **Turbo Boost**: Can cause variance; consider disabling
   ```bash
   echo 1 | sudo tee /sys/devices/system/cpu/intel_pturbo/no_turbo
   ```

3. **NUMA**: Pin to a single NUMA node
   ```bash
   numactl --cpubind=0 --membind=0 ./bench_engine
   ```

4. **Background Processes**: Kill unnecessary processes

5. **Thermal Throttling**: Let CPU cool between runs

### Warm-up

Google Benchmark handles warm-up automatically, but for manual timing:

```cpp
// Run once to warm caches
engine.process_events(events);
engine.clear_outputs();

// Now measure
Timer timer;
engine.process_events(events);
double elapsed = timer.elapsed_sec();
```

## Profiling

### Linux perf

```bash
# Record CPU cycles
perf record -g ./bench_engine --benchmark_filter=BM_MixedWorkload

# View report
perf report
```

### Cache Analysis

```bash
perf stat -e cache-misses,cache-references ./bench_engine
```

### Flamegraph

```bash
perf record -F 99 -g ./bench_engine
perf script | stackcollapse-perf.pl | flamegraph.pl > flame.svg
```

## Custom Benchmarks

Add new benchmarks in `bench/bench_engine.cpp`:

```cpp
static void BM_CustomScenario(benchmark::State& state) {
    size_t batch_size = state.range(0);
    
    for (auto _ : state) {
        // Pause timing for setup
        state.PauseTiming();
        MatchingEngine engine;
        auto events = generate_custom_events(batch_size);
        state.ResumeTiming();
        
        // Measured section
        engine.process_events(events);
    }
    
    state.SetItemsProcessed(state.iterations() * batch_size);
}

BENCHMARK(BM_CustomScenario)->Range(1000, 100000);
```

## Comparison Baselines

### What "Good" Looks Like

For a single-threaded C++ matching engine on modern hardware:

| Metric | Good | Great | Exceptional |
|--------|------|-------|-------------|
| Add throughput | 1M/s | 5M/s | 10M+/s |
| Mixed throughput | 500K/s | 2M/s | 5M+/s |
| Avg latency | 1 μs | 200 ns | 100 ns |
| P99 latency | 10 μs | 1 μs | 500 ns |

### Memory Usage

```bash
# Peak memory usage
/usr/bin/time -v ./bench_engine 2>&1 | grep "Maximum resident set size"
```

Expected: ~100-200 MB for 1M order pool.

## Reporting Results

When sharing benchmark results, include:

1. **Hardware**: CPU model, cores, RAM
2. **OS**: Distribution and kernel version
3. **Compiler**: Version and flags
4. **Build type**: Debug/Release
5. **Pool size**: Order pool capacity
6. **Event mix**: Crossing rate, cancel rate

