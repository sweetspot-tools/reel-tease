#pragma once

#include <string>
#include <vector>

#include "Track.h"

namespace reeltease
{
enum class TargetKind
{
    SamplePeak, // largest sample, dBFS
    Rms,        // whole-file RMS, dBFS
    Lufs        // integrated loudness, LUFS
};

struct TrimTarget
{
    TargetKind kind = TargetKind::Lufs;
    double valueDb = -16.0;
};

// What was measured on the untouched file (no gain applied). -infinity for silence.
struct TrackMeasurement
{
    TrackId id;
    double samplePeakDb = 0.0;
    double rmsDb = 0.0;
    double lufs = 0.0;
    bool valid = true; // false when the file could not be read to its end
};

struct TrimInput
{
    TrackMeasurement measurement;
    double currentGainDb = 0.0; // kept for tracks that cannot be measured
    bool linked = true;
};

struct TrackProposal
{
    TrackId id;
    double gainDb = 0.0;
    bool linked = true;
    double predictedPeakDb = 0.0; // sample peak after the gain
    bool limited = false;         // the target was not reached because the gain would clip
    std::string note;             // why, in a sentence, when there is something to say
};

struct TrimProposal
{
    std::vector<TrackProposal> tracks;
    bool hasLinkedGroup = false;
    double linkedGainDb = 0.0;
    bool anyLimited = false;
};

// Offline proposal. Linked tracks share one gain set by the loudest of them (so their balance is kept and none goes
// past the target); detached tracks are each brought to the target. A gain is never proposed if the sample peak would
// pass digital full scale: it is cut back and the track is marked `limited`. Gains are whole tenths of a dB, never
// rounded up into clipping.
TrimProposal analyzeTrim(const TrimTarget& target, const std::vector<TrimInput>& tracks);
} // namespace reeltease
