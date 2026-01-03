#pragma once

#include <cstdint>
#include <string_view>

namespace hft {

// ============================================================================
// Side: Buy or Sell
// ============================================================================
enum class Side : uint8_t {
    BUY = 0,
    SELL = 1
};

constexpr Side opposite_side(Side side) {
    return side == Side::BUY ? Side::SELL : Side::BUY;
}

constexpr std::string_view side_to_string(Side side) {
    return side == Side::BUY ? "BUY" : "SELL";
}

constexpr char side_to_char(Side side) {
    return side == Side::BUY ? 'B' : 'S';
}

inline Side char_to_side(char c) {
    return (c == 'B' || c == 'b') ? Side::BUY : Side::SELL;
}

// ============================================================================
// Event Type: Add, Cancel, Modify
// ============================================================================
enum class EventType : uint8_t {
    ADD = 0,
    CANCEL = 1,
    MODIFY = 2
};

constexpr std::string_view event_type_to_string(EventType type) {
    switch (type) {
        case EventType::ADD: return "ADD";
        case EventType::CANCEL: return "CANCEL";
        case EventType::MODIFY: return "MODIFY";
        default: return "UNKNOWN";
    }
}

inline EventType string_to_event_type(std::string_view str) {
    if (str == "ADD" || str == "add") return EventType::ADD;
    if (str == "CANCEL" || str == "cancel") return EventType::CANCEL;
    if (str == "MODIFY" || str == "modify") return EventType::MODIFY;
    return EventType::ADD;  // Default fallback
}

// ============================================================================
// Order Status
// ============================================================================
enum class OrderStatus : uint8_t {
    NEW = 0,
    PARTIALLY_FILLED = 1,
    FILLED = 2,
    CANCELLED = 3
};

constexpr std::string_view order_status_to_string(OrderStatus status) {
    switch (status) {
        case OrderStatus::NEW: return "NEW";
        case OrderStatus::PARTIALLY_FILLED: return "PARTIALLY_FILLED";
        case OrderStatus::FILLED: return "FILLED";
        case OrderStatus::CANCELLED: return "CANCELLED";
        default: return "UNKNOWN";
    }
}

}  // namespace hft

