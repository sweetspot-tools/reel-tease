#pragma once

#include <vector>

#include "Duration.h"
#include "Track.h"

namespace reeltease
{
struct TapeSide
{
    Duration capacity = Duration::fromSeconds(45 * 60);
    Duration preRoll;  // silence before the first track
    Duration postRoll; // silence after the last track
    std::vector<Track> tracks;
};

// Pre-roll + tracks + the pauses between them + post-roll. The last track's pause is kept in the data but not played.
Duration sideDuration(const TapeSide& side);

bool fits(const TapeSide& side);
} // namespace reeltease
