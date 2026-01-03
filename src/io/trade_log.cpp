#include "io/trade_log.h"

#include <iomanip>
#include <sstream>

namespace hft {

// ============================================================================
// TradeLog implementation
// ============================================================================

TradeLog::TradeLog(size_t buffer_size) : buffer_size_(buffer_size) {
    buffer_.reserve(buffer_size);
}

TradeLog::~TradeLog() {
    close();
}

bool TradeLog::open(const std::string& filename) {
    close();
    file_.open(filename);
    if (!file_.is_open()) {
        return false;
    }
    write_header();
    return true;
}

void TradeLog::close() {
    if (file_.is_open()) {
        flush();
        file_.close();
    }
}

void TradeLog::on_trade(const Trade& trade) {
    buffer_.push_back(trade);

    // Auto-flush when buffer is full
    if (buffer_.size() >= buffer_size_ && file_.is_open()) {
        flush();
    }
}

void TradeLog::flush() {
    if (!file_.is_open() || buffer_.empty()) {
        return;
    }

    for (const auto& trade : buffer_) {
        file_ << format_trade(trade) << '\n';
        ++trades_written_;
    }

    file_.flush();
    buffer_.clear();
}

void TradeLog::write_header() {
    if (!file_.is_open() || header_written_) {
        return;
    }
    file_ << "seq,timestamp,symbol,price,qty,aggressor_side,maker_order_id,taker_order_id\n";
    header_written_ = true;
}

std::string TradeLog::format_trade(const Trade& trade) {
    std::ostringstream oss;
    oss << trade.seq << ',' << trade.timestamp << ',' << trade.symbol << ',' << trade.price << ','
        << trade.qty << ',' << side_to_char(trade.aggressor_side) << ',' << trade.maker_order_id
        << ',' << trade.taker_order_id;
    return oss.str();
}

// ============================================================================
// L1Log implementation
// ============================================================================

L1Log::L1Log(size_t buffer_size) : buffer_size_(buffer_size) {
    buffer_.reserve(buffer_size);
}

L1Log::~L1Log() {
    close();
}

bool L1Log::open(const std::string& filename) {
    close();
    file_.open(filename);
    if (!file_.is_open()) {
        return false;
    }
    write_header();
    return true;
}

void L1Log::close() {
    if (file_.is_open()) {
        flush();
        file_.close();
    }
}

void L1Log::on_l1_update(const L1Update& update) {
    buffer_.push_back(update);

    // Auto-flush when buffer is full
    if (buffer_.size() >= buffer_size_ && file_.is_open()) {
        flush();
    }
}

void L1Log::flush() {
    if (!file_.is_open() || buffer_.empty()) {
        return;
    }

    for (const auto& update : buffer_) {
        file_ << format_update(update) << '\n';
        ++updates_written_;
    }

    file_.flush();
    buffer_.clear();
}

void L1Log::write_header() {
    if (!file_.is_open() || header_written_) {
        return;
    }
    file_ << "timestamp,symbol,best_bid_price,best_bid_qty,best_ask_price,best_ask_qty\n";
    header_written_ = true;
}

std::string L1Log::format_update(const L1Update& update) {
    std::ostringstream oss;
    oss << update.timestamp << ',' << update.symbol << ',';

    if (update.best_bid_price != INVALID_PRICE) {
        oss << update.best_bid_price;
    }
    oss << ',';

    if (update.best_bid_qty > 0) {
        oss << update.best_bid_qty;
    }
    oss << ',';

    if (update.best_ask_price != INVALID_PRICE) {
        oss << update.best_ask_price;
    }
    oss << ',';

    if (update.best_ask_qty > 0) {
        oss << update.best_ask_qty;
    }

    return oss.str();
}

}  // namespace hft

