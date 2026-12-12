#pragma once

#include <optional>

#include "Duration.h"
#include "SideTimeline.h"
#include "TapeSide.h"
#include "TrackSource.h"

namespace reeltease::audio
{
// A transition sits between two neighbouring tracks of a side: index i is track i -> track i + 1.
struct PreviewPlan
{
    int transition = 0;
    int fromTrack = 0;
    int toTrack = 1;
    Duration tail;  // end of the first track that is played
    Duration intro; // start of the second track that is played
    Duration pause; // the pause actually configured after the first track
};

int transitionCount(const TapeSide& side) noexcept;

// Nothing for a transition that does not exist. The excerpts are cut down to the length of the tracks.
std::optional<PreviewPlan> planTransition(const TapeSide& side, int transition, Duration tail, Duration intro);

// The excerpt layout in samples. Uses the real length of the files, not the metadata, so the tail is the real end.
SideTimeline buildPreviewTimeline(const PreviewPlan& plan, const TrackSourceInfo& from, const TrackSourceInfo& to, double deviceRate);

// previous/next over the transitions of one side; stops at both ends.
class TransitionNavigator
{
public:
    explicit TransitionNavigator(int count = 0) noexcept : total(count) {}
    void setCount(int count) noexcept;
    std::optional<int> current() const noexcept { return index; }
    std::optional<int> next() noexcept;
    std::optional<int> previous() noexcept;

private:
    int total;
    std::optional<int> index;
};
} // namespace reeltease::audio
