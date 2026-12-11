#include "TapeSide.h"

namespace reeltease
{
Duration sideDuration(const TapeSide& side)
{
    Duration total = side.preRoll;
    for (std::size_t i = 0; i < side.tracks.size(); ++i)
    {
        total += side.tracks[i].duration;
        if (i + 1 < side.tracks.size())
            total += side.tracks[i].transition.pause;
    }
    total += side.postRoll;
    return total;
}

bool fits(const TapeSide& side)
{
    return sideDuration(side) <= side.capacity;
}
} // namespace reeltease
