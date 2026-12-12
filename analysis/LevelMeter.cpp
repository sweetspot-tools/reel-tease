#include "LevelMeter.h"

#include <algorithm>
#include <cmath>

namespace reeltease::analysis
{
namespace
{
double toDb(double linear) { return linear > 0.0 ? 20.0 * std::log10(linear) : kSilenceDb; }
} // namespace

LevelMeter::LevelMeter() : peak{{{kSilenceDb}, {kSilenceDb}}}, rms{{{kSilenceDb}, {kSilenceDb}}} {}

void LevelMeter::prepare(double sampleRate)
{
    block = std::max(1, static_cast<int>(std::lround(0.01 * sampleRate)));
    blockPos = 0;
    peakLinear = {};
    blockSum = {};
    for (auto& r : ring)
        r.fill(0.0);
    ringPos = 0;
    ringCount = 0;
    for (std::size_t c = 0; c < 2; ++c)
    {
        peak[c].store(kSilenceDb, std::memory_order_relaxed);
        rms[c].store(kSilenceDb, std::memory_order_relaxed);
    }
}

void LevelMeter::resetPeaks()
{
    peakLinear = {};
    for (auto& p : peak)
        p.store(kSilenceDb, std::memory_order_relaxed);
}

void LevelMeter::process(const float* left, const float* right, int n)
{
    const float* in[2] = {left, right};
    for (int i = 0; i < n; ++i)
    {
        for (std::size_t c = 0; c < 2; ++c)
        {
            const double x = static_cast<double>(in[c][i]);
            blockSum[c] += x * x;
            const float a = std::abs(in[c][i]);
            if (a > peakLinear[c])
            {
                peakLinear[c] = a;
                peak[c].store(toDb(static_cast<double>(a)), std::memory_order_relaxed);
            }
        }
        if (++blockPos >= block)
        {
            for (std::size_t c = 0; c < 2; ++c)
            {
                ring[c][static_cast<std::size_t>(ringPos)] = blockSum[c];
                blockSum[c] = 0.0;
            }
            ringPos = (ringPos + 1) % kWindowBlocks;
            ringCount = std::min(ringCount + 1, kWindowBlocks);
            blockPos = 0;

            for (std::size_t c = 0; c < 2; ++c)
            {
                double sum = 0.0;
                for (double s : ring[c])
                    sum += s;
                const double meanSquare = sum / (static_cast<double>(ringCount) * block);
                rms[c].store(meanSquare > 0.0 ? 10.0 * std::log10(meanSquare) : kSilenceDb, std::memory_order_relaxed);
            }
        }
    }
}
} // namespace reeltease::analysis
