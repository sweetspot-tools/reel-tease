#pragma once

// The signal path that applies an accepted PreparationSettings, per track, in realtime. Explicit stages in a fixed
// order: DC / subsonic -> gain -> tone -> glue -> peak control. A stage whose setting is neutral is skipped and does
// nothing; with everything neutral (or bypass) the samples pass through bit for bit. No allocation, locks or file I/O
// once prepared. The graph reports what each stage is doing so the UI can show it.
//
// Threading: prepare / configure / reset on the control thread, process on the audio thread. A configuration is built
// into one of a few preallocated slots and published with one atomic store; the audio thread takes it at the start of
// a block. Configure at most once per block period (the UI does, a few times a second at most).

#include <array>
#include <atomic>

#include "PreparationSettings.h"

namespace reeltease::audio
{
inline constexpr double kDefaultPeakCeilingDb = -1.0;

struct PreparationReport
{
    bool dcActive = false;
    bool gainActive = false;
    bool toneActive = false;
    bool glueActive = false;
    bool peakActive = false;
    double glueReductionDb = 0.0;   // largest in the last block, >= 0
    double peakReductionDb = 0.0;   // largest in the last block, >= 0
    double maxPeakReductionDb = 0.0; // largest since reset
    bool bypassed = true;           // the graph is passing the signal through untouched
};

class PreparationGraph
{
public:
    PreparationGraph() noexcept;

    void prepare(double sampleRate) noexcept;
    // Refused (false, nothing changes) when the settings are not valid or the ceiling is not a sensible dBFS value.
    bool configure(const PreparationSettings& settings, double peakCeilingDb = kDefaultPeakCeilingDb) noexcept;
    void reset() noexcept; // clear filter and meter state; the configuration stays

    // In place, one channel pair. Non-finite input samples are replaced by silence.
    void process(float* left, float* right, int numSamples) noexcept;

    PreparationReport report() const noexcept;

private:
    struct Config
    {
        bool enabled = false;
        bool dc = false, tone = false, glue = false, peak = false;
        double gainLinear = 1.0;
        // high-pass biquad (20 Hz)
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        // tilt: one-pole crossover and the two band gains
        double toneCoef = 0.0, toneLow = 1.0, toneHigh = 1.0;
        double glueThresholdDb = -20.0, glueSlope = 0.0; // slope = 1 - 1/ratio
        double peakCeilingLinear = 1.0, peakMaxReductionDb = 0.0;
    };
    struct Channel
    {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0; // biquad
        double lowState = 0;                   // tone one-pole
    };

    void applyPending() noexcept;

    double sampleRate_ = 48000.0;
    std::array<Config, 4> slots_{};
    std::atomic<int> published_{0};
    int writeSlot_ = 1;
    int active_ = 0;
    Config cfg_{};

    Channel ch_[2]{};
    double wet_ = 0.0;      // 0 = dry (bypassed), 1 = prepared; ramps so switching never clicks
    double wetStep_ = 0.0;
    double gainSmoothed_ = 1.0;
    double gainCoef_ = 0.0;
    double glueEnv_ = 0.0;  // dB above threshold, smoothed
    double glueAttack_ = 0.0, glueRelease_ = 0.0;
    double peakReduction_ = 0.0; // dB currently applied
    double peakRelease_ = 0.0;

    std::atomic<bool> reportDc_{false}, reportGain_{false}, reportTone_{false}, reportGlue_{false}, reportPeak_{false}, reportBypassed_{true};
    std::atomic<double> reportGlue_dB_{0.0}, reportPeak_dB_{0.0}, reportMaxPeak_dB_{0.0};
};
} // namespace reeltease::audio
