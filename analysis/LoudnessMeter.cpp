#include "LoudnessMeter.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace reeltease::analysis
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kNegInf = -std::numeric_limits<double>::infinity();

// BS.1770 offset: the K-weighted mean square of a full-scale 997 Hz sine pair reads 0 LUFS.
constexpr double kLoudnessOffset = -0.691;
constexpr double kAbsoluteGateLufs = -70.0;
constexpr double kRelativeGateLu = -10.0;

// Analog prototypes of the two stages: the constants of libebur128 (MIT, filter.c), fitted so that the bilinear
// transform at 48 kHz gives the coefficients of the standard; the same prototypes are re-warped for every other rate.
constexpr double kShelfHz = 1681.974450955533;
constexpr double kShelfGainDb = 3.999843853973347;
constexpr double kShelfQ = 0.7071752369554196;
constexpr double kShelfBandExponent = 0.4996667741545416;
constexpr double kHighPassHz = 38.13547087602444;
constexpr double kHighPassQ = 0.5003270373238773;

inline double lufsOf(double energy) { return kLoudnessOffset + 10.0 * std::log10(energy); }

inline double runBiquad(const KBiquad& c, double& s1, double& s2, double x)
{
    const double y = c.b0 * x + s1;
    s1 = c.b1 * x - c.a1 * y + s2;
    s2 = c.b2 * x - c.a2 * y;
    return y;
}
} // namespace

KWeighting designKWeighting(double sampleRate)
{
    KWeighting w;
    { // pre-filter: high shelf
        const double kk = std::tan(kPi * kShelfHz / sampleRate);
        const double vh = std::pow(10.0, kShelfGainDb / 20.0);
        const double vb = std::pow(vh, kShelfBandExponent);
        const double a0 = 1.0 + kk / kShelfQ + kk * kk;
        w.shelf.b0 = (vh + vb * kk / kShelfQ + kk * kk) / a0;
        w.shelf.b1 = 2.0 * (kk * kk - vh) / a0;
        w.shelf.b2 = (vh - vb * kk / kShelfQ + kk * kk) / a0;
        w.shelf.a1 = 2.0 * (kk * kk - 1.0) / a0;
        w.shelf.a2 = (1.0 - kk / kShelfQ + kk * kk) / a0;
    }
    { // RLB: second-order high pass
        const double kk = std::tan(kPi * kHighPassHz / sampleRate);
        const double a0 = 1.0 + kk / kHighPassQ + kk * kk;
        w.highPass.b0 = 1.0;
        w.highPass.b1 = -2.0;
        w.highPass.b2 = 1.0;
        w.highPass.a1 = 2.0 * (kk * kk - 1.0) / a0;
        w.highPass.a2 = (1.0 - kk / kHighPassQ + kk * kk) / a0;
    }
    return w;
}

LoudnessMeter::LoudnessMeter() : momentary(kNegInf), shortTerm(kNegInf), integrated(kNegInf)
{
    k = designKWeighting(48000.0);
}

void LoudnessMeter::prepare(double sampleRate)
{
    k = designKWeighting(sampleRate);
    hop = std::max(1, static_cast<int>(std::lround(0.1 * sampleRate)));
    shelfState = {};
    hpState = {};
    hopPos = 0;
    hopEnergy = 0.0;
    sub.fill(0.0);
    subPos = 0;
    subCount = 0;
    momentary.store(kNegInf, std::memory_order_relaxed);
    shortTerm.store(kNegInf, std::memory_order_relaxed);
    resetIntegrated();
}

void LoudnessMeter::resetIntegrated()
{
    binEnergy.fill(0.0);
    binCount.fill(0);
    // The sub-block in progress started before the reset: it must not reach a gating block.
    sinceReset = -1;
    integrated.store(kNegInf, std::memory_order_relaxed);
}

