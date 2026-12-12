#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "Track.h"

namespace reeltease::audio
{
struct TrackSourceInfo
{
    std::int64_t frames = 0;
    double sampleRate = 0.0;
};

// Random-access decoded audio of one file. Always stereo float: a mono source is duplicated, extra channels dropped.
// read() is only called from the reader thread, never from the audio callback.
class TrackSource
{
public:
    virtual ~TrackSource() = default;
    virtual TrackSourceInfo info() const = 0;
    // Reads up to `count` frames from `start` into left/right; returns how many were really delivered. Fewer than
    // asked (before the end of the file) means the file is damaged.
    virtual std::int64_t read(float* left, float* right, std::int64_t start, std::int64_t count) = 0;
};

class TrackSourceFactory
{
public:
    virtual ~TrackSourceFactory() = default;
    // Opens the file of `track`; null with `error` filled when it cannot be decoded.
    virtual std::unique_ptr<TrackSource> open(const Track& track, std::string& error) = 0;
};
} // namespace reeltease::audio
