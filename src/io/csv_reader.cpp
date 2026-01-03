#include "io/csv_reader.h"

#include <algorithm>
#include <charconv>
#include <sstream>

namespace hft {

CSVReader::~CSVReader() {
    close();
}

bool CSVReader::open(const std::string& filename) {
    close();
    file_.open(filename);
    if (!file_.is_open()) {
        last_error_ = "Failed to open file: " + filename;
        return false;
    }
    lines_read_ = 0;
    return true;
}

void CSVReader::close() {
    if (file_.is_open()) {
        file_.close();
    }
}

void CSVReader::skip_header() {
    if (file_.is_open()) {
        std::string line;
        std::getline(file_, line);
        ++lines_read_;
    }
}

std::optional<Event> CSVReader::read_event() {
    if (!file_.is_open()) {
        return std::nullopt;
    }

    std::string line;
    while (std::getline(file_, line)) {
        ++lines_read_;

        // Skip empty lines and comments
        if (line.empty() || line[0] == '#') {
            continue;
        }

        auto event = parse_line(line);
        if (event) {
            return event;
        }

        last_error_ = "Failed to parse line " + std::to_string(lines_read_) + ": " + line;
    }

    return std::nullopt;
}

std::vector<Event> CSVReader::read_all() {
    std::vector<Event> events;

    while (auto event = read_event()) {
        events.push_back(std::move(*event));
    }

    return events;
}

// Helper function to trim whitespace
static std::string_view trim(std::string_view sv) {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r')) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r')) {
        sv.remove_suffix(1);
    }
    return sv;
}

// Helper to split CSV line into fields
static std::vector<std::string_view> split_csv(std::string_view line) {
    std::vector<std::string_view> fields;
    size_t start = 0;

    for (size_t i = 0; i <= line.size(); ++i) {
        if (i == line.size() || line[i] == ',') {
            fields.push_back(trim(line.substr(start, i - start)));
            start = i + 1;
        }
    }

    return fields;
}

// Helper to parse integer
template <typename T>
static bool parse_int(std::string_view sv, T& value) {
    if (sv.empty()) {
        value = 0;
        return true;  // Empty is valid for optional fields
    }
    auto result = std::from_chars(sv.data(), sv.data() + sv.size(), value);
    return result.ec == std::errc{};
}

std::optional<Event> CSVReader::parse_line(const std::string& line) {
    auto fields = split_csv(line);

    // Expected format: seq,timestamp,symbol,event,order_id,side,price,qty
    // Minimum fields: 5 (seq, timestamp, symbol, event, order_id)
    if (fields.size() < 5) {
        return std::nullopt;
    }

    Event event;

    // Parse sequence number
    if (!parse_int(fields[0], event.seq)) {
        return std::nullopt;
    }

    // Parse timestamp
    if (!parse_int(fields[1], event.timestamp)) {
        return std::nullopt;
    }

    // Symbol
    event.symbol = std::string(fields[2]);

    // Event type
    event.type = string_to_event_type(fields[3]);

    // Order ID
    if (!parse_int(fields[4], event.order_id)) {
        return std::nullopt;
    }

    // For CANCEL, remaining fields are optional
    if (event.type == EventType::CANCEL) {
        return event;
    }

    // Side (field 5)
    if (fields.size() > 5 && !fields[5].empty()) {
        event.side = char_to_side(fields[5][0]);
    }

    // Price (field 6)
    if (fields.size() > 6) {
        parse_int(fields[6], event.price);
    }

    // Quantity (field 7)
    if (fields.size() > 7) {
        parse_int(fields[7], event.qty);
    }

    return event;
}

std::vector<Event> CSVReader::parse_string(const std::string& content) {
    std::vector<Event> events;
    std::istringstream iss(content);
    std::string line;

    while (std::getline(iss, line)) {
        // Skip empty lines, comments, and header
        if (line.empty() || line[0] == '#' || line.find("seq,") == 0) {
            continue;
        }

        if (auto event = parse_line(line)) {
            events.push_back(std::move(*event));
        }
    }

    return events;
}

}  // namespace hft

