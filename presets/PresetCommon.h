#pragma once

// Shared pieces of the preset library: where a value came from, and the helpers that read and write JSON. Every value
// that matters carries its provenance and a date, so a measured number is never mistaken for a factory default.

#include <optional>
#include <string>

#include <juce_core/juce_core.h>

namespace reeltease::presets
{
inline constexpr int kPresetVersion = 1;

enum class Source
{
    Factory,  // shipped generic profile; says nothing about a real device
    Manual,   // typed in by the user from documentation or measurement elsewhere
    User,     // the user's own edit of a preset
    Measured  // produced by a calibration run
};

const char* toString(Source s) noexcept;
std::optional<Source> sourceFromString(const std::string& s) noexcept;

struct Provenance
{
    Source source = Source::Factory;
    std::string date;  // YYYY-MM-DD, empty for factory data
    std::string note;  // where the value comes from (a manual page, a measurement id)
    bool operator==(const Provenance&) const noexcept = default;
};

// A number with its origin.
struct Value
{
    double value = 0.0;
    Provenance provenance;
    bool operator==(const Value&) const noexcept = default;
};

bool validDate(const std::string& s) noexcept; // YYYY-MM-DD with a plausible month and day, or empty
bool validId(const std::string& s) noexcept;   // 1-64 of [a-z0-9._-]
bool validName(const std::string& s) noexcept; // 1-80 characters, no control characters

namespace json
{
juce::var toVar(const Provenance& p);
std::optional<Provenance> provenanceFromVar(const juce::var& v);
juce::var toVar(const Value& v);
std::optional<Value> valueFromVar(const juce::var& v);

bool number(const juce::var& v, const char* key, double& out);
std::string text(const juce::var& v, const char* key);
// Header of a preset object: "kind" matches and "version" is one this build understands.
enum class Header
{
    Ok,
    WrongKind,
    UnsupportedVersion,
    Malformed
};
Header checkHeader(const juce::var& v, const char* kind);
void writeHeader(juce::DynamicObject& o, const char* kind);
} // namespace json
} // namespace reeltease::presets
