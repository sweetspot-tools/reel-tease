/**
 * Reel Tease - loudness meter (ITU-R BS.1770-4 / EBU R128): momentary, short-term and gated integrated LUFS.
 *
 * Adapted from the LUFS meter of Fairy Tapes Happy Ending (same authors, GPL-3.0; used here under the AGPL-3.0, as
 * GPLv3 section 13 allows), which is its own implementation of the published algorithm. The constants of the analog
 * prototypes of the two K-weighting stages (LoudnessMeter.cpp) come from libebur128 (MIT licence, Copyright (c) 2011
 * Jan Kokemueller, https://github.com/jiixyj/libebur128; text in LICENSES/libebur128-MIT.txt); no other code is
 * copied. Changes from Happy Ending: a momentary (400 ms) reading was added, and the namespace and API follow Reel Tease.
 *
 * K-weighting = pre-filter (high shelf) + RLB high pass, then the mean square of each channel (weights 1.0 for L and
 * R) summed. The signal is cut into 100 ms sub-blocks; a gating block is 400 ms = 4 sub-blocks (75 % overlap), the
 * short-term window is 3 s = 30 sub-blocks.
 *
 *  - momentary: mean over the last 400 ms, refreshed every 100 ms; -INFINITY until 400 ms are in.
 *  - short-term: mean over the last 3 s, refreshed every 100 ms; -INFINITY until 3 s are in.
 *  - integrated: gated mean of the 400 ms blocks since the last reset: absolute gate -70 LUFS, then relative gate
 *    10 LU under the mean of the blocks that passed the first one. Block loudness is kept in a fixed histogram
 *    (0.1 LU bins, -70 to +5 LUFS, each bin with the exact energy sum of its blocks), so memory never grows however
 *    long the meter runs. -INFINITY while no block has passed the gates.
 *
 * Threading: process() and resetIntegrated() belong to the audio thread; the readers are safe from any thread. No
 * allocation after construction.
 */

#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace reeltease::analysis
{
// One K-weighting stage: normalised biquad (a0 = 1), y = b0 x + s1; s1 = b1 x - a1 y + s2; s2 = b2 x - a2 y.
struct KBiquad
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
};

struct KWeighting
{
    KBiquad shelf;    // BS.1770 pre-filter (high shelf)
    KBiquad highPass; // RLB weighting
};

// The two biquads of the K-weighting for `sampleRate` (they match the standard's tables at 48 kHz).
KWeighting designKWeighting(double sampleRate);

class LoudnessMeter
{
public:
    LoudnessMeter();

    void prepare(double sampleRate);
    void process(const float* left, const float* right, int n);

    double momentaryLufs() const { return momentary.load(std::memory_order_relaxed); }
    double shortTermLufs() const { return shortTerm.load(std::memory_order_relaxed); }
    double integratedLufs() const { return integrated.load(std::memory_order_relaxed); }
    // Forgets the gated blocks and starts again; the short-term window is not touched.
    void resetIntegrated();

private:
    static constexpr int kSubBlocksPerBlock = 4;   // 400 ms
    static constexpr int kSubBlocksShortTerm = 30; // 3 s
    static constexpr int kBinsPerLu = 10;
    static constexpr double kHistogramMinLufs = -70.0;
    static constexpr double kHistogramMaxLufs = 5.0;
    static constexpr int kBins = static_cast<int>((kHistogramMaxLufs - kHistogramMinLufs) * kBinsPerLu);

    struct Stage
    {
        double s1 = 0.0, s2 = 0.0;
    };

    void subBlockDone();
    void addBlock(double energy);
    void updateIntegrated();
    double windowValue(int subBlocks) const;

    KWeighting k{};
    std::array<Stage, 2> shelfState{};
    std::array<Stage, 2> hpState{};

    int hop = 4800; // samples per sub-block
    int hopPos = 0;
    double hopEnergy = 0.0;                        // K-weighted squares (L + R) of the sub-block in progress
    std::array<double, kSubBlocksShortTerm> sub{}; // ring of completed sub-block energies (sums)
    int subPos = 0;
    int subCount = 0;   // completed sub-blocks, saturates at kSubBlocksShortTerm
    int sinceReset = 0; // completed sub-blocks that started after the last reset

    std::array<double, kBins> binEnergy{}; // sum of the block energies (mean square) per bin
    std::array<std::uint32_t, kBins> binCount{};

    std::atomic<double> momentary;
    std::atomic<double> shortTerm;
    std::atomic<double> integrated;
};
} // namespace reeltease::analysis
