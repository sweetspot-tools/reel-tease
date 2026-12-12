#include "PreparationEvidence.h"

#include <algorithm>
#include <cmath>

namespace reeltease::preparation
{
PreparationEvidence makeEvidence(const TrackMeasurement& m, const Track& track, double confidence)
{
    PreparationEvidence e;
    e.id = m.id;
    e.lufs = m.lufs;
    e.rmsDb = m.rmsDb;
    e.samplePeakDb = m.samplePeakDb;
    e.crestFactorDb = std::isfinite(m.samplePeakDb) && std::isfinite(m.rmsDb) ? m.samplePeakDb - m.rmsDb : 0.0;
    e.valid = m.valid;
    e.confidence = m.valid ? std::clamp(confidence, 0.0, 1.0) : 0.0;
    e.provenance.fileSizeBytes = track.fileSizeBytes;
    e.provenance.fileModifiedMillis = track.fileModifiedMillis;
    return e;
}

bool isStale(const PreparationEvidence& e, const Track& track) noexcept
{
    if (e.provenance.analyzerVersion != kAnalyzerVersion)
        return true;
    // A file whose identity was never recorded cannot be shown to be the one analysed.
    if (track.fileSizeBytes == 0 || e.provenance.fileSizeBytes == 0)
        return true;
    return e.provenance.fileSizeBytes != track.fileSizeBytes || e.provenance.fileModifiedMillis != track.fileModifiedMillis;
}
} // namespace reeltease::preparation
