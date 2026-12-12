#include "DeckPreset.h"

#include <cmath>

namespace reeltease::presets
{
const char* toString(HeadConfig h) noexcept { return h == HeadConfig::ThreeHead ? "three-head" : "two-head"; }

const char* toString(NoiseReduction n) noexcept
{
    switch (n)
    {
        case NoiseReduction::None: return "none";
        case NoiseReduction::DolbyB: return "dolby-b";
        case NoiseReduction::DolbyC: return "dolby-c";
        case NoiseReduction::DolbyS: return "dolby-s";
        case NoiseReduction::Other: return "other";
    }
    return "none";
}

namespace
{
std::optional<NoiseReduction> nrFrom(const std::string& s)
{
    for (auto n : {NoiseReduction::None, NoiseReduction::DolbyB, NoiseReduction::DolbyC, NoiseReduction::DolbyS, NoiseReduction::Other})
        if (s == toString(n))
            return n;
    return std::nullopt;
}
} // namespace

std::string validate(const DeckPreset& p)
{
    if (!validId(p.id))
        return "the id must be 1-64 of a-z 0-9 . _ -";
    if (!validName(p.name))
        return "the name must be 1-80 characters";
    if (!p.supportsTypeI && !p.supportsTypeII && !p.supportsTypeIV)
        return "the deck must support at least one tape type";
    if (p.inputChannels < 0 || p.inputChannels > 8 || p.outputChannels < 0 || p.outputChannels > 8)
        return "the channel counts must be between 0 and 8";
    if (p.vuReferenceDbu)
    {
        if (!std::isfinite(p.vuReferenceDbu->value) || p.vuReferenceDbu->value < -20.0 || p.vuReferenceDbu->value > 30.0)
            return "the 0 VU level must be between -20 and +30 dBu";
        if (!validDate(p.vuReferenceDbu->provenance.date) ||
            (p.vuReferenceDbu->provenance.source != Source::Factory && p.vuReferenceDbu->provenance.date.empty()))
            return "the 0 VU level needs a valid date";
    }
    if (p.counter)
    {
        const auto& c = *p.counter;
        if (p.factory)
            return "a factory deck has no counter readings";
        if (c.cassetteMinutes < 10 || c.cassetteMinutes > 180)
            return "the cassette length for the counter readings must be between 10 and 180 minutes";
        if (static_cast<int>(c.points.size()) > kMaxCounterPoints)
            return "there are too many counter readings";
        if (c.provenance.source == Source::Factory || c.provenance.date.empty() || !validDate(c.provenance.date))
            return "the counter readings need a date";
        if (const auto fit = calibration::TapeCounterModel::fit(c.points); !fit.model)
            return "the counter readings: " + fit.reason;
    }
    if (!validDate(p.provenance.date))
        return "the date must be YYYY-MM-DD";
    if (p.factory != (p.provenance.source == Source::Factory))
        return "only factory presets have factory provenance";
    return {};
}

juce::var toVar(const DeckPreset& p)
{
    auto* o = new juce::DynamicObject();
    json::writeHeader(*o, "deck");
    o->setProperty("id", juce::String(p.id));
    o->setProperty("name", juce::String::fromUTF8(p.name.c_str()));
    o->setProperty("heads", toString(p.heads));
    o->setProperty("noiseReduction", toString(p.noiseReduction));
    o->setProperty("supportsTypeI", p.supportsTypeI);
    o->setProperty("supportsTypeII", p.supportsTypeII);
    o->setProperty("supportsTypeIV", p.supportsTypeIV);
    o->setProperty("inputChannels", p.inputChannels);
    o->setProperty("outputChannels", p.outputChannels);
    if (p.vuReferenceDbu)
        o->setProperty("vuReferenceDbu", json::toVar(*p.vuReferenceDbu));
    o->setProperty("meterNote", juce::String::fromUTF8(p.meterNote.c_str()));
    o->setProperty("notes", juce::String::fromUTF8(p.notes.c_str()));
    if (p.counter)
    {
        auto* c = new juce::DynamicObject();
        juce::Array<juce::var> pts;
        for (const auto& pt : p.counter->points)
        {
            auto* e = new juce::DynamicObject();
            e->setProperty("seconds", pt.seconds);
            e->setProperty("counter", pt.counter);
            pts.add(juce::var(e));
        }
        c->setProperty("points", pts);
        c->setProperty("cassetteMinutes", p.counter->cassetteMinutes);
        c->setProperty("provenance", json::toVar(p.counter->provenance));
        o->setProperty("counter", juce::var(c));
    }
    o->setProperty("provenance", json::toVar(p.provenance));
    return juce::var(o);
}

DeckRead deckFromVar(const juce::var& v)
{
    DeckRead r;
    switch (json::checkHeader(v, "deck"))
    {
        case json::Header::Ok: break;
        case json::Header::WrongKind: r.status = ReadStatus::WrongKind; r.message = "this is not a deck preset"; return r;
        case json::Header::UnsupportedVersion: r.status = ReadStatus::UnsupportedVersion; r.message = "written by a newer Reel Tease"; return r;
        case json::Header::Malformed: r.message = "not a preset file"; return r;
    }
    auto& p = r.preset;
    p.id = json::text(v, "id");
    p.name = json::text(v, "name");
    const auto heads = json::text(v, "heads");
    if (heads == "two-head") p.heads = HeadConfig::TwoHead;
    else if (heads == "three-head") p.heads = HeadConfig::ThreeHead;
    else { r.message = "\"heads\" must be two-head or three-head"; return r; }
    const auto nr = nrFrom(json::text(v, "noiseReduction"));
    if (!nr) { r.message = "unknown noise reduction"; return r; }
    p.noiseReduction = *nr;
    const auto flag = [&](const char* key, bool fallback) { return v.hasProperty(key) && v[key].isBool() ? static_cast<bool>(v[key]) : fallback; };
    p.supportsTypeI = flag("supportsTypeI", true);
    p.supportsTypeII = flag("supportsTypeII", true);
    p.supportsTypeIV = flag("supportsTypeIV", false);
    double d = 0.0;
    if (json::number(v, "inputChannels", d)) p.inputChannels = static_cast<int>(d);
    if (json::number(v, "outputChannels", d)) p.outputChannels = static_cast<int>(d);
    if (v.hasProperty("vuReferenceDbu"))
    {
        p.vuReferenceDbu = json::valueFromVar(v["vuReferenceDbu"]);
        if (!p.vuReferenceDbu) { r.message = "vuReferenceDbu is not a valid value with provenance"; return r; }
    }
    p.meterNote = json::text(v, "meterNote");
    p.notes = json::text(v, "notes");
    if (v.hasProperty("counter"))
    {
        const auto& cv = v["counter"];
        CounterCalibration c;
        double minutes = 0.0;
        const auto* pts = cv.isObject() ? cv["points"].getArray() : nullptr;
        const auto cprov = cv.isObject() ? json::provenanceFromVar(cv["provenance"]) : std::nullopt;
        if (pts == nullptr || !json::number(cv, "cassetteMinutes", minutes) || !cprov)
        {
            r.message = "the counter readings are not valid";
            return r;
        }
        c.cassetteMinutes = static_cast<int>(minutes);
        c.provenance = *cprov;
        for (const auto& e : *pts)
        {
            calibration::CounterPoint pt;
            if (!json::number(e, "seconds", pt.seconds) || !json::number(e, "counter", pt.counter))
            {
                r.message = "a counter reading is not valid";
                return r;
            }
            c.points.push_back(pt);
        }
        p.counter = std::move(c);
    }
    const auto prov = json::provenanceFromVar(v["provenance"]);
    if (!prov) { r.message = "the provenance is missing or invalid"; return r; }
    p.provenance = *prov;
    p.factory = prov->source == Source::Factory;
    if (auto e = validate(p); !e.empty()) { r.message = e; return r; }
    r.status = ReadStatus::Ok;
    return r;
}

const std::vector<DeckPreset>& factoryDecks()
{
    static const std::vector<DeckPreset> list = [] {
        DeckPreset two;
        two.id = "generic-two-head";
        two.name = "Generic two-head deck";
        two.heads = HeadConfig::TwoHead;
        two.meterNote = "Meter reference unknown: align the deck once to 0 VU.";
        two.notes = "Record, stop, rewind, play: the test is heard only after it went through the tape.";
        two.factory = true;
        DeckPreset three = two;
        three.id = "generic-three-head";
        three.name = "Generic three-head deck";
        three.heads = HeadConfig::ThreeHead;
        three.notes = "The tape monitor returns what is recorded, live.";
        return std::vector<DeckPreset>{two, three};
    }();
    return list;
}
} // namespace reeltease::presets
