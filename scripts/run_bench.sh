#!/bin/bash
# run_bench.sh - Run benchmarks with optimal settings

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_ROOT/build"

# Default values
FILTER=""
PIN_CPU=""
OUTPUT_FILE=""
REPETITIONS=""

# Parse arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        -f|--filter)
            FILTER="$2"
            shift 2
            ;;
        -c|--cpu)
            PIN_CPU="$2"
            shift 2
            ;;
        -o|--output)
            OUTPUT_FILE="$2"
            shift 2
            ;;
        -r|--repetitions)
            REPETITIONS="$2"
            shift 2
            ;;
        -h|--help)
            echo "Usage: $0 [options]"
            echo ""
            echo "Options:"
            echo "  -f, --filter PATTERN    Filter benchmarks by name pattern"
            echo "  -c, --cpu NUM           Pin to specific CPU core (Linux only)"
            echo "  -o, --output FILE       Output results to JSON file"
            echo "  -r, --repetitions N     Number of repetitions"
            echo "  -h, --help              Show this help message"
            echo ""
            echo "Examples:"
            echo "  $0"
            echo "  $0 -f BM_MixedWorkload"
            echo "  $0 -c 2 -o results.json"
            echo "  $0 --filter 'BM_.*Latency' --repetitions 5"
            exit 0
            ;;
        *)
            echo "Unknown option: $1"
            exit 1
            ;;
    esac
done

# Check if build exists
if [[ ! -f "$BUILD_DIR/bench_engine" ]]; then
    echo "Benchmark not found. Building..."
    mkdir -p "$BUILD_DIR"
    cd "$BUILD_DIR"
    cmake -DCMAKE_BUILD_TYPE=Release ..
    make -j$(nproc) bench_engine
fi

# Build benchmark arguments
BENCH_ARGS=""
if [[ -n "$FILTER" ]]; then
    BENCH_ARGS="$BENCH_ARGS --benchmark_filter=$FILTER"
fi
if [[ -n "$OUTPUT_FILE" ]]; then
    BENCH_ARGS="$BENCH_ARGS --benchmark_out=$OUTPUT_FILE --benchmark_out_format=json"
fi
if [[ -n "$REPETITIONS" ]]; then
    BENCH_ARGS="$BENCH_ARGS --benchmark_repetitions=$REPETITIONS"
fi

# Build run command
CMD="$BUILD_DIR/bench_engine $BENCH_ARGS"
if [[ -n "$PIN_CPU" ]]; then
    if command -v taskset &> /dev/null; then
        CMD="taskset -c $PIN_CPU $CMD"
        echo "Pinning to CPU $PIN_CPU"
    else
        echo "Warning: taskset not available, running without CPU pinning"
    fi
fi

# System info
echo "=========================================="
echo "HFT Matching Engine Benchmarks"
echo "=========================================="
echo "Date: $(date)"
echo "CPU: $(grep 'model name' /proc/cpuinfo 2>/dev/null | head -1 | cut -d: -f2 | xargs || echo 'Unknown')"
echo "Kernel: $(uname -r)"
echo "Build: Release (O3)"
echo ""

# Run
echo "Running: $CMD"
echo ""
$CMD

