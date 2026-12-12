#pragma once

// What was measured on a track and the conclusion drawn from it. Evidence is immutable once made; a proposal is
// regenerated from evidence and never overwrites what the user accepted (see PreparationState).

#include <optional>
#include <string>
#include <vector>

#include "PreparationSettings.h"
#include "Track.h"
#include "TrimAnalyzer.h"

namespace reeltease::preparation
{
inline constexpr const char* kAnalyzerVersion = "reel-tease-prep-1";

// The measured calibration the analog side of the evidence refers to. Absent = analog tape capacity is unknown.
struct CalibrationReference
{
    std::string id;               // which calibration measurement
    double analogHeadroomDb = 0.0; // measured margin above the reference level before the tape saturates
};

struct Provenance
{
    std::string analyzerVersion = kAnalyzerVersion;
    std::int64_t fileSizeBytes = 0;     // of the audio file when analysed
    std::int64_t fileModifiedMillis = 0;
};

struct PreparationEvidence
{
    TrackId id;
    double lufs = 0.0;       // integrated, BS.1770-4
    double rmsDb = 0.0;
    double samplePeakDb = 0.0;
    std::optional<double> truePeakDb; // empty: this analyzer does not measure inter-sample peaks
    double crestFactorDb = 0.0;       // sample peak minus RMS
    double subsonicRatio = 0.0;       // share of energy below 20 Hz, 0..1
    double dcOffset = 0.0;            // mean sample value, linear
    double highBandRatio = 0.0;       // share of energy above 8 kHz, 0..1
    std::optional<CalibrationReference> calibration;
    double confidence = 1.0;          // 0..1; low when the file was short, silent or partly unreadable
    Provenance provenance;
    bool valid = true;                // the file could be read to its end
};

// Builds evidence from a trim measurement and the file's identity. Crest factor is derived; the spectral indicators
// are supplied by the caller (0 when not measured).
PreparationEvidence makeEvidence(const TrackMeasurement& measurement, const Track& track, double confidence = 1.0);

// The track's file is not the one that was analysed (size or modification time differ, or the analyzer changed).
bool isStale(const PreparationEvidence& evidence, const Track& track) noexcept;
} // namespace reeltease::preparation
