#pragma once

// Original / Prepared comparison that cannot be won by being louder. The Prepared path is offset by the loudness
// difference between the two, so a switch changes the sound and not the level.
//
// Method: integrated loudness (BS.1770-4). Measured = the prepared signal was rendered through the real graph and both
// loudnesses were measured; Approximate = only the original loudness is known and the prepared one is estimated from
// the settings' gain (glue and peak control are not accounted for); Unavailable = nothing to match with, and the
// comparison is refused rather than shown at unequal levels. The two paths are time-aligned (stage latency is
// compensated on the original path), and switching crossfades over 20 ms however fast it is toggled.

#include <array>
#include <atomic>
#include <string>
#include <vector>

#include "preparation/PreparationGraph.h"

namespace reeltease::audio
{
enum class MatchQuality
{
    Measured,
    Approximate,
    Unavailable
};

enum class AuditionPath
{
    Original,
    Prepared
};

struct LoudnessMatch
{
    MatchQuality quality = MatchQuality::Unavailable;
    double compensationDb = 0.0;  // applied to the Prepared path: originalLufs - preparedLufs
    double originalLufs = 0.0;
    double preparedLufs = 0.0;    // measured or estimated
    std::string label;            // what the UI shows, honest about how the match was made

    bool canCompare() const noexcept { return quality != MatchQuality::Unavailable; }
};

inline constexpr double kMaxCompensationDb = 12.0;

// Renders `left`/`right` through a graph configured with `settings` and measures both. Measured.
LoudnessMatch matchByRendering(const std::vector<float>& left, const std::vector<float>& right, double sampleRate,
                               const PreparationSettings& settings, double peakCeilingDb = kDefaultPeakCeilingDb);

// From the original's integrated loudness only. Approximate.
LoudnessMatch matchFromEvidence(double originalLufs, const PreparationSettings& settings);

// No loudness known (not analysed, unreadable, silent, stale).
LoudnessMatch unavailableMatch(const std::string& why);

// For the recording itself: the Prepared path is heard as prepared, with no compensation.
LoudnessMatch recordingMatch();

class LoudnessMatchedAudition
{
public:
    static constexpr int kMaxBlock = 4096;
    static constexpr int kMaxLatency = 4096;

    LoudnessMatchedAudition();

    // Control thread. Not while audio is running through process() on another thread.
    void prepare(double sampleRate);
    // Control thread: the graph's settings and the compensation. A match that cannot compare keeps the Original path.
    bool configure(const PreparationSettings& settings, const LoudnessMatch& match, double peakCeilingDb = kDefaultPeakCeilingDb);
    void select(AuditionPath path) noexcept; // honoured only when the match can compare; crossfades
    void snap(AuditionPath path) noexcept;   // before audio runs: take the path at once, no fade
    AuditionPath selected() const noexcept { return target_.load(std::memory_order_relaxed) ? AuditionPath::Prepared : AuditionPath::Original; }
    int latencySamples() const noexcept { return latency_; }
    // Stage latency of the prepared path in samples (zero today: every stage is zero-latency); the original path is delayed by it.
    bool setPreparedLatency(int samples) noexcept;

    // Audio thread. `left`/`right` carry the ORIGINAL signal in and the audible signal out.
    void process(float* left, float* right, int numSamples) noexcept;

    PreparationGraph& graph() noexcept { return graph_; }
    PreparationReport graphReport() const noexcept { return graph_.report(); }
    const LoudnessMatch& match() const noexcept { return match_; }

private:
    PreparationGraph graph_;
    LoudnessMatch match_;
    std::atomic<bool> target_{false};
    bool canCompare_ = false;
    std::atomic<bool> allowed_{false};
    int latency_ = 0;
    double mix_ = 0.0; // 0 = original, 1 = prepared
    double mixStep_ = 0.0;
    std::atomic<double> compensation_{1.0};
    double compensationSmoothed_ = 1.0;
    double compCoef_ = 0.0;

    std::array<float, kMaxBlock> scratchL_{}, scratchR_{};
    std::vector<float> delayL_, delayR_; // original-path delay, sized once
    int delayPos_ = 0;
};
} // namespace reeltease::audio
