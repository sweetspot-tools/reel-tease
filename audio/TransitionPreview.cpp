#include "TransitionPreview.h"

#include <algorithm>
#include <cmath>

namespace reeltease::audio
{
int transitionCount(const TapeSide& side) noexcept
{
    return side.tracks.size() < 2 ? 0 : static_cast<int>(side.tracks.size()) - 1;
}

std::optional<PreviewPlan> planTransition(const TapeSide& side, int transition, Duration tail, Duration intro)
{
    if (transition < 0 || transition >= transitionCount(side))
        return std::nullopt;
    const auto& from = side.tracks[static_cast<std::size_t>(transition)];
    const auto& to = side.tracks[static_cast<std::size_t>(transition) + 1];

    PreviewPlan plan;
    plan.transition = transition;
    plan.fromTrack = transition;
    plan.toTrack = transition + 1;
    plan.tail = std::min(tail, from.duration);
    plan.intro = std::min(intro, to.duration);
    plan.pause = from.transition.pause;
    return plan;
}

SideTimeline buildPreviewTimeline(const PreviewPlan& plan, const TrackSourceInfo& from, const TrackSourceInfo& to, double deviceRate)
{
    const auto framesFor = [](Duration d, const TrackSourceInfo& info) {
        return std::min(info.frames, static_cast<std::int64_t>(std::llround(d.seconds() * info.sampleRate)));
    };
    const auto tailFrames = framesFor(plan.tail, from);
    const auto introFrames = framesFor(plan.intro, to);

    TimelineTrack tail{tailFrames, from.sampleRate, plan.pause, from.frames - tailFrames};
    TimelineTrack intro{introFrames, to.sampleRate, Duration(), 0};
    return SideTimeline::build(deviceRate, Duration(), Duration(), {tail, intro});
}

void TransitionNavigator::setCount(int count) noexcept
{
    total = count;
    if (index && *index >= total)
        index = total > 0 ? std::optional<int>(total - 1) : std::nullopt;
}

std::optional<int> TransitionNavigator::next() noexcept
{
    if (total <= 0)
        return std::nullopt;
    if (!index)
        return index = 0;
    if (*index + 1 >= total)
        return std::nullopt;
    return index = *index + 1;
}

std::optional<int> TransitionNavigator::previous() noexcept
{
    if (total <= 0)
        return std::nullopt;
    if (!index)
        return index = total - 1;
    if (*index == 0)
        return std::nullopt;
    return index = *index - 1;
}
} // namespace reeltease::audio
