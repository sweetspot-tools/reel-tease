#pragma once

#include <cmath>

#include "GainLimits.h"

namespace reeltease
{
// How a track is prepared for the tape chain. Every stage is explicit and has a bypass value; a default-constructed
// value changes nothing. Applied only during audition and playback: the source file is never touched.
inline constexpr double kMaxToneTiltDb = 6.0;
inline constexpr double kMaxPeakControlDb = 2.0; // provisional validated ceiling of automatic Peak Control (see Task 6)

enum class PreparationSource
{
    Proposal, // accepted as proposed
    User      // edited by the user after the proposal
};

struct PreparationSettings
{
    bool bypass = false;       // the whole preparation off for this track
    double gainDb = 0.0;       // gain stage; 0 = bypassed
    bool subsonicFilter = false; // DC / subsonic correction
    double toneTiltDb = 0.0;   // gentle spectral tilt, + brighter; 0 = bypassed
    double glueAmount = 0.0;   // density, 0..1; 0 = bypassed
    double peakControlDb = 0.0; // maximum automatic peak reduction, 0..kMaxPeakControlDb; 0 = bypassed
    PreparationSource source = PreparationSource::Proposal;

    // True when no stage does anything.
    bool neutral() const noexcept
    {
        return bypass || (std::abs(gainDb) < 1.0e-9 && !subsonicFilter && std::abs(toneTiltDb) < 1.0e-9 &&
                          glueAmount < 1.0e-9 && peakControlDb < 1.0e-9);
    }
    bool valid() const noexcept
    {
        return std::isfinite(gainDb) && gainDb >= kMinGainDb && gainDb <= kMaxGainDb && std::isfinite(toneTiltDb) &&
               std::abs(toneTiltDb) <= kMaxToneTiltDb && std::isfinite(glueAmount) && glueAmount >= 0.0 && glueAmount <= 1.0 &&
               std::isfinite(peakControlDb) && peakControlDb >= 0.0 && peakControlDb <= kMaxPeakControlDb;
    }
    bool operator==(const PreparationSettings&) const noexcept = default;
};
} // namespace reeltease
