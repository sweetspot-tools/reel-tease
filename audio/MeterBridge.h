#pragma once

#include <atomic>

#include "LevelMeter.h"
#include "LoudnessMeter.h"

namespace reeltease::audio
{
// What the meters read for one stereo program. dBFS / LUFS, -infinity when there is nothing to read.
struct MeterSnapshot
{
    double samplePeakDb[2] = {analysis::kSilenceDb, analysis::kSilenceDb}; // largest sample: NOT a true peak
    double rmsDb[2] = {analysis::kSilenceDb, analysis::kSilenceDb};
    double momentaryLufs = analysis::kSilenceDb;
    double shortTermLufs = analysis::kSilenceDb;
    double integratedLufs = analysis::kSilenceDb;
};

// Carries the meters from the audio thread to the UI without a lock: the audio thread calls process(), any thread
// reads snapshot() or asks for a reset (done by the audio thread at its next block).
class MeterBridge
{
public:
    void prepare(double sampleRate); // not while the callback is running
    void process(const float* left, const float* right, int numSamples) noexcept;
    MeterSnapshot snapshot() const noexcept;
    void requestReset() noexcept { resetRequested.store(true, std::memory_order_release); }

private:
    analysis::LevelMeter level;
    analysis::LoudnessMeter loudness;
    std::atomic<bool> resetRequested{false};
};
} // namespace reeltease::audio
