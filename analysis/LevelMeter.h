#pragma once

#include <array>
#include <atomic>
#include <limits>

namespace reeltease::analysis
{
constexpr double kSilenceDb = -std::numeric_limits<double>::infinity();

// Sample peak and RMS of a stereo pair, in dBFS. The peak is the largest SAMPLE seen since the last reset, not an
// interpolated true peak, and is labelled that way everywhere. RMS is the mean square over the last 300 ms.
// process() and reset() belong to the audio thread; the readers are safe from any thread. No allocation after
// construction.
class LevelMeter
{
public:
    LevelMeter();
    void prepare(double sampleRate);
    void process(const float* left, const float* right, int n);
    // Clears the peaks (the RMS window is left running).
    void resetPeaks();

    double samplePeakDb(int channel) const { return peak[static_cast<std::size_t>(channel)].load(std::memory_order_relaxed); }
    double rmsDb(int channel) const { return rms[static_cast<std::size_t>(channel)].load(std::memory_order_relaxed); }

private:
    static constexpr int kWindowBlocks = 30; // 30 x 10 ms = 300 ms

    int block = 480; // samples per 10 ms block
    int blockPos = 0;
    std::array<float, 2> peakLinear{};
    std::array<double, 2> blockSum{};
    std::array<std::array<double, kWindowBlocks>, 2> ring{};
    int ringPos = 0;
    int ringCount = 0;

    std::array<std::atomic<double>, 2> peak;
    std::array<std::atomic<double>, 2> rms;
};
} // namespace reeltease::analysis
