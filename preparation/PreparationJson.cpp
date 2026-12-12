#include "PreparationJson.h"

#include <algorithm>
#include <cmath>

namespace reeltease::preparation
{
namespace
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
double numberOr(const juce::var& v, const char* key, double fallback)
{
    double d = 0.0;
    return number(v, key, d) ? d : fallback;
}
std::string text(const juce::var& v, const char* key)
{
    return v.hasProperty(key) && v[key].isString() ? v[key].toString().toStdString() : std::string();
}
juce::var set(juce::DynamicObject* o)
{
    return juce::var(o);
}
} // namespace

juce::var toVar(const PreparationSettings& s)
{
    auto* o = new juce::DynamicObject();
    o->setProperty("bypass", s.bypass);
    o->setProperty("gainDb", s.gainDb);
    o->setProperty("subsonicFilter", s.subsonicFilter);
    o->setProperty("toneTiltDb", s.toneTiltDb);
    o->setProperty("glueAmount", s.glueAmount);
    o->setProperty("peakControlDb", s.peakControlDb);
    o->setProperty("source", s.source == PreparationSource::User ? "user" : "proposal");
    return set(o);
}

std::optional<PreparationSettings> settingsFromVar(const juce::var& v)
{
    if (!v.isObject())
        return std::nullopt;
    PreparationSettings s;
    if (!number(v, "gainDb", s.gainDb))
        return std::nullopt;
    s.toneTiltDb = numberOr(v, "toneTiltDb", 0.0);
    s.glueAmount = numberOr(v, "glueAmount", 0.0);
    s.peakControlDb = numberOr(v, "peakControlDb", 0.0);
    s.bypass = v.hasProperty("bypass") && v["bypass"].isBool() && static_cast<bool>(v["bypass"]);
    s.subsonicFilter = v.hasProperty("subsonicFilter") && v["subsonicFilter"].isBool() && static_cast<bool>(v["subsonicFilter"]);
    s.source = text(v, "source") == "user" ? PreparationSource::User : PreparationSource::Proposal;
    if (!s.valid())
        return std::nullopt; // out of range is refused, never clamped
    return s;
}

juce::var toVar(const PreparationEvidence& e)
{
    auto* o = new juce::DynamicObject();
    o->setProperty("version", kJsonVersion);
    o->setProperty("id", juce::var(static_cast<juce::int64>(e.id.value)));
    o->setProperty("lufs", e.lufs);
    o->setProperty("rmsDb", e.rmsDb);
    o->setProperty("samplePeakDb", e.samplePeakDb);
    if (e.truePeakDb)
        o->setProperty("truePeakDb", *e.truePeakDb);
    o->setProperty("crestFactorDb", e.crestFactorDb);
    o->setProperty("subsonicRatio", e.subsonicRatio);
    o->setProperty("dcOffset", e.dcOffset);
    o->setProperty("highBandRatio", e.highBandRatio);
    if (e.calibration)
    {
        auto* c = new juce::DynamicObject();
        c->setProperty("id", juce::String(e.calibration->id));
        c->setProperty("analogHeadroomDb", e.calibration->analogHeadroomDb);
        o->setProperty("calibration", juce::var(c));
    }
    o->setProperty("confidence", e.confidence);
    o->setProperty("valid", e.valid);
    o->setProperty("analyzerVersion", juce::String(e.provenance.analyzerVersion));
    o->setProperty("fileSizeBytes", juce::var(static_cast<juce::int64>(e.provenance.fileSizeBytes)));
    o->setProperty("fileModifiedMillis", juce::var(static_cast<juce::int64>(e.provenance.fileModifiedMillis)));
    return set(o);
}

std::optional<PreparationEvidence> evidenceFromVar(const juce::var& v)
{
    if (!v.isObject() || !v.hasProperty("id"))
        return std::nullopt;
    PreparationEvidence e;
    e.id.value = static_cast<std::uint64_t>(static_cast<juce::int64>(v["id"]));
    if (!number(v, "lufs", e.lufs) || !number(v, "rmsDb", e.rmsDb) || !number(v, "samplePeakDb", e.samplePeakDb))
        return std::nullopt;
    double d = 0.0;
    if (number(v, "truePeakDb", d))
        e.truePeakDb = d;
    e.crestFactorDb = numberOr(v, "crestFactorDb", e.samplePeakDb - e.rmsDb);
    e.subsonicRatio = numberOr(v, "subsonicRatio", 0.0);
    e.dcOffset = numberOr(v, "dcOffset", 0.0);
    e.highBandRatio = numberOr(v, "highBandRatio", 0.0);
    if (v.hasProperty("calibration") && v["calibration"].isObject())
    {
        CalibrationReference c;
        c.id = text(v["calibration"], "id");
        if (!number(v["calibration"], "analogHeadroomDb", c.analogHeadroomDb))
            return std::nullopt; // a calibration reference without its margin is not usable
        e.calibration = c;
    }
    e.confidence = std::clamp(numberOr(v, "confidence", 1.0), 0.0, 1.0);
    e.valid = !v.hasProperty("valid") || !v["valid"].isBool() || static_cast<bool>(v["valid"]);
    e.provenance.analyzerVersion = text(v, "analyzerVersion");
    e.provenance.fileSizeBytes = static_cast<std::int64_t>(static_cast<juce::int64>(v.getProperty("fileSizeBytes", juce::var(0))));
    e.provenance.fileModifiedMillis = static_cast<std::int64_t>(static_cast<juce::int64>(v.getProperty("fileModifiedMillis", juce::var(0))));
    return e;
}

juce::var toVar(const PreparationProposal& p)
{
    auto* o = new juce::DynamicObject();
    o->setProperty("version", kJsonVersion);
    o->setProperty("id", juce::var(static_cast<juce::int64>(p.id.value)));
    o->setProperty("class", toString(p.classification));
    o->setProperty("settings", toVar(p.settings));
    juce::Array<juce::var> reasons;
    for (const auto& r : p.reasons)
        reasons.add(juce::String::fromUTF8(r.c_str()));
    o->setProperty("reasons", reasons);
    o->setProperty("confidence", p.confidence);
    o->setProperty("calibrationKnown", p.calibrationKnown);
    o->setProperty("predictedPeakDb", p.predictedPeakDb);
    o->setProperty("stale", p.stale);
    return set(o);
}

std::optional<PreparationProposal> proposalFromVar(const juce::var& v)
{
    if (!v.isObject() || !v.hasProperty("id") || !v.hasProperty("settings"))
        return std::nullopt;
    PreparationProposal p;
    p.id.value = static_cast<std::uint64_t>(static_cast<juce::int64>(v["id"]));
    p.classification = classFromString(text(v, "class"));
    const auto s = settingsFromVar(v["settings"]);
    if (!s)
        return std::nullopt;
    p.settings = *s;
    if (v.hasProperty("reasons") && v["reasons"].isArray())
        for (const auto& r : *v["reasons"].getArray())
            p.reasons.push_back(r.toString().toStdString());
    p.confidence = std::clamp(numberOr(v, "confidence", 1.0), 0.0, 1.0);
    p.calibrationKnown = v.hasProperty("calibrationKnown") && static_cast<bool>(v["calibrationKnown"]);
    p.predictedPeakDb = numberOr(v, "predictedPeakDb", 0.0);
    p.stale = v.hasProperty("stale") && static_cast<bool>(v["stale"]);
    if (text(v, "class") != toString(p.classification))
        p.reasons.push_back("written by a newer version: shown as a warning");
    return p;
}
} // namespace reeltease::preparation
