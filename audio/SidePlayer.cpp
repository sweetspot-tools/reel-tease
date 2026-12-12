#include "SidePlayer.h"

#include <algorithm>
#include <cmath>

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

SidePlayer::SidePlayer(SideTimeline timeline, std::vector<std::unique_ptr<TrackSource>> sources, ReaderMode m,
                       std::vector<double> gainsDb, std::vector<std::optional<PreparationSettings>> preparations)
    : line(std::move(timeline)), mode(m), pool(line, std::move(sources), m)
{
    setGains(gainsDb);
    setPreparations(preparations);
}

// One audition path per track, set to the Prepared path at once when the track has accepted settings: a recording
// hears the preparation from the first sample, with no crossfade from the original.
void SidePlayer::setPreparations(const std::vector<std::optional<PreparationSettings>>& preparations)
{
    prepCount = std::max(preparations.size(), trackGainCount);
    prep = std::make_unique<LoudnessMatchedAudition[]>(prepCount);
    for (std::size_t i = 0; i < prepCount; ++i)
    {
        prep[i].prepare(line.deviceRate());
        const PreparationSettings* s = i < preparations.size() && preparations[i] ? &*preparations[i] : nullptr;
        prep[i].configure(s ? *s : PreparationSettings{}, recordingMatch());
        prep[i].snap(s ? AuditionPath::Prepared : AuditionPath::Original);
    }
}

void SidePlayer::setPreparation(int trackIndex, const PreparationSettings& settings, const LoudnessMatch& match)
{
    if (trackIndex >= 0 && static_cast<std::size_t>(trackIndex) < prepCount)
        prep[static_cast<std::size_t>(trackIndex)].configure(settings, match);
}

void SidePlayer::selectPath(AuditionPath path) noexcept
{
    for (std::size_t i = 0; i < prepCount; ++i)
        prep[i].select(path);
}

PreparationReport SidePlayer::preparationReport(int trackIndex) const noexcept
{
    if (trackIndex < 0 || static_cast<std::size_t>(trackIndex) >= prepCount)
        return {};
    return prep[static_cast<std::size_t>(trackIndex)].graphReport();
}

void SidePlayer::setGains(const std::vector<double>& gainsDb)
{
    trackGainCount = gainsDb.size();
    trackGains = std::make_unique<std::atomic<double>[]>(trackGainCount);
    for (std::size_t i = 0; i < trackGainCount; ++i)
        trackGains[i].store(gainsDb[i], std::memory_order_relaxed);
    gain.prepare(line.deviceRate());
}

void SidePlayer::setTrackGainDb(int trackIndex, double gainDb) noexcept
{
    if (trackIndex >= 0 && static_cast<std::size_t>(trackIndex) < trackGainCount)
        trackGains[static_cast<std::size_t>(trackIndex)].store(gainDb, std::memory_order_relaxed);
}

SidePlayer::SidePlayer(const TapeSide& side, std::vector<std::unique_ptr<TrackSource>> sources, double deviceRate, ReaderMode m)
    : line(timelineFor(side, sources, deviceRate)), mode(m), pool(line, std::move(sources), m)
{
    std::vector<double> gains;
    std::vector<std::optional<PreparationSettings>> preparations;
    for (const auto& t : side.tracks)
    {
        gains.push_back(t.gainDb);
        preparations.push_back(t.preparation);
    }
    setGains(gains);
    setPreparations(preparations);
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

            const auto index = static_cast<std::size_t>(seg.trackIndex);
            if (index < prepCount)
                prep[index].process(outputs[0] + written, outputs[1] + written, static_cast<int>(span));
            const double db = index < trackGainCount ? trackGains[index].load(std::memory_order_relaxed) : 0.0;
            if (seg.trackIndex != activeTrack)
            {
                gain.snapToDb(db); // a track starts exactly at its own gain, with no ramp across the join
                activeTrack = seg.trackIndex;
            }
            else
                gain.setTargetDb(db);
            float* left = outputs[0] + written;
            float* right = outputs[1] + written;
            gain.process(left, right, static_cast<int>(span));

            std::int64_t over = 0;
            for (std::int64_t i = 0; i < span; ++i)
                if (std::abs(left[i]) > 1.0f || std::abs(right[i]) > 1.0f)
                    ++over;
            if (over > 0)
                clipped.fetch_add(over, std::memory_order_relaxed);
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
