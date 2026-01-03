#!/bin/bash
# build.sh - Build the HFT Matching Engine

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_ROOT/build"

# Default values
BUILD_TYPE="Release"
CLEAN=false
JOBS=$(nproc 2>/dev/null || echo 4)

# Parse arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        -d|--debug)
            BUILD_TYPE="Debug"
            shift
            ;;
        -r|--release)
            BUILD_TYPE="Release"
            shift
            ;;
        -c|--clean)
            CLEAN=true
            shift
            ;;
        -j|--jobs)
            JOBS="$2"
            shift 2
            ;;
        -h|--help)
            echo "Usage: $0 [options]"
            echo ""
            echo "Options:"
            echo "  -d, --debug      Build in debug mode (with sanitizers)"
            echo "  -r, --release    Build in release mode (default)"
            echo "  -c, --clean      Clean build directory first"
            echo "  -j, --jobs N     Number of parallel jobs (default: nproc)"
            echo "  -h, --help       Show this help message"
            echo ""
            echo "Examples:"
            echo "  $0              # Release build"
            echo "  $0 -d           # Debug build"
            echo "  $0 -c -d        # Clean debug build"
            exit 0
            ;;
        *)
            echo "Unknown option: $1"
            exit 1
            ;;
    esac
done

# Clean if requested
if [[ "$CLEAN" == true && -d "$BUILD_DIR" ]]; then
    echo "Cleaning build directory..."
    rm -rf "$BUILD_DIR"
fi

# Create build directory
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

# Configure
echo "Configuring ($BUILD_TYPE)..."
cmake -DCMAKE_BUILD_TYPE="$BUILD_TYPE" ..

# Build
echo "Building with $JOBS parallel jobs..."
make -j"$JOBS"

echo ""
echo "Build complete!"
echo "Executables:"
echo "  $BUILD_DIR/matching_engine"
echo "  $BUILD_DIR/bench_engine"
echo "  $BUILD_DIR/test_order_book"
echo "  $BUILD_DIR/test_matching_engine"
echo "  $BUILD_DIR/test_invariants"

