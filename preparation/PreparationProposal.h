#pragma once

#include <optional>
#include <string>
#include <vector>

#include "PreparationEvidence.h"

namespace reeltease::preparation
{
// Rack states. Always shown as text as well as colour.
enum class PreparationClass
{
    Ready,   // nothing to do: passes with no DSP
    Adapt,   // level and housekeeping only
    Finish,  // needs tone / density / peak control as well
    Warning  // cannot be prepared safely or with enough confidence; the user decides
};

const char* toString(PreparationClass c) noexcept;
PreparationClass classFromString(const std::string& s) noexcept; // unknown (e.g. from a newer version) = Warning

struct PreparationProposal
{
    TrackId id;
    PreparationClass classification = PreparationClass::Warning;
    PreparationSettings settings;     // what would be applied; neutral for Ready and Warning
    std::vector<std::string> reasons; // every stage and every decision, in plain words
    double confidence = 1.0;
    bool calibrationKnown = false;    // false: only the digital preparation is described, analog capacity is unknown
    double predictedPeakDb = 0.0;     // sample peak after the proposed gain
    bool stale = false;               // evidence no longer matches the file
};

// The settings the user accepted and the proposal currently on offer are kept apart: regenerating a proposal never
// touches what was accepted, and accepting is explicit.
struct PreparationState
{
    std::optional<PreparationSettings> accepted;
    std::optional<PreparationProposal> proposal;

    void offer(PreparationProposal p) { proposal = std::move(p); } // replaces the proposal only
    // Accepts the current proposal as is. False when there is none, it is a Warning, or its settings are not valid.
    bool acceptProposal();
    // The user's own settings; marked as such.
    bool acceptUser(PreparationSettings s);
    void clearAccepted() { accepted.reset(); }
};
} // namespace reeltease::preparation
