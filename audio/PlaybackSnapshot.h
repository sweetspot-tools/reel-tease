#pragma once

#include "TapeSide.h"

namespace reeltease::audio
{
enum class SideId
{
    A,
    B
};

// Immutable description of what to play. Built off the audio thread and handed over whole, never edited in place.
struct PlaybackSnapshot
{
    TapeSide sideA;
    TapeSide sideB;

    const TapeSide& side(SideId id) const noexcept { return id == SideId::A ? sideA : sideB; }
};
} // namespace reeltease::audio
