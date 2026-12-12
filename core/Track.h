#pragma once

#include <compare>
#include <cstdint>
#include <optional>
#include <string>

#include "Duration.h"
#include "PreparationSettings.h"

namespace reeltease
{
// Identity of a track inside a project. Allocated by the project, never derived from the file name or path.
struct TrackId
{
    std::uint64_t value = 0;
    constexpr auto operator<=>(const TrackId&) const noexcept = default;
};

// Settings of the transition that follows a track. The pause belongs to the preceding track.
struct TransitionSettings
{
    Duration pause = Duration::fromSeconds(2.0);
    Duration previewTail = Duration::fromSeconds(10.0);  // end of this track, played in a transition preview
    Duration previewIntro = Duration::fromSeconds(10.0); // start of the next track
};

struct Track
{
    TrackId id;
    std::string path; // as the user added it; resolved on load
    std::string title;
    std::string artist;
    Duration duration;
    TransitionSettings transition; // "pause after this track"
    // Non-destructive level change in dB; the file is never touched. Linked tracks share one gain (see TrimModel.h).
    double gainDb = 0.0;
    bool trimLinked = true;
    // Tape preparation the user accepted for this track; empty = none. Separate from any regenerated proposal.
    std::optional<PreparationSettings> preparation;
    // The user explicitly accepted that this track may clip digitally when played; recorded in the project. Without it,
    // a predicted clip blocks playback.
    bool clippingOverride = false;
    // Identity of the file when it was last inspected (0 = not recorded); lets a reopened project notice a changed file.
    std::int64_t fileSizeBytes = 0;
    std::int64_t fileModifiedMillis = 0;
};
} // namespace reeltease
