#!/bin/bash
# run_tests.sh - Run all unit tests

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_ROOT/build"

# Default values
VERBOSE=false
FILTER=""
BUILD_TYPE="Release"

# Parse arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        -v|--verbose)
            VERBOSE=true
            shift
            ;;
        -f|--filter)
            FILTER="$2"
            shift 2
            ;;
        -d|--debug)
            BUILD_TYPE="Debug"
            shift
            ;;
        -h|--help)
            echo "Usage: $0 [options]"
            echo ""
            echo "Options:"
            echo "  -v, --verbose          Verbose output"
            echo "  -f, --filter PATTERN   Filter tests by name pattern"
            echo "  -d, --debug            Build and run in debug mode"
            echo "  -h, --help             Show this help message"
            echo ""
            echo "Examples:"
            echo "  $0"
            echo "  $0 -v"
            echo "  $0 -f 'FIFO*'"
            echo "  $0 -d -v"
            exit 0
            ;;
        *)
            echo "Unknown option: $1"
            exit 1
            ;;
    esac
done

# Build if needed
if [[ ! -f "$BUILD_DIR/test_order_book" ]]; then
    echo "Tests not found. Building..."
    mkdir -p "$BUILD_DIR"
    cd "$BUILD_DIR"
    cmake -DCMAKE_BUILD_TYPE="$BUILD_TYPE" ..
    make -j$(nproc)
fi

cd "$BUILD_DIR"

# Build ctest arguments
CTEST_ARGS="--output-on-failure"
if [[ "$VERBOSE" == true ]]; then
    CTEST_ARGS="$CTEST_ARGS -V"
fi
if [[ -n "$FILTER" ]]; then
    CTEST_ARGS="$CTEST_ARGS -R $FILTER"
fi

echo "=========================================="
echo "Running HFT Matching Engine Tests"
echo "=========================================="
echo ""

# Run ctest
ctest $CTEST_ARGS

echo ""
echo "All tests passed!"

