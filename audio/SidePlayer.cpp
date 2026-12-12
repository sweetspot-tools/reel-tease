#include "SidePlayer.h"

#include <algorithm>

namespace reeltease::audio
{
namespace
{
SideTimeline timelineFor(const TapeSide& side, const std::vector<std::unique_ptr<TrackSource>>& sources, double rate)
{
    std::vector<TimelineTrack> tracks;
    for (std::size_t i = 0; i < sources.size() && i < side.tracks.size(); ++i)
    {
        const auto info = sources[i]->info();
        tracks.push_back({info.frames, info.sampleRate, side.tracks[i].transition.pause});
    }
    return SideTimeline::build(rate, side.preRoll, side.postRoll, tracks);
}

constexpr std::int64_t kProbe = 64;
} // namespace

PreflightResult preflightSide(const TapeSide& side, TrackSourceFactory& factory)
{
    PreflightResult result;
    for (std::size_t i = 0; i < side.tracks.size(); ++i)
    {
        const auto& track = side.tracks[i];
        const auto problem = [&](std::string message) {
            result.problems.push_back({static_cast<int>(i), track.path, std::move(message)});
        };

        std::string error;
        auto source = factory.open(track, error);
        if (!source)
        {
            problem(error.empty() ? "file cannot be opened" : error);
            result.sources.push_back(nullptr);
            continue;
        }

        const auto info = source->info();
        if (info.frames <= 0 || !(info.sampleRate > 0.0))
        {
            problem("file contains no audio");
        }
        else
        {
            std::vector<float> l(kProbe), r(kProbe);
            const auto n = std::min(kProbe, info.frames);
            const bool startOk = source->read(l.data(), r.data(), 0, n) == n;
            const bool endOk = source->read(l.data(), r.data(), info.frames - n, n) == n;
            if (!startOk || !endOk)
                problem("file is damaged or cannot be read to its end");
        }
        result.sources.push_back(std::move(source));
    }
    return result;
}

SidePlayer::SidePlayer(SideTimeline timeline, std::vector<std::unique_ptr<TrackSource>> sources, ReaderMode m)
    : line(std::move(timeline)), mode(m), pool(line, std::move(sources), m)
{
}

SidePlayer::SidePlayer(const TapeSide& side, std::vector<std::unique_ptr<TrackSource>> sources, double deviceRate, ReaderMode m)
    : line(timelineFor(side, sources, deviceRate)), mode(m), pool(line, std::move(sources), m)
{
}

bool SidePlayer::prime(std::chrono::milliseconds timeout)
{
    if (mode == ReaderMode::Manual)
    {
        pool.fill();
        return true;
    }
    return pool.waitUntilPrimed(timeout);
}

void SidePlayer::render(float* const* outputs, int numChannels, int numSamples) noexcept
{
    for (int c = 0; c < numChannels; ++c)
        std::fill(outputs[c], outputs[c] + numSamples, 0.0f);

    const auto& segs = line.segments();
    auto p = pos.load(std::memory_order_relaxed);
    int written = 0;
    bool blockMissed = false;

    while (written < numSamples && p < line.totalSamples())
    {
        while (cursor < segs.size() && p >= segs[cursor].start + segs[cursor].length)
            ++cursor;
        if (cursor >= segs.size())
            break;

        const auto& seg = segs[cursor];
        const auto span = std::min<std::int64_t>(numSamples - written, seg.start + seg.length - p);
        if (seg.kind == SegmentKind::Track && numChannels >= 2)
        {
            const auto lost = pool.pull(seg.streamStart + (p - seg.start), span, outputs[0] + written, outputs[1] + written);
            if (lost > 0)
            {
                blockMissed = true;
                missing.fetch_add(lost, std::memory_order_relaxed);
            }
        }
        p += span;
        written += static_cast<int>(span);
    }

    if (blockMissed)
        underruns.fetch_add(1, std::memory_order_relaxed);
    pos.store(p, std::memory_order_release);
    if (p >= line.totalSamples())
        done.store(true, std::memory_order_release);
}
} // namespace reeltease::audio