void LoudnessMeter::process(const float* left, const float* right, int n)
{
    for (int i = 0; i < n; ++i)
    {
        const double in[2] = {static_cast<double>(left[i]), static_cast<double>(right[i])};
        for (int c = 0; c < 2; ++c)
        {
            const double y1 = runBiquad(k.shelf, shelfState[static_cast<std::size_t>(c)].s1, shelfState[static_cast<std::size_t>(c)].s2, in[c]);
            const double y2 = runBiquad(k.highPass, hpState[static_cast<std::size_t>(c)].s1, hpState[static_cast<std::size_t>(c)].s2, y1);
            hopEnergy += y2 * y2;
        }
        if (++hopPos >= hop)
        {
            subBlockDone();
            hopPos = 0;
            hopEnergy = 0.0;
        }
    }
}

void LoudnessMeter::subBlockDone()
{
    sub[static_cast<std::size_t>(subPos)] = hopEnergy;
    subPos = (subPos + 1) % kSubBlocksShortTerm;
    subCount = std::min(subCount + 1, kSubBlocksShortTerm);
    if (sinceReset < kSubBlocksPerBlock)
        ++sinceReset; // saturated: every hop then closes a block

    momentary.store(windowValue(kSubBlocksPerBlock), std::memory_order_relaxed);
    shortTerm.store(windowValue(kSubBlocksShortTerm), std::memory_order_relaxed);

    if (sinceReset >= kSubBlocksPerBlock && subCount >= kSubBlocksPerBlock)
    {
        double sum = 0.0;
        for (int j = 1; j <= kSubBlocksPerBlock; ++j)
            sum += sub[static_cast<std::size_t>((subPos - j + kSubBlocksShortTerm) % kSubBlocksShortTerm)];
        addBlock(sum / (static_cast<double>(kSubBlocksPerBlock) * hop));
        updateIntegrated();
    }
}

// Mean over the last `subBlocks` sub-blocks; nothing until that many have been heard.
double LoudnessMeter::windowValue(int subBlocks) const
{
    if (subCount < subBlocks)
        return kNegInf;
    double sum = 0.0;
    for (int j = 1; j <= subBlocks; ++j)
        sum += sub[static_cast<std::size_t>((subPos - j + kSubBlocksShortTerm) % kSubBlocksShortTerm)];
    const double energy = sum / (static_cast<double>(subBlocks) * hop);
    return energy > 0.0 ? lufsOf(energy) : kNegInf;
}

void LoudnessMeter::addBlock(double energy)
{
    if (!(energy > 0.0))
        return;
    const double lufs = lufsOf(energy);
    if (lufs <= kAbsoluteGateLufs)
        return; // absolute gate
    int bin = static_cast<int>(std::floor((lufs - kHistogramMinLufs) * kBinsPerLu));
    bin = std::clamp(bin, 0, kBins - 1);
    binEnergy[static_cast<std::size_t>(bin)] += energy;
    ++binCount[static_cast<std::size_t>(bin)];
}

void LoudnessMeter::updateIntegrated()
{
    // Mean of the blocks that passed the absolute gate: it sets the relative gate.
    double sum = 0.0;
    std::uint64_t count = 0;
    for (std::size_t b = 0; b < static_cast<std::size_t>(kBins); ++b)
    {
        sum += binEnergy[b];
        count += binCount[b];
    }
    if (count == 0)
    {
        integrated.store(kNegInf, std::memory_order_relaxed);
        return;
    }
    const double relGateLufs = lufsOf(sum / static_cast<double>(count)) + kRelativeGateLu;
    // First bin whose lower edge is at or above the relative gate (the bin that straddles it is decided by the bin:
    // the gate resolution is 0.1 LU).
    const int first = std::clamp(static_cast<int>(std::ceil((relGateLufs - kHistogramMinLufs) * kBinsPerLu - 1e-9)), 0, kBins);
    sum = 0.0;
    count = 0;
    for (std::size_t b = static_cast<std::size_t>(first); b < static_cast<std::size_t>(kBins); ++b)
    {
        sum += binEnergy[b];
        count += binCount[b];
    }
    integrated.store(count ? lufsOf(sum / static_cast<double>(count)) : kNegInf, std::memory_order_relaxed);
}
} // namespace reeltease::analysis
