#include "RecommendationEngine.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace reeltease::calibration
{
namespace
{
std::string fmt(double v, int digits = 1)
{
    std::ostringstream s;
    s.setf(std::ios::fixed);
    s.precision(digits);
    s << v;
    return s.str();
}

std::string describeChannel(const char* name, const ChannelMeasurement& c)
{
    std::string s = std::string(name) + ": ";
    s += c.saturationLevelDbfs ? "saturates from " + fmt(*c.saturationLevelDbfs) + " dBFS, clean up to " + fmt(c.highestCleanDbfs) + " dBFS"
                               : "clean up to " + fmt(c.highestCleanDbfs) + " dBFS (no saturation seen)";
    s += ", signal over noise " + fmt(c.snrDb, 0) + " dB, distortion " + fmt(c.thdPercent) + "%";
    return s;
}
} // namespace

LevelRecommendation recommend(const std::optional<MeasurementRecord>& record)
{
    LevelRecommendation r;
    r.absoluteLevelNote = "The analog level is unknown: nothing here says how loud the tape is in volts.";
    if (!record)
    {
        r.summary = "Not measured. A cassette type or a deck profile alone says nothing about how much level this chain can take.";
        return r;
    }
    if (record->status != MeasurementStatus::Valid)
    {
        r.summary = record->status == MeasurementStatus::Interrupted ? "The calibration was interrupted: no figures." : "Inconclusive: " + record->message;
        if (record->status == MeasurementStatus::Interrupted && !record->message.empty())
            r.summary += " " + record->message;
        return r;
    }
    const auto& m = *record;
    r.evidence.push_back(describeChannel("Left", m.left));
    r.evidence.push_back(describeChannel("Right", m.right));
    r.evidence.push_back("Tested up to " + fmt(m.testedMaxDbfs) + " dBFS; " + (m.flow == DeckFlow::TwoHead ? "two-head record and playback" : "three-head monitor return") + ".");

    const double clean = std::min(m.left.highestCleanDbfs, m.right.highestCleanDbfs);
    r.cleanLevelDbfs = clean;
    r.peakCeilingDbfs = std::min(-1.0, clean - 0.5);
    r.lowerBound = !m.left.saturationLevelDbfs && !m.right.saturationLevelDbfs;
    if (r.lowerBound)
        r.warnings.push_back("No saturation was reached up to " + fmt(m.testedMaxDbfs) + " dBFS: the real limit is higher, and this figure is only a lower bound.");
    else if (m.left.saturationLevelDbfs.has_value() != m.right.saturationLevelDbfs.has_value())
        r.warnings.push_back("Only one channel saturated inside the tested range; the limit follows the weaker channel.");
    if (std::abs(m.left.highestCleanDbfs - m.right.highestCleanDbfs) > 3.0)
        r.warnings.push_back("The channels have different limits (" + fmt(m.left.highestCleanDbfs) + " and " + fmt(m.right.highestCleanDbfs) +
                             " dBFS): the lower one decides.");

    double confidence = r.lowerBound ? 0.6 : 0.9;
    if (clean <= -34.0)
    {
        r.warnings.push_back("The tape saturates at a very low level. Check the deck's record level, bias and the cassette before trusting this chain.");
        confidence = std::min(confidence, 0.5);
    }
    if (std::abs(m.imbalanceDb) > 1.5)
    {
        r.warnings.push_back("Left and right differ by " + fmt(std::abs(m.imbalanceDb)) + " dB.");
        confidence = std::min(confidence, 0.7);
    }
    if (m.swapped) r.warnings.push_back("Left and right are swapped somewhere in the chain.");
    if (m.left.inverted != m.right.inverted) r.warnings.push_back("One channel has inverted polarity.");
    const double snr = std::min(m.left.snrDb, m.right.snrDb);
    if (snr < 30.0)
    {
        r.warnings.push_back("The signal is only " + fmt(snr, 0) + " dB over the noise: the saturation point is less certain.");
        confidence = std::min(confidence, 0.6);
    }
    if (std::abs(m.speedErrorPercent) > 1.0)
    {
        r.warnings.push_back("The tape speed differed by " + fmt(std::abs(m.speedErrorPercent)) + "% between recording and playback.");
        confidence = std::min(confidence, 0.7);
    }
    r.confidence = confidence;

    if (m.zeroVuDbfs)
    {
        r.zeroVuDbfs = m.zeroVuDbfs;
        r.absoluteLevelNote = "From the guided alignment, the deck reads 0 VU at " + fmt(*m.zeroVuDbfs) + " dBFS. This is the user's alignment, not something the software inferred.";
    }
    else
        r.absoluteLevelNote += " Align the deck at 0 VU once, or enter the interface's documented level, to relate the digital level to the meter.";

    r.status = r.warnings.empty() ? RecommendationStatus::Recommended : RecommendationStatus::Caution;
    r.summary = std::string(r.lowerBound ? "At least " : "Up to ") + fmt(clean) + " dBFS measured clean; keep peaks under " + fmt(*r.peakCeilingDbfs) + " dBFS.";
    return r;
}

std::optional<preparation::CalibrationInput> calibrationInput(const MeasurementRecord& m, const presets::PresetSelection& current, const std::string& today)
{
    if (m.status != MeasurementStatus::Valid)
        return std::nullopt;
    preparation::CalibrationInput in;
    in.reference.id = m.id;
    // The preparation engine's ceiling is min(-1, headroom - 0.5): the headroom is the level known to be clean.
    in.reference.analogHeadroomDb = std::min(m.left.highestCleanDbfs, m.right.highestCleanDbfs);
    in.stale = isStale(m, current, today);
    return in;
}
} // namespace reeltease::calibration
