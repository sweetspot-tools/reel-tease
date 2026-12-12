#pragma once

// Pure logic behind the views (no JUCE): how times are shown and typed, how full a side is, where a drop lands.

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>

#include "AudioEngine.h"
#include "Duration.h"

namespace reeltease::ui
{
// "43:12" (minutes:seconds, rounded to the nearest second; hours stay in minutes, as on a cassette counter).
inline std::string formatClock(Duration d)
{
    const auto total = (d.micros() + 500000) / 1000000;
    const auto seconds = total % 60;
    return std::to_string(total / 60) + ":" + (seconds < 10 ? "0" : "") + std::to_string(seconds);
}

// "2.0 s": a pause, one decimal.
inline std::string formatPause(Duration d)
{
    const auto tenths = (d.micros() + 50000) / 100000;
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " s";
}

// What a user types in a pause field: "3", "3.5", "3,5", "3.5 s", "3.5s". Nothing else, nothing negative.
inline std::optional<Duration> parsePause(const std::string& text)
{
    std::string t;
    for (char c : text)
        if (!std::isspace(static_cast<unsigned char>(c)))
            t.push_back(c == ',' ? '.' : c);
    if (!t.empty() && (t.back() == 's' || t.back() == 'S'))
        t.pop_back();
    if (t.empty() || t.size() > 8)
        return std::nullopt;
    bool dot = false;
    for (char c : t)
    {
        if (c == '.' && !dot)
            dot = true;
        else if (!std::isdigit(static_cast<unsigned char>(c)))
            return std::nullopt;
    }
    if (t == ".")
        return std::nullopt;
    const auto seconds = std::stod(t);
    if (seconds > 600.0)
        return std::nullopt;
    return Duration::fromSeconds(seconds);
}

// A capacity bar made of `segments` LEDs.
struct CapacityReading
{
    int litSegments = 0;
    bool over = false;     // the side holds more than the tape
    Duration overBy;       // by how much
    Duration free;         // what is left (zero when over)
};

inline CapacityReading capacityReading(Duration used, Duration capacity, int segments)
{
    CapacityReading r;
    const auto u = used.micros();
    const auto c = capacity.micros();
    r.over = u > c;
    r.overBy = Duration::fromMicros(r.over ? u - c : 0);
    r.free = Duration::fromMicros(r.over ? 0 : c - u);
    if (r.over || (c > 0 && u >= c))
        r.litSegments = segments;
    else if (u > 0 && c > 0)
        r.litSegments = static_cast<int>(std::min<std::int64_t>(segments, (u * segments + c - 1) / c)); // ceil: any use shows
    return r;
}

// A list shows its drop position as a gap between rows: `insertion` counts rows before the gap, with the dragged row
// still in place. The controller wants the index the track ends up at once it has been taken out and put back.
inline std::size_t dropIndex(bool sameList, std::size_t sourceIndex, std::size_t insertion)
{
    return (sameList && sourceIndex < insertion) ? insertion - 1 : insertion;
}

// What the transport strip says about the engine: a status line, the time left, and a warning that must never be
// hidden (underruns and read errors make the recording untrustworthy).
struct TransportReading
{
    std::string status;
    std::string remaining; // "-1:23", or "--:--" when the length of what plays is unknown
    std::string warning;   // empty when nothing is wrong
    std::string counter;   // "COUNTER ~142" while playing, or why there is none; empty when not calibrated
    bool active = false;   // audio is being played right now
};

inline TransportReading transportReading(const audio::TransportSnapshot& t, double sampleRate, int transitionCount)
{
    using audio::EngineState;
    TransportReading r;
    r.active = t.state == EngineState::Playing;

    const char side = t.side == audio::SideId::A ? 'A' : 'B';
    switch (t.state)
    {
    case EngineState::Idle:
    case EngineState::Ready: r.status = "STOPPED"; break;
    case EngineState::Playing:
    case EngineState::Stopping:
        r.status = t.mode == audio::TransportMode::Preview
                       ? "PREVIEW " + std::to_string(t.previewTransition + 1) + "/" + std::to_string(transitionCount)
                       : std::string("PLAYING SIDE ") + side;
        break;
    case EngineState::Finished: r.status = "FINISHED"; break;
    case EngineState::Error: r.status = "DEVICE LOST"; break;
    }

    if (t.totalSamples > 0 && sampleRate > 0.0)
    {
        const auto left = std::max<std::int64_t>(0, t.totalSamples - t.positionSamples);
        r.remaining = "-" + formatClock(Duration::fromSeconds(static_cast<double>(left) / sampleRate));
    }
    else
        r.remaining = "--:--";

    if (t.clippedSamples > 0)
        r.warning = "CLIPPING " + std::to_string(t.clippedSamples) + " SAMPLES - RECORDING NOT TRUSTED";
    else if (t.underruns > 0)
        r.warning = "UNDERRUNS " + std::to_string(t.underruns) + " - RECORDING NOT TRUSTED";
    else if (t.readErrors > 0)
        r.warning = "READ ERRORS - RECORDING NOT TRUSTED";
    else if (t.state == EngineState::Error)
        r.warning = "PLAYBACK STOPPED - POSITION KEPT";
    return r;
}

// "-3.1", or "-inf" when there is nothing to read.
inline std::string formatLevel(double db)
{
    if (!(db > -200.0))
        return "-inf";
    const auto tenths = static_cast<long>(std::lround(db * 10.0));
    const auto magnitude = std::labs(tenths);
    return std::string(tenths < 0 ? "-" : "") + std::to_string(magnitude / 10) + "." + std::to_string(magnitude % 10);
}

// How many of `segments` LEDs a level lights on a scale from `floorDb` (nothing) to 0 dBFS (all of them).
inline int litSegmentsFor(double db, int segments, double floorDb = -60.0)
{
    if (!(db > floorDb))
        return 0;
    if (db >= 0.0)
        return segments;
    const double fraction = (db - floorDb) / (0.0 - floorDb);
    return std::clamp(static_cast<int>(std::ceil(fraction * segments)), 1, segments);
}
} // namespace reeltease::ui
