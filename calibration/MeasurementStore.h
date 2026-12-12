#pragma once

// Measurement records on disk, one JSON file each. Records are immutable: a saved id is never rewritten. Only a
// finished run is stored (valid or inconclusive); an interrupted run is refused, so the last valid measurement of a
// combination always survives. Writes are atomic.

#include <optional>
#include <string>
#include <vector>

#include "MeasurementRecord.h"

namespace reeltease::calibration
{
class MeasurementStore
{
public:
    explicit MeasurementStore(juce::File folder);

    void reload();
    const std::vector<std::string>& problems() const noexcept { return problems_; }

    // Newest first.
    const std::vector<MeasurementRecord>& all() const noexcept { return records_; }
    std::optional<MeasurementRecord> byId(const std::string& id) const;
    // The newest valid record for this interface + deck + cassette (compared by preset id) and deck flow.
    std::optional<MeasurementRecord> latestValid(const presets::PresetSelection& selection, DeckFlow flow) const;

    struct Result
    {
        bool ok = false;
        std::string message;
    };
    Result save(const MeasurementRecord& record);

    // The next free id for a date: "m-YYYYMMDD-NNN".
    std::string nextId(const std::string& date) const;

private:
    juce::File folder_;
    std::vector<MeasurementRecord> records_;
    std::vector<std::string> problems_;
};
} // namespace reeltease::calibration
