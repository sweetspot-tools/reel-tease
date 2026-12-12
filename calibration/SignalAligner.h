#pragma once

// Finds where a known signal sits inside a capture: the offset, whether it came back inverted, and how sure the match
// is. Offline (FFT based); never run in the audio callback. A match below the confidence floor is reported as not
// found, so a capture that does not contain the signal is never "aligned" to noise.

#include <cstdint>
#include <vector>

namespace reeltease::calibration
{
inline constexpr double kMinAlignConfidence = 0.4;

struct AlignResult
{
    bool found = false;
    std::int64_t offset = 0;  // sample in the capture where the reference starts (may be late, never negative)
    double confidence = 0.0;  // normalised correlation at the peak, 0..1 (absolute value)
    bool inverted = false;    // the best match was the reference with its polarity flipped
    double secondPeakRatio = 0.0; // strongest other peak (outside the main lobe) over the main one: repeats and echoes
};

AlignResult alignSignal(const std::vector<float>& reference, const std::vector<float>& capture);

// Normalised cross-correlation at every lag (see alignSignal); empty when the capture is shorter than the reference.
std::vector<double> normalisedCorrelation(const std::vector<float>& reference, const std::vector<float>& capture);

// The same for several references against one capture (the work is shared); result[i] belongs to references[i].
std::vector<std::vector<double>> normalisedCorrelationMany(const std::vector<std::vector<float>>& references, const std::vector<float>& capture);

// Lags of the correlation peaks at or above `fraction` of the strongest one, at least `guard` samples apart, in order.
std::vector<std::int64_t> peakLags(const std::vector<double>& correlation, double fraction, std::size_t guard);

// Ratio of the correlation at a given lag to the best, for echo checks; 0 outside the capture.
double correlationAt(const std::vector<float>& reference, const std::vector<float>& capture, std::int64_t offset);
} // namespace reeltease::calibration
