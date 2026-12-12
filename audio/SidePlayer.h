#pragma once

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "SideTimeline.h"
#include "TapeSide.h"
#include "TrackReaderPool.h"
#include "TrackSource.h"

namespace reeltease::audio
{
struct PreflightProblem
{
    int trackIndex = 0;
    std::string path;
    std::string message;
};

struct PreflightResult
{
    std::vector<std::unique_ptr<TrackSource>> sources;
    std::vector<PreflightProblem> problems;
    bool ok() const noexcept { return problems.empty(); }
};

// Opens every file of the side and reads its start and end, so a missing or damaged file is found before the
// recording starts, not midway through the side.
PreflightResult preflightSide(const TapeSide& side, TrackSourceFactory& factory);

// Renders one side as `track -> configured silence -> track`, sample-accurately, into the device's buffers.
// render() is realtime safe: no allocation, no locks, no file access.
class SidePlayer
{
public:
    // For a prepared timeline (transition previews): `sources` are in the order of its Track segments.
    SidePlayer(SideTimeline timeline, std::vector<std::unique_ptr<TrackSource>> sources, ReaderMode mode);
    SidePlayer(const TapeSide& side, std::vector<std::unique_ptr<TrackSource>> sources, double deviceRate, ReaderMode mode);

    void fill() { pool.fill(); } // Manual mode: top up the read-ahead
    bool prime(std::chrono::milliseconds timeout);

    // Writes `numSamples` frames; anything after the end of the side is silence. Channels beyond the first two are silent.
    void render(float* const* outputs, int numChannels, int numSamples) noexcept;

    const SideTimeline& timeline() const noexcept { return line; }
    std::int64_t position() const noexcept { return pos.load(std::memory_order_acquire); }
    bool finished() const noexcept { return done.load(std::memory_order_acquire); }
    std::int64_t underrunBlocks() const noexcept { return underruns.load(std::memory_order_relaxed); }
    std::int64_t underrunSamples() const noexcept { return missing.load(std::memory_order_relaxed); }
    std::int64_t readErrors() const noexcept { return pool.readErrors(); }
    // False once any audio was missing: the recording made from this playback cannot be trusted.
    bool trusted() const noexcept { return underrunBlocks() == 0 && readErrors() == 0; }

private:
    SideTimeline line;
    ReaderMode mode;
    TrackReaderPool pool;
    std::size_t cursor = 0; // index of the segment containing the next sample (audio thread only)
    std::atomic<std::int64_t> pos{0};
    std::atomic<bool> done{false};
    std::atomic<std::int64_t> underruns{0};
    std::atomic<std::int64_t> missing{0};
};
} // namespace reeltease::audio
