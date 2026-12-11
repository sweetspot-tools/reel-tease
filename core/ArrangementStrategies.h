#pragma once

// Internal to the arrangement engine: the search over assignments of tracks to side A, side B or "left out".

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "Arrangement.h"

namespace reeltease::detail
{
inline constexpr std::uint8_t kSideA = 0;
inline constexpr std::uint8_t kSideB = 1;
inline constexpr std::uint8_t kLeftOut = 2;

struct SideBase
{
    std::int64_t capacity = 0;
    std::int64_t rolls = 0; // pre-roll + post-roll
};

// Tracks that can be placed (each fits a side on its own), in the request order, in microseconds.
struct Problem
{
    std::vector<std::int64_t> duration;
    std::vector<std::int64_t> pause;
    SideBase a;
    SideBase b;
    Strategy strategy = Strategy::PreserveOrder;
    std::size_t keep = 3;
    std::size_t nodeLimit = 0;
};

struct Raw
{
    std::vector<std::uint8_t> where; // per placeable track
    std::int64_t usedA = 0;
    std::int64_t usedB = 0;
    std::size_t leftOut = 0;
    std::size_t moves = 0;
};

struct Outcome
{
    std::vector<Raw> ranked; // best first
    bool exhaustive = true;
};

// Ranking keys, ascending, compared lexicographically; ties fall back to the assignment itself, so the order is total.
std::array<std::int64_t, 4> rankKey(const Raw&, const Problem&);

Outcome searchPreserveOrder(const Problem&);
Outcome searchAssignments(const Problem&);
} // namespace reeltease::detail
