#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "CassetteProject.h"
#include "Duration.h"
#include "Track.h"

namespace reeltease
{
// How the proposals are built (all four keep the tracks whole; a track is never split between sides).
enum class Strategy
{
    PreserveOrder,  // keep the order, choose the best side change
    Balanced,       // make the two sides as even as possible
    FillSideAFirst, // fill side A as much as possible, the rest goes to B
    FreeOrder       // reorder freely to waste the least tape
};

// What counts against a side's capacity besides the tracks and their pauses.
struct SideLayout
{
    Duration capacity = Duration::fromSeconds(45 * 60);
    Duration preRoll;
    Duration postRoll;
};

struct ArrangementRequest
{
    std::vector<Track> tracks; // in their current order; the order is what "moves" are measured against
    SideLayout sideA;
    SideLayout sideB;
    Strategy strategy = Strategy::PreserveOrder;
    std::size_t maxCandidates = 3;
    // Upper bound on search steps. Up to roughly twenty tracks the search finishes well inside it and the result is
    // provably the best for the strategy; beyond it the search stops and returns the best arrangements found so far.
    std::size_t nodeLimit = 3'000'000;
};

// The dimensions of a candidate, kept apart on purpose: nothing is folded into one hidden number.
struct ArrangementScore
{
    std::size_t overflowCount = 0; // tracks left out (includes tracks too long for any side)
    Duration overflowDuration;     // their total length
    Duration residualA;            // free tape on side A
    Duration residualB;
    Duration sideDifference; // |used A - used B|
    std::size_t moves = 0;   // pairs of tracks whose order differs from the request (side A, then side B)
};

struct ArrangementCandidate
{
    std::vector<TrackId> sideA;
    std::vector<TrackId> sideB;
    std::vector<TrackId> overflow; // every track that is not on a side, in the request order
    std::vector<TrackId> tooLong;  // subset of overflow: longer than a whole side, whatever else is moved
    Duration usedA;
    Duration usedB;
    ArrangementScore score;
    bool exhaustive = true; // false: the node limit was hit, this is the best found, not a proven optimum
    std::string explanation;
};

// Ranked best first. Only arrangements that leave out the fewest tracks are proposed. Deterministic. Throws
// std::invalid_argument on duplicate track ids.
std::vector<ArrangementCandidate> arrange(const ArrangementRequest& request);

// All tracks of the project (side A, side B, unplaced, in that order) and its current side layouts.
ArrangementRequest requestFromProject(const CassetteProject& project, Strategy strategy);

// The project with the candidate applied: sides get the candidate's tracks, the overflow becomes unplaced.
CassetteProject applyCandidate(const CassetteProject& project, const ArrangementCandidate& candidate);
} // namespace reeltease
