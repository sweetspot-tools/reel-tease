#pragma once

#include <optional>
#include <string>
#include <vector>

#include "AudioInterfacePreset.h"
#include "TapeCounter.h"

namespace reeltease::presets
{
enum class HeadConfig
{
    TwoHead,   // record/play share a head: no tape monitor, the test passes through the tape and back
    ThreeHead  // separate record and play heads: the tape monitor returns what was recorded, live
};

// Dolby is information for the user and the instructions only. Nothing here encodes or decodes it.
enum class NoiseReduction
{
    None,
    DolbyB,
    DolbyC,
    DolbyS,
    Other
};

const char* toString(HeadConfig h) noexcept;
const char* toString(NoiseReduction n) noexcept;

// What the user read off the deck's own counter at known tape times, for one cassette length. The model that turns
// these into counter values lives in calibration/TapeCounter.*; a factory deck never carries any.
struct CounterCalibration
{
    std::vector<calibration::CounterPoint> points; // time from the start of the tape (seconds), what the counter showed
    int cassetteMinutes = 0;                        // the length of the cassette the readings were taken on (C60 = 60)
    Provenance provenance;
    bool operator==(const CounterCalibration&) const noexcept = default;
};

inline constexpr int kMaxCounterPoints = 12;

struct DeckPreset
{
    std::string id;
    std::string name;
    HeadConfig heads = HeadConfig::TwoHead;
    NoiseReduction noiseReduction = NoiseReduction::None;
    bool supportsTypeI = true, supportsTypeII = true, supportsTypeIV = false;
    int inputChannels = 2, outputChannels = 2;
    std::optional<Value> vuReferenceDbu;       // analog level at which the meter reads 0 VU, if documented or measured
    std::string meterNote;                     // what the meter is (VU, PPM, LED bar) and its reference
    std::string notes;
    std::optional<CounterCalibration> counter; // absent: the deck's counter has not been calibrated
    Provenance provenance;
    bool factory = false;

    bool operator==(const DeckPreset&) const noexcept = default;
};

std::string validate(const DeckPreset& p);
juce::var toVar(const DeckPreset& p);
struct DeckRead
{
    ReadStatus status = ReadStatus::Invalid;
    std::string message;
    DeckPreset preset;
};
DeckRead deckFromVar(const juce::var& v);
const std::vector<DeckPreset>& factoryDecks();
} // namespace reeltease::presets
