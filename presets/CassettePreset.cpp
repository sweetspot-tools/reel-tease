#include "CassettePreset.h"

#include <cmath>

namespace reeltease::presets
{
const char* toString(TapeType t) noexcept
{
    switch (t)
    {
        case TapeType::TypeI: return "type-i";
        case TapeType::TypeII: return "type-ii";
        case TapeType::TypeIV: return "type-iv";
    }
    return "type-i";
}

namespace
{
std::string checkRange(const std::optional<Value>& v, const char* what, double lo, double hi)
{
    if (!v)
        return {};
    if (!std::isfinite(v->value) || v->value < lo || v->value > hi)
        return std::string(what) + " is outside its supported range";
    if (!validDate(v->provenance.date) || (v->provenance.source != Source::Factory && v->provenance.date.empty()))
        return std::string(what) + " needs a valid date";
    return {};
}
} // namespace

std::string validate(const CassettePreset& p)
{
    if (!validId(p.id))
        return "the id must be 1-64 of a-z 0-9 . _ -";
    if (!validName(p.name))
        return "the name must be 1-80 characters";
    if (auto e = checkRange(p.nominalMinutes, "the nominal length", 10.0, 180.0); !e.empty()) return e;
    if (auto e = checkRange(p.realMinutesPerSide, "the real length per side", 5.0, 90.0); !e.empty()) return e;
    if (auto e = checkRange(p.biasNote, "the bias value", -100.0, 100.0); !e.empty()) return e;
    if (!validDate(p.provenance.date))
        return "the date must be YYYY-MM-DD";
    if (p.factory != (p.provenance.source == Source::Factory))
        return "only factory presets have factory provenance";
    return {};
}

juce::var toVar(const CassettePreset& p)
{
    auto* o = new juce::DynamicObject();
    json::writeHeader(*o, "cassette");
    o->setProperty("id", juce::String(p.id));
    o->setProperty("name", juce::String::fromUTF8(p.name.c_str()));
    o->setProperty("type", toString(p.type));
    if (p.nominalMinutes) o->setProperty("nominalMinutes", json::toVar(*p.nominalMinutes));
    if (p.realMinutesPerSide) o->setProperty("realMinutesPerSide", json::toVar(*p.realMinutesPerSide));
    if (p.biasNote) o->setProperty("biasNote", json::toVar(*p.biasNote));
    o->setProperty("notes", juce::String::fromUTF8(p.notes.c_str()));
    o->setProperty("provenance", json::toVar(p.provenance));
    return juce::var(o);
}

CassetteRead cassetteFromVar(const juce::var& v)
{
    CassetteRead r;
    switch (json::checkHeader(v, "cassette"))
    {
        case json::Header::Ok: break;
        case json::Header::WrongKind: r.status = ReadStatus::WrongKind; r.message = "this is not a cassette preset"; return r;
        case json::Header::UnsupportedVersion: r.status = ReadStatus::UnsupportedVersion; r.message = "written by a newer Reel Tease"; return r;
        case json::Header::Malformed: r.message = "not a preset file"; return r;
    }
    auto& p = r.preset;
    p.id = json::text(v, "id");
    p.name = json::text(v, "name");
    const auto type = json::text(v, "type");
    if (type == "type-i") p.type = TapeType::TypeI;
    else if (type == "type-ii") p.type = TapeType::TypeII;
    else if (type == "type-iv") p.type = TapeType::TypeIV;
    else { r.message = "\"type\" must be type-i, type-ii or type-iv"; return r; }
    for (auto [key, target] : {std::pair{"nominalMinutes", &p.nominalMinutes}, std::pair{"realMinutesPerSide", &p.realMinutesPerSide},
                               std::pair{"biasNote", &p.biasNote}})
        if (v.hasProperty(key))
        {
            *target = json::valueFromVar(v[key]);
            if (!*target) { r.message = std::string(key) + " is not a valid value with provenance"; return r; }
        }
    p.notes = json::text(v, "notes");
    const auto prov = json::provenanceFromVar(v["provenance"]);
    if (!prov) { r.message = "the provenance is missing or invalid"; return r; }
    p.provenance = *prov;
    p.factory = prov->source == Source::Factory;
    if (auto e = validate(p); !e.empty()) { r.message = e; return r; }
    r.status = ReadStatus::Ok;
    return r;
}

const std::vector<CassettePreset>& factoryCassettes()
{
    static const std::vector<CassettePreset> list = [] {
        std::vector<CassettePreset> v;
        for (auto [id, name, type] : {std::tuple{"generic-type-i", "Generic Type I (normal)", TapeType::TypeI},
                                      std::tuple{"generic-type-ii", "Generic Type II (chrome)", TapeType::TypeII},
                                      std::tuple{"generic-type-iv", "Generic Type IV (metal)", TapeType::TypeIV}})
        {
            CassettePreset p;
            p.id = id;
            p.name = name;
            p.type = type;
            p.notes = "No tape brand is assumed. Capacity and level headroom come from a measurement, not from the type.";
            p.factory = true;
            v.push_back(p);
        }
        return v;
    }();
    return list;
}
} // namespace reeltease::presets
