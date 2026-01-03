#pragma once

#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include "io/event.h"

namespace hft {

// ============================================================================
// CSVReader - Parses event CSV files into Event objects
// Format: seq,timestamp,symbol,event,order_id,side,price,qty
// ============================================================================
class CSVReader {
public:
    CSVReader() = default;
    ~CSVReader();

    // ========================================================================
    // File operations
    // ========================================================================

    // Open a CSV file for reading
    bool open(const std::string& filename);

    // Close the file
    void close();

    // Check if file is open
    bool is_open() const { return file_.is_open(); }

    // ========================================================================
    // Reading
    // ========================================================================

    // Read next event (returns nullopt at EOF or on error)
    std::optional<Event> read_event();

    // Read all events into a vector
    std::vector<Event> read_all();

    // Skip header line (call after open if file has header)
    void skip_header();

    // ========================================================================
    // Static parsing
    // ========================================================================

    // Parse a single CSV line into an Event
    static std::optional<Event> parse_line(const std::string& line);

    // Parse all events from a string
    static std::vector<Event> parse_string(const std::string& content);

    // ========================================================================
    // State
    // ========================================================================

    // Get number of lines read
    size_t lines_read() const { return lines_read_; }

    // Get last error message
    const std::string& last_error() const { return last_error_; }

private:
    std::ifstream file_;
    size_t lines_read_ = 0;
    std::string last_error_;
};

}  // namespace hft

