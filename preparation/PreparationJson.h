#pragma once

// JSON for evidence and proposals (kept next to a project as a cache; the project file itself stores only what the
// user accepted). Unknown fields are ignored and unknown classifications become Warning, so a newer version's file
// still loads; a file that lacks required fields is refused.

#include <optional>

#include <juce_core/juce_core.h>

#include "PreparationProposal.h"

namespace reeltease::preparation
{
inline constexpr int kJsonVersion = 1;

juce::var toVar(const PreparationEvidence& e);
std::optional<PreparationEvidence> evidenceFromVar(const juce::var& v);
juce::var toVar(const PreparationProposal& p);
std::optional<PreparationProposal> proposalFromVar(const juce::var& v);
juce::var toVar(const PreparationSettings& s);
std::optional<PreparationSettings> settingsFromVar(const juce::var& v);
} // namespace reeltease::preparation
