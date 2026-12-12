#pragma once

#include <optional>
#include <string>
#include <vector>

#include "PresetCommon.h"

namespace reeltease::presets
{
// What is known about an audio interface's analog levels. Without a documented or measured value the digital to
// analog relation is unknown and is not guessed.
struct AudioInterfacePreset
{
    std::string id;
    std::string name;
    std::string deviceMatch;              // part of the device name used to find it again; empty = chosen by hand
    int outputChannels = 2;
    int inputChannels = 2;
    std::optional<Value> outputFullScaleDbu; // analog level of a 0 dBFS output, if documented or measured
    std::optional<Value> inputFullScaleDbu;  // analog level that reads 0 dBFS at the input
    std::string notes;
    Provenance provenance;                    // of the preset as a whole
    bool factory = false;                     // immutable shipped data

    bool operator==(const AudioInterfacePreset&) const noexcept = default;
};

// Empty string when valid, otherwise why not.
std::string validate(const AudioInterfacePreset& p);
juce::var toVar(const AudioInterfacePreset& p);
enum class ReadStatus
{
    Ok,
    Invalid,
    UnsupportedVersion,
    WrongKind
};
struct InterfaceRead
{
    ReadStatus status = ReadStatus::Invalid;
    std::string message;
    AudioInterfacePreset preset;
};
InterfaceRead interfaceFromVar(const juce::var& v);
const std::vector<AudioInterfacePreset>& factoryInterfaces();
} // namespace reeltease::presets
