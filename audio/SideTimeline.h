#pragma once

#include <cstdint>
#include <vector>

#include "Duration.h"

namespace reeltease::audio
{
// Exact equality of two sample rates (a rate is a label, not a computed value), without float-equal warnings.
inline bool sameRate(double a, double b) noexcept { return !(a < b) && !(a > b); }

enum class SegmentKind
{
    PreRoll,
    Track,
    Pause,
    PostRoll
};

struct TimelineTrack
{
    std::int64_t frames = 0;    // in the file
    double sampleRate = 0.0;    // of the file
    Duration pauseAfter;        // played between this track and the next
    std::int64_t firstFrame = 0; // where in the file this excerpt begins (0 = the whole file from its start)
};

struct Segment
{
    SegmentKind kind = SegmentKind::Track;
    int trackIndex = -1;            // for Track segments
    std::int64_t start = 0;         // first output sample
    std::int64_t length = 0;        // in output samples
    std::int64_t streamStart = 0;   // Track segments: position in the stream that holds only track audio
    std::int64_t sourceStart = 0;   // Track segments: first frame of the file that is played
};

// The whole side laid out in output samples at the device rate: pre-roll, tracks and the configured pauses, post-roll.
// Every length is rounded once, on its own, so each pause is exactly the configured time and the layout is repeatable.
class SideTimeline
{
public:
    static SideTimeline build(double deviceRate, Duration preRoll, Duration postRoll, const std::vector<TimelineTrack>& tracks);

    static std::int64_t samplesFor(Duration d, double rate);
    static std::int64_t deviceFrames(std::int64_t sourceFrames, double sourceRate, double deviceRate);

    const std::vector<Segment>& segments() const noexcept { return segs; }
    std::int64_t totalSamples() const noexcept { return total; }
    std::int64_t streamSamples() const noexcept { return stream; }
    double deviceRate() const noexcept { return rate; }

private:
    std::vector<Segment> segs;
    std::int64_t total = 0;
    std::int64_t stream = 0;
    double rate = 0.0;
};
} // namespace reeltease::audio
