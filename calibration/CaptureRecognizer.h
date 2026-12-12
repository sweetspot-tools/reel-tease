#pragma once

// Recognises a calibration sequence inside a capture whose start is unknown, as when a two-head deck plays back a tape
// that was recorded earlier: which of the sequences it is (by marker variant), where it starts, whether it is whole, and
// how far the tape speed deviates (from the spacing of the start and end markers). It can also undo a small speed error,
// so the rest of the analysis sees the sequence at its nominal pace.

#include <string>
#include <vector>

#include "TestSignalGenerator.h"

namespace reeltease::calibration
{
inline constexpr double kMaxSpeedErrorPercent = 3.0; // beyond this the capture is refused, not corrected

struct Recognition
{
    bool recognised = false;
    bool complete = false;        // both markers found
    int markerVariant = -1;       // 0..7
    std::int64_t start = 0;       // sample of the start marker in the capture
    double speedRatio = 1.0;      // played pace over recorded pace: >1 means the tape ran fast
    double confidence = 0.0;
    std::string message;
};

// `base` supplies sample rate and profile; its markerVariant is ignored (all eight are tried).
Recognition recognise(const SequenceOptions& base, const std::vector<float>& left, const std::vector<float>& right);

// The capture resampled so that positions after `start` are stretched by `speedRatio` back to nominal pace (cubic interpolation).
std::vector<float> correctSpeed(const std::vector<float>& capture, std::int64_t start, double speedRatio);
} // namespace reeltease::calibration
