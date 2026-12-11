#pragma once

// Pure logic behind the views (no JUCE): how times are shown and typed, how full a side is, where a drop lands.

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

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
} // namespace reeltease::ui
