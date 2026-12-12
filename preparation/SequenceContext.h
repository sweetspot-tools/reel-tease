#pragma once

#include <string>
#include <vector>

#include "PreparationEvidence.h"

namespace reeltease::preparation
{
// What the tracks of one programme look like next to each other. Loudness decisions are relative to this, never to a
// universal target: a programme that is quiet throughout stays quiet.
struct SequenceContext
{
    int analysed = 0;          // tracks with usable evidence
    bool hasReference = false; // at least two usable tracks, so "relative to the others" means something
    double referenceLufs = 0.0; // median integrated loudness of the usable tracks
    double spreadDb = 0.0;     // loudest minus quietest usable track
};

// Evidence that is invalid, stale or has no confidence does not count towards the reference.
struct EngineInput
{
    PreparationEvidence evidence;
    bool stale = false;
};

SequenceContext makeSequenceContext(const std::vector<EngineInput>& inputs);

// One sentence on the programme as a whole.
std::string describe(const SequenceContext& context);

// Whether a piece of evidence takes part in the reference.
bool usable(const EngineInput& input) noexcept;
} // namespace reeltease::preparation
