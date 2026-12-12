#pragma once

// A dated, immutable measurement of one interface + deck + cassette combination: what a calibration run found, and
// under which presets it was made. Records are never edited: a new run makes a new record, and an interrupted or
// inconclusive run never replaces a valid one. A record can be embedded in a project as a snapshot.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "PresetStore.h"
#include "SafetyCheck.h"
#include "ThreeHeadSession.h"

namespace reeltease::calibration
{
inline constexpr int kMeasurementVersion = 1;
inline constexpr const char* kProjectSnapshotKey = "calibration"; // key in CassetteProject::presets

enum class MeasurementStatus
{
    Valid,        // trustworthy: used for recommendations
    Inconclusive, // the run finished but the data could not support figures (noise, clipping, wrong capture)
    Interrupted   // the run did not finish; it carries no figures
};

enum class DeckFlow
{
    TwoHead,
    ThreeHead
};

const char* toString(MeasurementStatus s) noexcept;
const char* toString(DeckFlow f) noexcept;

struct ChannelMeasurement
{
    double gainDb = 0.0;                    // return over send at the reference tone
    double noiseDbfs = -200.0;
    double snrDb = 0.0;
    double thdPercent = 0.0;
    bool inverted = false;
    std::optional<double> saturationLevelDbfs; // first sent level that compressed or distorted
    double highestCleanDbfs = -200.0;       // highest sent level measured without saturation
    bool operator==(const ChannelMeasurement&) const noexcept = default;
};

struct MeasurementRecord
{
    std::string id;     // "m-20261203-001"
    std::string date;   // YYYY-MM-DD
    MeasurementStatus status = MeasurementStatus::Interrupted;
    DeckFlow flow = DeckFlow::ThreeHead;
    std::uint64_t sequenceId = 0;
    double sampleRate = 48000.0;
    double testedMaxDbfs = -200.0; // strongest level sent
    presets::PresetSelection selection; // the presets in force, as they were
    std::string device;                 // the interface and channels used, so a later check can tell the cabling changed
    std::vector<int> outputChannels, inputChannels;
    ChannelMeasurement left, right;
    std::int64_t latencySamples = 0;
    double imbalanceDb = 0.0;
    bool swapped = false;
    double speedErrorPercent = 0.0;
    std::optional<double> zeroVuDbfs; // digital level at which the deck reads 0 VU, from one guided alignment
    std::string message;              // why it is not valid, or the verdict's own words
    std::vector<std::string> notes;
    bool operator==(const MeasurementRecord&) const noexcept = default;
};

struct RunInfo
{
    std::string id, date;
    DeckFlow flow = DeckFlow::ThreeHead;
    presets::PresetSelection selection;
    RoutingPlan routing;
    double speedErrorPercent = 0.0;
    bool captureClipped = false; // the input hit full scale during the capture
    std::optional<double> zeroVuDbfs;
};

// True when either input reached full scale: the analysis of a clipped capture is not valid.
bool captureClipped(const std::vector<float>& left, const std::vector<float>& right) noexcept;

MeasurementRecord makeRecord(const CalibrationSequence& sequence, const ThreeHeadVerdict& verdict, const RunInfo& run);
// A run that stopped before it finished. No figures.
MeasurementRecord makeInterrupted(const CalibrationSequence& sequence, const RunInfo& run, const std::string& reason);

std::string validate(const MeasurementRecord& r); // empty when well formed
juce::var toVar(const MeasurementRecord& r);
struct RecordRead
{
    bool ok = false;
    std::string message;
    MeasurementRecord record;
};
RecordRead recordFromVar(const juce::var& v);
std::string snapshotText(const MeasurementRecord& r);
RecordRead recordFromSnapshot(const std::string& text);

// Whether a record still describes the chain in use: the same presets, and not too old.
bool isStale(const MeasurementRecord& r, const presets::PresetSelection& current, const std::string& today, int maxAgeDays = 365);
int daysBetween(const std::string& from, const std::string& to); // YYYY-MM-DD; -1 if either is invalid
} // namespace reeltease::calibration
