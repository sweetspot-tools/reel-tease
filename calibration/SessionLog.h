#pragma once

// A plain, append-only record of what happened before a transfer: each quick check and each time the user went ahead
// against it. One JSON object per line, so a crash can lose at most the last line and never corrupts the rest.

#include <string>
#include <vector>

#include <juce_core/juce_core.h>

#include "QuickCheck.h"

namespace reeltease::calibration
{
struct LogEntry
{
    std::string date;     // YYYY-MM-DD
    std::string kind;     // "quick-check" or "proceed-anyway"
    std::string project;
    std::string outcome;  // PASS / MISMATCH / INCONCLUSIVE
    std::vector<std::string> details; // one line per item that was not a pass
    bool operator==(const LogEntry&) const noexcept = default;
};

class SessionLog
{
public:
    explicit SessionLog(juce::File file) : file_(std::move(file)) {}
    bool append(const LogEntry& entry); // false if it could not be written
    std::vector<LogEntry> read() const; // lines that do not parse are skipped

private:
    juce::File file_;
};

LogEntry entryFor(const QuickCheckResult& result, const std::string& kind, const std::string& project, const std::string& date);
} // namespace reeltease::calibration
