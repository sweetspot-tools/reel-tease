#include "SideTimeline.h"

#include <cmath>

namespace reeltease::audio
{
std::int64_t SideTimeline::samplesFor(Duration d, double rate)
{
    return static_cast<std::int64_t>(std::llround(static_cast<long double>(d.micros()) * rate / 1.0e6L));
}

std::int64_t SideTimeline::deviceFrames(std::int64_t sourceFrames, double sourceRate, double deviceRate)
{
    if (sameRate(sourceRate, deviceRate))
        return sourceFrames;
    return static_cast<std::int64_t>(std::llround(static_cast<long double>(sourceFrames) * deviceRate / sourceRate));
}

SideTimeline SideTimeline::build(double deviceRate, Duration preRoll, Duration postRoll, const std::vector<TimelineTrack>& tracks)
{
    SideTimeline t;
    t.rate = deviceRate;

    const auto add = [&](SegmentKind kind, int trackIndex, std::int64_t length, std::int64_t sourceStart = 0) {
        if (length <= 0)
            return;
        Segment s;
        s.kind = kind;
        s.trackIndex = trackIndex;
        s.start = t.total;
        s.length = length;
        s.sourceStart = sourceStart;
        if (kind == SegmentKind::Track)
        {
            s.streamStart = t.stream;
            t.stream += length;
        }
        t.segs.push_back(s);
        t.total += length;
    };

    add(SegmentKind::PreRoll, -1, samplesFor(preRoll, deviceRate));
    for (std::size_t i = 0; i < tracks.size(); ++i)
    {
        add(SegmentKind::Track, static_cast<int>(i), deviceFrames(tracks[i].frames, tracks[i].sampleRate, deviceRate),
            tracks[i].firstFrame);
        if (i + 1 < tracks.size()) // the pause after the last track is kept in the project but never played
            add(SegmentKind::Pause, static_cast<int>(i), samplesFor(tracks[i].pauseAfter, deviceRate));
    }
    add(SegmentKind::PostRoll, -1, samplesFor(postRoll, deviceRate));
    return t;
}
} // namespace reeltease::audio
