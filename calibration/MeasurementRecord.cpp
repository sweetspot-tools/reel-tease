#include "MeasurementRecord.h"

#include <algorithm>
#include <cmath>

namespace reeltease::calibration
{
using presets::json::number;
using presets::json::text;

const char* toString(MeasurementStatus s) noexcept
{
    switch (s)
    {
        case MeasurementStatus::Valid: return "valid";
        case MeasurementStatus::Inconclusive: return "inconclusive";
        case MeasurementStatus::Interrupted: return "interrupted";
    }
    return "interrupted";
}
const char* toString(DeckFlow f) noexcept { return f == DeckFlow::TwoHead ? "two-head" : "three-head"; }

bool captureClipped(const std::vector<float>& l, const std::vector<float>& r) noexcept
{
    const auto hit = [](const std::vector<float>& v) {
        return std::any_of(v.begin(), v.end(), [](float x) { return std::abs(x) >= 0.999f; });
    };
    return hit(l) || hit(r);
}

namespace
{
ChannelMeasurement channelFrom(const ChannelAnalysis& a, const ChannelResult& lb, double testedMax, double stepDb, double startDbfs)
{
    ChannelMeasurement c;
    c.gainDb = lb.gainDb;
    c.noiseDbfs = lb.noiseDbfs;
    c.snrDb = a.snrDb;
    c.thdPercent = a.thdPercent;
    c.inverted = lb.inverted;
    c.saturationLevelDbfs = a.saturationLevelDbfs;
    // the step before the first saturated one is the highest level known to be clean
    c.highestCleanDbfs = a.saturationLevelDbfs ? std::max(startDbfs, *a.saturationLevelDbfs - stepDb) : testedMax;
    return c;
}

void baseOf(MeasurementRecord& m, const CalibrationSequence& s, const RunInfo& run)
{
    m.id = run.id;
    m.date = run.date;
    m.flow = run.flow;
    m.sequenceId = s.id;
    m.sampleRate = s.options.sampleRate;
    m.testedMaxDbfs = s.peakLevelDbfs;
    m.selection = run.selection;
    m.device = run.routing.outputDevice;
    m.outputChannels = run.routing.outputChannels;
    m.inputChannels = run.routing.inputChannels;
    m.speedErrorPercent = run.speedErrorPercent;
    m.zeroVuDbfs = run.zeroVuDbfs;
}
} // namespace

MeasurementRecord makeRecord(const CalibrationSequence& s, const ThreeHeadVerdict& v, const RunInfo& run)
{
    MeasurementRecord m;
    baseOf(m, s, run);
    m.message = v.message;
    m.notes = v.notes;
    if (run.captureClipped)
    {
        m.status = MeasurementStatus::Inconclusive;
        m.message = "The input reached full scale during the capture: lower the input gain and run it again.";
        return m;
    }
    if (v.quality != Quality::Ok)
    {
        m.status = MeasurementStatus::Inconclusive;
        if (m.message.empty())
            m.message = "The capture could not be analysed.";
        return m;
    }
    const auto& a = v.analysis;
    m.status = MeasurementStatus::Valid;
    m.left = channelFrom(a.left, a.loopback.left, s.peakLevelDbfs, s.options.stepDb, s.options.startLevelDbfs);
    m.right = channelFrom(a.right, a.loopback.right, s.peakLevelDbfs, s.options.stepDb, s.options.startLevelDbfs);
    m.latencySamples = a.loopback.latencySamples;
    m.imbalanceDb = a.loopback.imbalanceDb;
    m.swapped = a.loopback.swapped;
    return m;
}

MeasurementRecord makeInterrupted(const CalibrationSequence& s, const RunInfo& run, const std::string& reason)
{
    MeasurementRecord m;
    baseOf(m, s, run);
    m.status = MeasurementStatus::Interrupted;
    m.message = reason;
    return m;
}

// ---- validation and JSON ----------------------------------------------------------------------------------------------

std::string validate(const MeasurementRecord& r)
{
    if (!presets::validId(r.id)) return "the measurement id is not valid";
    if (r.date.empty() || !presets::validDate(r.date)) return "the measurement needs a valid date";
    if (!(r.sampleRate >= 8000.0 && r.sampleRate <= 384000.0)) return "the sample rate is out of range";
    if (r.message.size() > 400) return "the message is too long";
    if ((!r.outputChannels.empty() && r.outputChannels.size() != 2) || (!r.inputChannels.empty() && r.inputChannels.size() != 2))
        return "the channel lists need two channels each";
    if (r.status != MeasurementStatus::Valid)
        return {};
    const auto channel = [](const ChannelMeasurement& c, const char* name) -> std::string {
        for (double x : {c.gainDb, c.noiseDbfs, c.snrDb, c.thdPercent, c.highestCleanDbfs})
            if (!std::isfinite(x)) return std::string(name) + " has a value that is not a number";
        if (c.gainDb < -80.0 || c.gainDb > 60.0) return std::string(name) + " gain is out of range";
        if (c.thdPercent < 0.0 || c.thdPercent > 1000.0) return std::string(name) + " distortion is out of range";
        if (c.highestCleanDbfs > 0.0) return std::string(name) + " clean level is above full scale";
        if (c.saturationLevelDbfs && (!std::isfinite(*c.saturationLevelDbfs) || *c.saturationLevelDbfs > 0.0))
            return std::string(name) + " saturation level is out of range";
        return {};
    };
    if (auto e = channel(r.left, "left"); !e.empty()) return e;
    if (auto e = channel(r.right, "right"); !e.empty()) return e;
    if (!std::isfinite(r.testedMaxDbfs) || r.testedMaxDbfs > 0.0) return "the strongest tested level is out of range";
    if (r.zeroVuDbfs && (!std::isfinite(*r.zeroVuDbfs) || *r.zeroVuDbfs > 0.0 || *r.zeroVuDbfs < -60.0)) return "the 0 VU level is out of range";
    if (std::abs(r.speedErrorPercent) > 50.0) return "the speed error is out of range";
    return {};
}

namespace
{
juce::var channelVar(const ChannelMeasurement& c)
{
    auto* o = new juce::DynamicObject();
    o->setProperty("gainDb", c.gainDb);
    o->setProperty("noiseDbfs", c.noiseDbfs);
    o->setProperty("snrDb", c.snrDb);
    o->setProperty("thdPercent", c.thdPercent);
    o->setProperty("inverted", c.inverted);
    if (c.saturationLevelDbfs) o->setProperty("saturationLevelDbfs", *c.saturationLevelDbfs);
    o->setProperty("highestCleanDbfs", c.highestCleanDbfs);
    return juce::var(o);
}

bool channelFromVar(const juce::var& v, ChannelMeasurement& c)
{
    if (!v.isObject()) return false;
    if (!number(v, "gainDb", c.gainDb) || !number(v, "noiseDbfs", c.noiseDbfs) || !number(v, "snrDb", c.snrDb) ||
        !number(v, "thdPercent", c.thdPercent) || !number(v, "highestCleanDbfs", c.highestCleanDbfs))
        return false;
    if (!v["inverted"].isBool()) return false;
    c.inverted = static_cast<bool>(v["inverted"]);
    if (v.hasProperty("saturationLevelDbfs"))
    {
        double s = 0.0;
        if (!number(v, "saturationLevelDbfs", s)) return false;
        c.saturationLevelDbfs = s;
    }
    return true;
}
} // namespace

juce::var toVar(const MeasurementRecord& r)
{
    auto* o = new juce::DynamicObject();
    presets::json::writeHeader(*o, "measurement");
    o->setProperty("measurementVersion", kMeasurementVersion);
    o->setProperty("id", juce::String::fromUTF8(r.id.c_str()));
    o->setProperty("date", juce::String::fromUTF8(r.date.c_str()));
    o->setProperty("status", toString(r.status));
    o->setProperty("flow", toString(r.flow));
    o->setProperty("sequenceId", juce::String(std::to_string(r.sequenceId))); // 64-bit: kept as text
    o->setProperty("sampleRate", r.sampleRate);
    o->setProperty("testedMaxDbfs", r.testedMaxDbfs);
    o->setProperty("selection", presets::toVar(r.selection));
    o->setProperty("device", juce::String::fromUTF8(r.device.c_str()));
    juce::Array<juce::var> outs, ins;
    for (int c : r.outputChannels) outs.add(c);
    for (int c : r.inputChannels) ins.add(c);
    o->setProperty("outputChannels", juce::var(outs));
    o->setProperty("inputChannels", juce::var(ins));
    o->setProperty("message", juce::String::fromUTF8(r.message.c_str()));
    juce::Array<juce::var> notes;
    for (const auto& n : r.notes) notes.add(juce::String::fromUTF8(n.c_str()));
    o->setProperty("notes", juce::var(notes));
    if (r.status == MeasurementStatus::Valid)
    {
        o->setProperty("left", channelVar(r.left));
        o->setProperty("right", channelVar(r.right));
        o->setProperty("latencySamples", static_cast<double>(r.latencySamples));
        o->setProperty("imbalanceDb", r.imbalanceDb);
        o->setProperty("swapped", r.swapped);
        o->setProperty("speedErrorPercent", r.speedErrorPercent);
        if (r.zeroVuDbfs) o->setProperty("zeroVuDbfs", *r.zeroVuDbfs);
    }
    return juce::var(o);
}

RecordRead recordFromVar(const juce::var& v)
{
    RecordRead out;
    const auto fail = [&](std::string m) { out.message = std::move(m); return out; };
    switch (presets::json::checkHeader(v, "measurement"))
    {
        case presets::json::Header::Ok: break;
        case presets::json::Header::UnsupportedVersion: return fail("written by a newer Reel Tease");
        case presets::json::Header::WrongKind:
        case presets::json::Header::Malformed: return fail("not a measurement");
    }
    double mv = 0.0;
    if (!number(v, "measurementVersion", mv) || mv < 1.0 || mv > kMeasurementVersion)
        return fail("a measurement version this build does not understand");
    auto& m = out.record;
    m.id = text(v, "id");
    m.date = text(v, "date");
    const auto status = text(v, "status");
    if (status == "valid") m.status = MeasurementStatus::Valid;
    else if (status == "inconclusive") m.status = MeasurementStatus::Inconclusive;
    else if (status == "interrupted") m.status = MeasurementStatus::Interrupted;
    else return fail("unknown status");
    const auto flow = text(v, "flow");
    if (flow == "two-head") m.flow = DeckFlow::TwoHead;
    else if (flow == "three-head") m.flow = DeckFlow::ThreeHead;
    else return fail("unknown deck flow");
    try { m.sequenceId = std::stoull(text(v, "sequenceId")); } catch (...) { return fail("the sequence id is not valid"); }
    if (!number(v, "sampleRate", m.sampleRate) || !number(v, "testedMaxDbfs", m.testedMaxDbfs)) return fail("a number is missing");
    const auto sel = presets::selectionFromVar(v["selection"]);
    if (!sel.ok) return fail("selection: " + sel.message);
    m.selection = sel.selection;
    m.device = text(v, "device");
    if (v["outputChannels"].isArray()) for (const auto& c : *v["outputChannels"].getArray()) m.outputChannels.push_back(static_cast<int>(c));
    if (v["inputChannels"].isArray()) for (const auto& c : *v["inputChannels"].getArray()) m.inputChannels.push_back(static_cast<int>(c));
    m.message = text(v, "message");
    if (v["notes"].isArray())
        for (const auto& n : *v["notes"].getArray()) m.notes.push_back(n.toString().toStdString());
    if (m.status == MeasurementStatus::Valid)
    {
        double latency = 0.0;
        if (!channelFromVar(v["left"], m.left) || !channelFromVar(v["right"], m.right)) return fail("a channel is missing or invalid");
        if (!number(v, "latencySamples", latency) || !number(v, "imbalanceDb", m.imbalanceDb) || !number(v, "speedErrorPercent", m.speedErrorPercent))
            return fail("a number is missing");
        m.latencySamples = static_cast<std::int64_t>(latency);
        if (!v["swapped"].isBool()) return fail("\"swapped\" is not true or false");
        m.swapped = static_cast<bool>(v["swapped"]);
        if (v.hasProperty("zeroVuDbfs"))
        {
            double z = 0.0;
            if (!number(v, "zeroVuDbfs", z)) return fail("the 0 VU level is not a number");
            m.zeroVuDbfs = z;
        }
    }
    if (auto e = validate(m); !e.empty()) return fail(e);
    out.ok = true;
    return out;
}

std::string snapshotText(const MeasurementRecord& r) { return juce::JSON::toString(toVar(r), false).toStdString(); }

RecordRead recordFromSnapshot(const std::string& text)
{
    const auto parsed = juce::JSON::parse(juce::String::fromUTF8(text.c_str()));
    if (parsed.isVoid())
    {
        RecordRead r;
        r.message = "not valid JSON";
        return r;
    }
    return recordFromVar(parsed);
}

// ---- staleness --------------------------------------------------------------------------------------------------------

namespace
{
// Days since 1970-01-01 (civil calendar).
long daysFromCivil(int y, int m, int d)
{
    y -= m <= 2;
    const long era = (y >= 0 ? y : y - 399) / 400;
    const long yoe = y - era * 400;
    const long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
bool parseDate(const std::string& s, long& days)
{
    if (s.size() != 10 || !presets::validDate(s)) return false;
    days = daysFromCivil(std::stoi(s.substr(0, 4)), std::stoi(s.substr(5, 2)), std::stoi(s.substr(8, 2)));
    return true;
}
} // namespace

int daysBetween(const std::string& from, const std::string& to)
{
    long a = 0, b = 0;
    if (!parseDate(from, a) || !parseDate(to, b)) return -1;
    return static_cast<int>(b - a);
}

bool isStale(const MeasurementRecord& r, const presets::PresetSelection& current, const std::string& today, int maxAgeDays)
{
    if (!(r.selection == current))
        return true;
    const int age = daysBetween(r.date, today);
    return age < 0 || age > maxAgeDays;
}
} // namespace reeltease::calibration
