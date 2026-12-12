#pragma once

// The first of the three stages: the interface alone, output cabled straight to input. Measures the round-trip delay,
// the level change per channel, left/right balance, and whether the channels are swapped, missing or inverted. Offline,
// from a capture of the sequence played to the interface.

#include <string>

#include "TestSignalGenerator.h"

namespace reeltease::calibration
{
enum class Quality
{
    Ok,
    Inconclusive, // the capture does not allow a trustworthy answer; no numbers are offered as results
    NoSignal      // the sequence is not in the capture at all
};

struct ChannelResult
{
    bool present = false;       // the intended channel carried the signal
    double gainDb = 0.0;        // return level over send level at the reference tone
    bool inverted = false;      // polarity flipped
    double noiseDbfs = -200.0;  // level of the silent stretch before the sequence
};

struct LoopbackResult
{
    Quality quality = Quality::NoSignal;
    std::string message;
    std::int64_t latencySamples = 0;
    ChannelResult left, right;
    double imbalanceDb = 0.0;   // right minus left
    bool swapped = false;       // left went to the right input and the reverse
    double confidence = 0.0;
};

// `captureLeft`/`captureRight`: what the two inputs heard, starting at any time before the sequence began.
LoopbackResult characterizeLoopback(const CalibrationSequence& sequence, const std::vector<float>& captureLeft,
                                    const std::vector<float>& captureRight);
} // namespace reeltease::calibration
