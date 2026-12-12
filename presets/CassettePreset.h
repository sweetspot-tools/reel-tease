#pragma once

#include <optional>
#include <string>
#include <vector>

#include "DeckPreset.h"

namespace reeltease::presets
{
enum class TapeType
{
    TypeI,   // normal / ferric
    TypeII,  // chrome
    TypeIV   // metal
};

const char* toString(TapeType t) noexcept;

struct CassettePreset
{
    std::string id;
    std::string name;                         // brand and model, as the user writes it
    TapeType type = TapeType::TypeI;
    std::optional<Value> nominalMinutes;      // printed length of both sides together
    std::optional<Value> realMinutesPerSide;  // measured per-side length, if known
    std::optional<Value> biasNote;            // documented bias setting, as a relative number; never assumed
    std::string notes;
    Provenance provenance;
    bool factory = false;

    bool operator==(const CassettePreset&) const noexcept = default;
};

std::string validate(const CassettePreset& p);
juce::var toVar(const CassettePreset& p);
struct CassetteRead
{
    ReadStatus status = ReadStatus::Invalid;
    std::string message;
    CassettePreset preset;
};
CassetteRead cassetteFromVar(const juce::var& v);
const std::vector<CassettePreset>& factoryCassettes();
} // namespace reeltease::presets
