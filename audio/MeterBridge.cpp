#include "MeterBridge.h"

namespace reeltease::audio
{
void MeterBridge::prepare(double sampleRate)
{
    level.prepare(sampleRate);
    loudness.prepare(sampleRate);
    resetRequested.store(false, std::memory_order_relaxed);
}

void MeterBridge::process(const float* left, const float* right, int numSamples) noexcept
{
    if (resetRequested.exchange(false, std::memory_order_acq_rel))
    {
        level.resetPeaks();
        loudness.resetIntegrated();
    }
    level.process(left, right, numSamples);
    loudness.process(left, right, numSamples);
}

MeterSnapshot MeterBridge::snapshot() const noexcept
{
    MeterSnapshot s;
    for (int c = 0; c < 2; ++c)
    {
        s.samplePeakDb[c] = level.samplePeakDb(c);
        s.rmsDb[c] = level.rmsDb(c);
    }
    s.momentaryLufs = loudness.momentaryLufs();
    s.shortTermLufs = loudness.shortTermLufs();
    s.integratedLufs = loudness.integratedLufs();
    return s;
}
} // namespace reeltease::audio
