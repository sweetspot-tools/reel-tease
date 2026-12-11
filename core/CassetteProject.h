#pragma once

#include <vector>

#include "TapeSide.h"
#include "Track.h"

namespace reeltease
{
struct CassetteProject
{
    TapeSide sideA;
    TapeSide sideB;
    std::vector<Track> unplaced;

    // New id, never used before in this project.
    TrackId allocateTrackId() noexcept;
    // After loading: make sure allocated ids stay above every id already in use.
    void reserve(TrackId used) noexcept;

    // Throws std::invalid_argument if an id appears more than once across both sides and the unplaced list.
    void validate() const;

    const Track* findTrack(TrackId id) const noexcept;

private:
    std::uint64_t nextId_ = 1;
};
} // namespace reeltease
