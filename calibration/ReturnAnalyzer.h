#pragma once

// Analysis of a three-head deck's monitor return: what the deck played back off the tape while it recorded the
// calibration sequence. Builds on the loopback measurement (delay, level, swap, polarity, noise) and adds frequency
// response, distortion and the onset of saturation. A capture that is too noisy to support a number gives
// Inconclusive and no figures, rather than figures that look more certain than they are.

#include <optional>
#include <vector>

#include "InterfaceLoopback.h"

namespace reeltease::calibration
{
inline constexpr double kMinSnrDb = 20.0;          // reference tone over noise floor, per channel
inline constexpr double kSaturationDropDb = 1.0;   // gain compression that counts as saturation
inline constexpr double kSaturationThdPercent = 3.0;

struct ResponsePoint
{
    double hz = 0.0;
    double dbRelative = 0.0; // against 1 kHz
};

struct ChannelAnalysis
{
    double snrDb = 0.0;
    double thdPercent = 0.0;                     // at the reference tone level
    std::vector<ResponsePoint> response;         // octave points, 63 Hz .. 12.5 kHz (below Nyquist)
    std::optional<double> saturationLevelDbfs;   // first step sent at which the return compressed or distorted
    std::optional<double> marginDb;              // from the maximum sent level down to saturation (>= 0): headroom left
};

struct ReturnAnalysis
{
    Quality quality = Quality::NoSignal;
    std::string message;
    LoopbackResult loopback;
    ChannelAnalysis left, right;
};

// Total harmonic distortion of a captured sine at `hz`: harmonics 2..5 over the fundamental, in percent.
double thdPercent(const std::vector<float>& x, std::int64_t from, std::int64_t length, double hz, double sampleRate);

ReturnAnalysis analyzeReturn(const CalibrationSequence& sequence, const std::vector<float>& left, const std::vector<float>& right);
} // namespace reeltease::calibration
