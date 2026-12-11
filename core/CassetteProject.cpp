#include "CassetteProject.h"

#include <set>
#include <stdexcept>

namespace reeltease
{
TrackId CassetteProject::allocateTrackId() noexcept
{
    return TrackId { nextId_++ };
}

void CassetteProject::reserve(TrackId used) noexcept
{
    if (used.value >= nextId_)
        nextId_ = used.value + 1;
}

void CassetteProject::validate() const
{
    std::set<TrackId> seen;
    for (const auto* list : { &sideA.tracks, &sideB.tracks, &unplaced })
        for (const auto& track : *list)
            if (!seen.insert(track.id).second)
                throw std::invalid_argument("duplicate track id");
}

const Track* CassetteProject::findTrack(TrackId id) const noexcept
{
    for (const auto* list : { &sideA.tracks, &sideB.tracks, &unplaced })
        for (const auto& track : *list)
            if (track.id == id)
                return &track;
    return nullptr;
}
} // namespace reeltease
