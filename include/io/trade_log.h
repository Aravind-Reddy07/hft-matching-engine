#pragma once

#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "io/event.h"

namespace hft {

// ============================================================================
// TradeLog - Buffered trade output to file/stream
// Does not do I/O in hot loop - buffers trades and flushes periodically
// ============================================================================
class TradeLog : public ITradeSink {
public:
    // Default buffer size (number of trades before auto-flush)
    static constexpr size_t DEFAULT_BUFFER_SIZE = 10000;

    TradeLog() = default;
    explicit TradeLog(size_t buffer_size);
    ~TradeLog() override;

    // ========================================================================
    // File operations
    // ========================================================================

    // Open output file
    bool open(const std::string& filename);

    // Close and flush
    void close();

    // Check if file is open
    bool is_open() const { return file_.is_open(); }

    // ========================================================================
    // ITradeSink interface
    // ========================================================================
    void on_trade(const Trade& trade) override;

    // ========================================================================
    // Buffer management
    // ========================================================================

    // Flush buffer to file
    void flush();

    // Get number of trades in buffer
    size_t buffer_count() const { return buffer_.size(); }

    // Get total trades written
    size_t trades_written() const { return trades_written_; }

    // ========================================================================
    // Direct access to buffered trades (for testing)
    // ========================================================================
    const std::vector<Trade>& buffer() const { return buffer_; }

    // Clear buffer without writing
    void clear_buffer() { buffer_.clear(); }

    // ========================================================================
    // CSV formatting
    // ========================================================================

    // Format trade as CSV line
    static std::string format_trade(const Trade& trade);

    // Write CSV header
    void write_header();

private:
    std::ofstream file_;
    std::vector<Trade> buffer_;
    size_t buffer_size_ = DEFAULT_BUFFER_SIZE;
    size_t trades_written_ = 0;
    bool header_written_ = false;
};

// ============================================================================
// L1Log - Buffered L1 (top of book) updates to file
// ============================================================================
class L1Log : public IBookSink {
public:
    static constexpr size_t DEFAULT_BUFFER_SIZE = 10000;

    L1Log() = default;
    explicit L1Log(size_t buffer_size);
    ~L1Log() override;

    // File operations
    bool open(const std::string& filename);
    void close();
    bool is_open() const { return file_.is_open(); }

    // IBookSink interface
    void on_l1_update(const L1Update& update) override;

    // Buffer management
    void flush();
    size_t buffer_count() const { return buffer_.size(); }
    size_t updates_written() const { return updates_written_; }

    // Direct access
    const std::vector<L1Update>& buffer() const { return buffer_; }
    void clear_buffer() { buffer_.clear(); }

    // Formatting
    static std::string format_update(const L1Update& update);
    void write_header();

private:
    std::ofstream file_;
    std::vector<L1Update> buffer_;
    size_t buffer_size_ = DEFAULT_BUFFER_SIZE;
    size_t updates_written_ = 0;
    bool header_written_ = false;
};

}  // namespace hft

