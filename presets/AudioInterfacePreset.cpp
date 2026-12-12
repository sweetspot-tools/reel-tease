#include "AudioInterfacePreset.h"

#include <cmath>

namespace reeltease::presets
{
namespace
{
constexpr double kMinDbu = -20.0;
constexpr double kMaxDbu = 30.0;

std::string checkDbu(const std::optional<Value>& v, const char* what)
{
    if (!v)
        return {};
    if (!std::isfinite(v->value) || v->value < kMinDbu || v->value > kMaxDbu)
        return std::string(what) + " must be between -20 and +30 dBu";
    if (!validDate(v->provenance.date) || (v->provenance.source != Source::Factory && v->provenance.date.empty()))
        return std::string(what) + " needs a valid date";
    return {};
}
} // namespace

std::string validate(const AudioInterfacePreset& p)
{
    if (!validId(p.id))
        return "the id must be 1-64 of a-z 0-9 . _ -";
    if (!validName(p.name))
        return "the name must be 1-80 characters";
    if (p.outputChannels < 0 || p.outputChannels > 128 || p.inputChannels < 0 || p.inputChannels > 128)
        return "the channel counts must be between 0 and 128";
    if (auto e = checkDbu(p.outputFullScaleDbu, "the output level"); !e.empty()) return e;
    if (auto e = checkDbu(p.inputFullScaleDbu, "the input level"); !e.empty()) return e;
    if (!validDate(p.provenance.date))
        return "the date must be YYYY-MM-DD";
    if (p.factory != (p.provenance.source == Source::Factory))
        return "only factory presets have factory provenance";
    return {};
}

juce::var toVar(const AudioInterfacePreset& p)
{
    auto* o = new juce::DynamicObject();
    json::writeHeader(*o, "audio-interface");
    o->setProperty("id", juce::String(p.id));
    o->setProperty("name", juce::String::fromUTF8(p.name.c_str()));
    o->setProperty("deviceMatch", juce::String::fromUTF8(p.deviceMatch.c_str()));
    o->setProperty("outputChannels", p.outputChannels);
    o->setProperty("inputChannels", p.inputChannels);
    if (p.outputFullScaleDbu)
        o->setProperty("outputFullScaleDbu", json::toVar(*p.outputFullScaleDbu));
    if (p.inputFullScaleDbu)
        o->setProperty("inputFullScaleDbu", json::toVar(*p.inputFullScaleDbu));
    o->setProperty("notes", juce::String::fromUTF8(p.notes.c_str()));
    o->setProperty("provenance", json::toVar(p.provenance));
    return juce::var(o);
}

InterfaceRead interfaceFromVar(const juce::var& v)
{
    InterfaceRead r;
    switch (json::checkHeader(v, "audio-interface"))
    {
        case json::Header::Ok: break;
        case json::Header::WrongKind: r.status = ReadStatus::WrongKind; r.message = "this is not an audio interface preset"; return r;
        case json::Header::UnsupportedVersion: r.status = ReadStatus::UnsupportedVersion; r.message = "written by a newer Reel Tease"; return r;
        case json::Header::Malformed: r.message = "not a preset file"; return r;
    }
    auto& p = r.preset;
    p.id = json::text(v, "id");
    p.name = json::text(v, "name");
    p.deviceMatch = json::text(v, "deviceMatch");
    p.notes = json::text(v, "notes");
    double d = 0.0;
    if (json::number(v, "outputChannels", d)) p.outputChannels = static_cast<int>(d);
    if (json::number(v, "inputChannels", d)) p.inputChannels = static_cast<int>(d);
    for (auto [key, target] : {std::pair{"outputFullScaleDbu", &p.outputFullScaleDbu}, std::pair{"inputFullScaleDbu", &p.inputFullScaleDbu}})
        if (v.hasProperty(key))
        {
            const auto value = json::valueFromVar(v[key]);
            if (!value)
            {
                r.message = std::string(key) + " is not a valid value with provenance";
                return r;
            }
            *target = value;
        }
    const auto prov = json::provenanceFromVar(v["provenance"]);
    if (!prov)
    {
        r.message = "the provenance is missing or invalid";
        return r;
    }
    p.provenance = *prov;
    p.factory = prov->source == Source::Factory;
    if (auto e = validate(p); !e.empty())
    {
        r.message = e;
        return r;
    }
    r.status = ReadStatus::Ok;
    return r;
}

const std::vector<AudioInterfacePreset>& factoryInterfaces()
{
    static const std::vector<AudioInterfacePreset> list = [] {
        AudioInterfacePreset p;
        p.id = "generic-line-interface";
        p.name = "Generic line interface (levels unknown)";
        p.notes = "No analog level is assumed. Set the documented level, measure it externally, or align the deck once to 0 VU.";
        p.factory = true;
        return std::vector<AudioInterfacePreset>{p};
    }();
    return list;
}
} // namespace reeltease::presets
