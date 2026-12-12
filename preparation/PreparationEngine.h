#pragma once

// Conservative proposals for preparing a programme for the tape chain. Pure function of the evidence: it never changes
// a track, and everything it decides is explained. Loudness is judged against the programme itself (SequenceContext),
// not against a universal cassette target. A positive gain is never allowed to pass the ceiling; what cannot be
// handled safely or with enough confidence becomes a Warning instead of more processing.

#include <string>
#include <vector>

#include "PreparationProposal.h"
#include "SequenceContext.h"

namespace reeltease::preparation
{
enum class Strength
{
    Gentle,
    Normal,
    Strong
};

const char* toString(Strength s) noexcept;

struct StrengthLimits
{
    double deadbandDb;      // deviations from the reference smaller than this are left alone
    double correctedShare;  // share of the deviation beyond the deadband that is corrected
    double maxGainDb;       // never move a track further than this
    double maxPeakControlDb;
};
StrengthLimits limitsFor(Strength s) noexcept;

inline constexpr double kDigitalCeilingDb = -1.0;  // peak ceiling without a calibration
inline constexpr double kIntentionalOutlierDb = 8.0; // further from the reference than this is taken as intentional
inline constexpr double kClippedPeakDb = -0.05;     // a source peak at or above this is treated as clipped
inline constexpr double kMinConfidenceForCorrection = 0.6;

// Peak ceiling in dBFS: the digital ceiling, lowered by the calibrated analog limit when there is one. The calibration's
// `analogHeadroomDb` is how far 0 dBFS sits below the level where the tape path saturates (negative: above it).
double peakCeilingDb(const PreparationEvidence& evidence) noexcept;

struct PreparationPlan
{
    SequenceContext context;
    std::vector<PreparationProposal> tracks; // same order as the input
    std::vector<std::string> notes;          // sequence-level explanation
};

PreparationPlan recommend(const std::vector<EngineInput>& inputs, Strength strength);
} // namespace reeltease::preparation
