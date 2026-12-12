#pragma once

#include <algorithm>
#include <functional>
#include <map>
#include <vector>

#include "TrackSource.h"

namespace reeltease::audio
{
// Audio held in memory: deterministic fixtures for tests and tools, no files involved.
class MemoryTrackSource final : public TrackSource
{
public:
    MemoryTrackSource(std::vector<float> left, std::vector<float> right, double sampleRate)
        : l(std::move(left)), r(std::move(right)), rate(sampleRate)
    {
    }

    TrackSourceInfo info() const override { return {static_cast<std::int64_t>(l.size()), rate}; }

    std::int64_t read(float* left, float* right, std::int64_t start, std::int64_t count) override
    {
        const auto frames = static_cast<std::int64_t>(l.size());
        const auto limit = failFrom >= 0 ? std::min(frames, failFrom) : frames;
        const auto n = std::max<std::int64_t>(0, std::min(count, limit - start));
        for (std::int64_t i = 0; i < n; ++i)
        {
            left[i] = l[static_cast<std::size_t>(start + i)];
            right[i] = r[static_cast<std::size_t>(start + i)];
        }
        return n;
    }

    // Simulates damage: nothing from this frame on can be read.
    void failReadsFrom(std::int64_t frame) { failFrom = frame; }

private:
    std::vector<float> l, r;
    double rate;
    std::int64_t failFrom = -1;
};

// Hands out MemoryTrackSources by track id; ids that were never registered fail to open.
class MemoryTrackSourceFactory final : public TrackSourceFactory
{
public:
    using Maker = std::function<std::unique_ptr<TrackSource>()>;
    void add(TrackId id, Maker maker) { makers[id.value] = std::move(maker); }

    std::unique_ptr<TrackSource> open(const Track& track, std::string& error) override
    {
        const auto it = makers.find(track.id.value);
        if (it == makers.end())
        {
            error = "file cannot be opened";
            return nullptr;
        }
        return it->second();
    }

private:
    std::map<std::uint64_t, Maker> makers;
};
} // namespace reeltease::audio
