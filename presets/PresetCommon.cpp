#include "PresetCommon.h"

#include <cctype>
#include <cmath>

namespace reeltease::presets
{
const char* toString(Source s) noexcept
{
    switch (s)
    {
        case Source::Factory: return "factory";
        case Source::Manual: return "manual";
        case Source::User: return "user";
        case Source::Measured: return "measured";
    }
    return "factory";
}

std::optional<Source> sourceFromString(const std::string& s) noexcept
{
    if (s == "factory") return Source::Factory;
    if (s == "manual") return Source::Manual;
    if (s == "user") return Source::User;
    if (s == "measured") return Source::Measured;
    return std::nullopt;
}

bool validDate(const std::string& s) noexcept
{
    if (s.empty())
        return true;
    if (s.size() != 10 || s[4] != '-' || s[7] != '-')
        return false;
    for (std::size_t i : {0u, 1u, 2u, 3u, 5u, 6u, 8u, 9u})
        if (!std::isdigit(static_cast<unsigned char>(s[i])))
            return false;
    const int month = (s[5] - '0') * 10 + (s[6] - '0');
    const int day = (s[8] - '0') * 10 + (s[9] - '0');
    return month >= 1 && month <= 12 && day >= 1 && day <= 31;
}

bool validId(const std::string& s) noexcept
{
    if (s.empty() || s.size() > 64)
        return false;
    for (char c : s)
        if (!(std::islower(static_cast<unsigned char>(c)) || std::isdigit(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-'))
            return false;
    return true;
}

bool validName(const std::string& s) noexcept
{
    if (s.empty() || s.size() > 80)
        return false;
    for (char c : s)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f)
            return false;
    return true;
}

namespace json
{
bool number(const juce::var& v, const char* key, double& out)
{
    if (!v.hasProperty(key))
        return false;
    const auto& x = v[key];
    if (!(x.isInt() || x.isInt64() || x.isDouble()))
        return false;
    out = x;
    return std::isfinite(out);
}

std::string text(const juce::var& v, const char* key)
{
    return v.hasProperty(key) && v[key].isString() ? v[key].toString().toStdString() : std::string();
}

juce::var toVar(const Provenance& p)
{
    auto* o = new juce::DynamicObject();
    o->setProperty("source", toString(p.source));
    o->setProperty("date", juce::String::fromUTF8(p.date.c_str()));
    o->setProperty("note", juce::String::fromUTF8(p.note.c_str()));
    return juce::var(o);
}

std::optional<Provenance> provenanceFromVar(const juce::var& v)
{
    if (!v.isObject())
        return std::nullopt;
    Provenance p;
    const auto source = sourceFromString(text(v, "source"));
    if (!source)
        return std::nullopt;
    p.source = *source;
    p.date = text(v, "date");
    p.note = text(v, "note");
    if (!validDate(p.date))
        return std::nullopt;
    // Anything that is not factory data must say when it was made.
    if (p.source != Source::Factory && p.date.empty())
        return std::nullopt;
    return p;
}

juce::var toVar(const Value& value)
{
    auto* o = new juce::DynamicObject();
    o->setProperty("value", value.value);
    o->setProperty("provenance", toVar(value.provenance));
    return juce::var(o);
}

std::optional<Value> valueFromVar(const juce::var& v)
{
    if (!v.isObject())
        return std::nullopt;
    Value out;
    if (!number(v, "value", out.value))
        return std::nullopt;
    const auto p = provenanceFromVar(v["provenance"]);
    if (!p)
        return std::nullopt;
    out.provenance = *p;
    return out;
}

Header checkHeader(const juce::var& v, const char* kind)
{
    if (!v.isObject())
        return Header::Malformed;
    if (text(v, "kind") != kind)
        return Header::WrongKind;
    double version = 0.0;
    if (!number(v, "version", version) || version < 1.0 || std::abs(version - std::round(version)) > 1.0e-9)
        return Header::Malformed;
    return version > kPresetVersion ? Header::UnsupportedVersion : Header::Ok;
}

void writeHeader(juce::DynamicObject& o, const char* kind)
{
    o.setProperty("kind", kind);
    o.setProperty("version", kPresetVersion);
}
} // namespace json
} // namespace reeltease::presets
