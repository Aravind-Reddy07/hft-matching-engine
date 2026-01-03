#!/bin/bash
# run_replay.sh - Run the matching engine replay with sample data

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_ROOT/build"

# Default values
INPUT_FILE="${PROJECT_ROOT}/data/sample_events.csv"
TRADE_OUTPUT=""
L1_OUTPUT=""

# Parse arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        -i|--input)
            INPUT_FILE="$2"
            shift 2
            ;;
        -t|--trades)
            TRADE_OUTPUT="$2"
            shift 2
            ;;
        -l|--l1)
            L1_OUTPUT="$2"
            shift 2
            ;;
        -h|--help)
            echo "Usage: $0 [options]"
            echo ""
            echo "Options:"
            echo "  -i, --input FILE    Input events CSV file (default: data/sample_events.csv)"
            echo "  -t, --trades FILE   Output trades CSV file (optional)"
            echo "  -l, --l1 FILE       Output L1 updates CSV file (optional)"
            echo "  -h, --help          Show this help message"
            echo ""
            echo "Examples:"
            echo "  $0"
            echo "  $0 -i custom_events.csv -t trades.csv"
            echo "  $0 --input data/sample_events.csv --trades out/trades.csv --l1 out/l1.csv"
            exit 0
            ;;
        *)
            echo "Unknown option: $1"
            exit 1
            ;;
    esac
done

# Check if build exists
if [[ ! -f "$BUILD_DIR/matching_engine" ]]; then
    echo "Error: matching_engine not found. Building..."
    mkdir -p "$BUILD_DIR"
    cd "$BUILD_DIR"
    cmake -DCMAKE_BUILD_TYPE=Release ..
    make -j$(nproc)
fi

# Check input file
if [[ ! -f "$INPUT_FILE" ]]; then
    echo "Error: Input file not found: $INPUT_FILE"
    exit 1
fi

# Build command
CMD="$BUILD_DIR/matching_engine $INPUT_FILE"
if [[ -n "$TRADE_OUTPUT" ]]; then
    CMD="$CMD $TRADE_OUTPUT"
fi
if [[ -n "$L1_OUTPUT" ]]; then
    if [[ -z "$TRADE_OUTPUT" ]]; then
        echo "Error: L1 output requires trade output to be specified"
        exit 1
    fi
    CMD="$CMD $L1_OUTPUT"
fi

# Run
echo "Running: $CMD"
echo ""
$CMD

