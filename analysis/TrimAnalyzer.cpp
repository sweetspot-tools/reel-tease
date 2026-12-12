#include "TrimAnalyzer.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "TrimModel.h"

namespace reeltease
{
namespace
{
double reading(const TrackMeasurement& m, TargetKind kind)
{
    switch (kind)
    {
        case TargetKind::SamplePeak: return m.samplePeakDb;
        case TargetKind::Rms: return m.rmsDb;
        case TargetKind::Lufs: return m.lufs;
    }
    return m.lufs;
}

enum class Usable
{
    Yes,
    Unreadable,
    Silent
};

Usable usable(const TrackMeasurement& m, TargetKind kind)
{
    if (!m.valid)
        return Usable::Unreadable;
    if (!std::isfinite(reading(m, kind)) || !std::isfinite(m.samplePeakDb))
        return Usable::Silent;
    return Usable::Yes;
}

double roundTenth(double v) { return std::round(v * 10.0) / 10.0; }
double floorTenth(double v) { return std::floor(v * 10.0 + 1.0e-9) / 10.0; }

// The gain to propose for `wanted` when `safe` is the most the peak allows: rounded to a tenth, never into clipping,
// always inside the supported range.
double finalGain(double wanted, double safe, bool& limited)
{
    double g = std::min(wanted, safe);
    limited = wanted > safe + 1.0e-9;
    double r = roundTenth(g);
    if (r > safe + 1.0e-9)
        r = floorTenth(g);
    if (r > kMaxGainDb)
    {
        r = kMaxGainDb;
        limited = true;
    }
    r = std::max(r, kMinGainDb);
    return r;
}
} // namespace

TrimProposal analyzeTrim(const TrimTarget& target, const std::vector<TrimInput>& inputs)
{
    TrimProposal out;
    out.tracks.resize(inputs.size());

    // The shared gain of the linked group.
    double loudest = -std::numeric_limits<double>::infinity();
    double safe = std::numeric_limits<double>::infinity();
    bool anyLinked = false;
    for (const auto& in : inputs)
        if (in.linked && usable(in.measurement, target.kind) == Usable::Yes)
        {
            anyLinked = true;
            loudest = std::max(loudest, reading(in.measurement, target.kind));
            safe = std::min(safe, -in.measurement.samplePeakDb);
        }
    bool groupLimited = false;
    double groupGain = 0.0;
    if (anyLinked)
        groupGain = finalGain(target.valueDb - loudest, safe, groupLimited);
    out.hasLinkedGroup = anyLinked;
    out.linkedGainDb = groupGain;

    for (std::size_t i = 0; i < inputs.size(); ++i)
    {
        const auto& in = inputs[i];
        auto& p = out.tracks[i];
        p.id = in.measurement.id;
        p.linked = in.linked;

        const auto state = usable(in.measurement, target.kind);
        if (state != Usable::Yes)
        {
            p.gainDb = in.currentGainDb;
            p.predictedPeakDb = in.measurement.samplePeakDb + in.currentGainDb;
            p.note = state == Usable::Silent ? "silent: nothing to measure, gain left as it is"
                                             : "not measured: the file could not be read to its end, gain left as it is";
            continue;
        }

        if (in.linked)
        {
            p.gainDb = groupGain;
            p.limited = groupLimited;
        }
        else
        {
            p.gainDb = finalGain(target.valueDb - reading(in.measurement, target.kind), -in.measurement.samplePeakDb, p.limited);
        }
        p.predictedPeakDb = in.measurement.samplePeakDb + p.gainDb;
        if (p.limited)
            p.note = in.linked ? "limited so the loudest-peaked linked track does not clip: target not reached"
                               : "limited: more gain would clip above 0 dBFS, target not reached";
        out.anyLimited = out.anyLimited || p.limited;
    }
    return out;
}
} // namespace reeltease
