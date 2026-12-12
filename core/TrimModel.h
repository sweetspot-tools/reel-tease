#pragma once

#include <optional>
#include <vector>

#include "CassetteProject.h"

namespace reeltease
{
inline constexpr double kMinGainDb = -24.0;
inline constexpr double kMaxGainDb = 24.0;

// Trim is stored on each track: `gainDb` and `trimLinked`. Tracks are linked by default; all linked tracks, on either
// side or unplaced, share one gain, so moving one moves them all. A detached track keeps the gain it had and moves alone.
// Every function returns whether anything changed.

bool setTrackGain(CassetteProject& project, TrackId id, double gainDb);
bool detachTrack(CassetteProject& project, TrackId id);
// A reconnected track takes the group's current gain (so linked tracks always share one value); if it is the only
// linked track it keeps its own.
bool attachTrack(CassetteProject& project, TrackId id);

struct TrimChange
{
    TrackId id;
    double gainDb = 0.0;
    bool linked = true;
};
// Sets the listed tracks exactly as given (unknown ids are ignored). The caller keeps linked tracks on one value.
bool applyTrimChanges(CassetteProject& project, const std::vector<TrimChange>& changes);

// The gain shared by the linked tracks, if there are any.
std::optional<double> linkedGainDb(const CassetteProject& project);
} // namespace reeltease
