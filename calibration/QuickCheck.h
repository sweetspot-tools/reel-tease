#pragma once

// The check before a transfer: a short, quiet measurement against the calibration in use. It answers one question,
// "is the chain still the one that was calibrated?", and says which part changed when it is not. It never changes
// anything and never makes up a pass: a capture it cannot judge is Inconclusive, not Pass.

#include <string>
#include <vector>

#include "CaptureRecognizer.h"
#include "MeasurementRecord.h"

namespace reeltease::calibration
{
inline constexpr double kLevelToleranceDb = 1.0;   // gain shift allowed per channel
inline constexpr double kNoiseToleranceDb = 6.0;   // added noise allowed over the calibration's floor

enum class CheckStatus
{
    Pass,
    Mismatch,     // something changed: the item says what and what to do
    Inconclusive  // the capture cannot support a judgement
};

const char* toString(CheckStatus s) noexcept;

struct CheckItem
{
    std::string id;       // "calibration", "routing", "signal", "channels", "polarity", "level", "noise", "clipping"
    std::string label;
    CheckStatus status = CheckStatus::Inconclusive;
    std::string evidence; // the numbers
    std::string action;   // what to do about it; empty on a pass
};

struct QuickCheckResult
{
    CheckStatus overall = CheckStatus::Inconclusive;
    std::string summary;
    std::vector<CheckItem> items;
    bool passed() const noexcept { return overall == CheckStatus::Pass; }
};

struct QuickCheckInput
{
    const MeasurementRecord* reference = nullptr; // the calibration in use
    presets::PresetSelection current;             // the chain selected now
    RoutingPlan routing;                          // the device and channels in use now
    std::string today;
    const CalibrationSequence* sequence = nullptr; // the quick sequence that was played
    const std::vector<float>* left = nullptr;
    const std::vector<float>* right = nullptr;
};

// Two-head decks: the capture is a tape playback of unknown start; it is recognised and corrected first.
QuickCheckResult quickCheck(const QuickCheckInput& in);
} // namespace reeltease::calibration
