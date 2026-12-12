#pragma once

// Turns a measurement into a conservative level recommendation. Everything it says is traceable to the record:
// it never infers certainty from a cassette type or a preset alone, never reports figures for an invalid
// measurement, and says plainly when a number is only a lower bound or an absolute analog level is unknown.

#include <optional>
#include <string>
#include <vector>

#include "MeasurementRecord.h"
#include "PrepareController.h"

namespace reeltease::calibration
{
enum class RecommendationStatus
{
    Recommended,   // clean measurement, nothing to flag
    Caution,       // usable, with things the user should know or fix
    Inconclusive   // no figures
};

struct LevelRecommendation
{
    RecommendationStatus status = RecommendationStatus::Inconclusive;
    std::string summary;
    std::vector<std::string> evidence; // what was measured, per channel
    std::vector<std::string> warnings; // what limits the confidence
    double confidence = 0.0;           // 0..1; 0 when inconclusive
    bool lowerBound = false;           // no saturation was seen: the real limit is higher than the figure
    // Digital level (dBFS) up to which both channels were measured clean; the weaker channel decides.
    std::optional<double> cleanLevelDbfs;
    // Highest peak the preparation should allow, in dBFS (at most -1; half a dB under the clean level).
    std::optional<double> peakCeilingDbfs;
    std::optional<double> zeroVuDbfs;  // only when a guided 0 VU alignment was recorded
    std::string absoluteLevelNote;     // says whether the analog level is known
};

// Measurement or nothing: with no record the answer is "not measured", whatever the presets say.
LevelRecommendation recommend(const std::optional<MeasurementRecord>& record);

// What the preparation engine consumes. Absent for an invalid measurement; `stale` when the chain changed or aged.
std::optional<preparation::CalibrationInput> calibrationInput(const MeasurementRecord& record, const presets::PresetSelection& current,
                                                              const std::string& today);
} // namespace reeltease::calibration
