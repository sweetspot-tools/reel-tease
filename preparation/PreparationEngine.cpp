#include "PreparationEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace reeltease::preparation
{
namespace
{
std::string fmt(const char* format, double a, double b = 0.0, double c = 0.0)
{
    char buf[200];
    std::snprintf(buf, sizeof buf, format, a, b, c);
    return buf;
}

double tenth(double db) noexcept
{
    return std::round(db * 10.0) / 10.0;
}

PreparationProposal warning(const EngineInput& in, std::string why)
{
    PreparationProposal p;
    p.id = in.evidence.id;
    p.classification = PreparationClass::Warning;
    p.confidence = in.evidence.confidence;
    p.calibrationKnown = in.evidence.calibration.has_value();
    p.stale = in.stale;
    p.predictedPeakDb = in.evidence.samplePeakDb;
    p.reasons.push_back(std::move(why));
    return p;
}
} // namespace

const char* toString(Strength s) noexcept
{
    switch (s)
    {
        case Strength::Gentle: return "Gentle";
        case Strength::Normal: return "Normal";
        case Strength::Strong: return "Strong";
    }
    return "Normal";
}

StrengthLimits limitsFor(Strength s) noexcept
{
    switch (s)
    {
        case Strength::Gentle: return {3.0, 0.5, 2.0, 1.0};
        case Strength::Normal: return {2.0, 0.75, 3.0, 1.5};
        case Strength::Strong: return {1.0, 1.0, 4.0, kMaxPeakControlDb};
    }
    return {2.0, 0.75, 3.0, 1.5};
}

double peakCeilingDb(const PreparationEvidence& e) noexcept
{
    if (!e.calibration)
        return kDigitalCeilingDb;
    return std::min(kDigitalCeilingDb, e.calibration->analogHeadroomDb - 0.5);
}

PreparationPlan recommend(const std::vector<EngineInput>& inputs, Strength strength)
{
    PreparationPlan plan;
    plan.context = makeSequenceContext(inputs);
    const auto limits = limitsFor(strength);
    plan.notes.push_back(describe(plan.context));
    plan.notes.push_back(std::string("Strength ") + toString(strength) + ": deviations under " + fmt("%.0f", limits.deadbandDb) +
                         " dB are left alone, at most " + fmt("%.0f", limits.maxGainDb) + " dB of gain.");

    for (const auto& in : inputs)
    {
        const auto& e = in.evidence;
        if (in.stale)
        {
            plan.tracks.push_back(warning(in, "The file changed since it was analysed: analyse it again."));
            continue;
        }
        if (!e.valid)
        {
            plan.tracks.push_back(warning(in, "The file could not be read to its end."));
            continue;
        }
        if (e.confidence < 0.2 || !std::isfinite(e.lufs))
        {
            plan.tracks.push_back(warning(in, "Too little signal to judge (silent or very short)."));
            continue;
        }
        if (e.samplePeakDb >= kClippedPeakDb)
        {
            plan.tracks.push_back(warning(in, "The source already reaches digital full scale: it may be clipped. Nothing is changed."));
            continue;
        }

        PreparationProposal p;
        p.id = e.id;
        p.confidence = e.confidence;
        p.calibrationKnown = e.calibration.has_value();
        p.predictedPeakDb = e.samplePeakDb;
        const double ceiling = peakCeilingDb(e);
        if (!e.calibration)
            p.reasons.push_back(fmt("No calibration: only the digital ceiling of %.1f dBFS is considered; analog tape capacity is unknown.",
                                    ceiling));
        else
            p.reasons.push_back(fmt("Calibrated path: peaks are kept under %.1f dBFS.", ceiling));

        // --- gain: relative to the programme, partial, capped, never flattening an intentional outlier
        double gain = 0.0;
        bool needsGain = false;
        if (!plan.context.hasReference)
            p.reasons.push_back("Alone in the programme: loudness is left as it is.");
        else
        {
            const double deviation = e.lufs - plan.context.referenceLufs; // + louder than the programme
            if (std::abs(deviation) > kIntentionalOutlierDb)
                p.reasons.push_back(fmt("%.1f dB from the programme: taken as intentional and left alone.", std::abs(deviation)));
            else if (std::abs(deviation) <= limits.deadbandDb)
                p.reasons.push_back(fmt("%.1f dB from the programme: within the tolerance, no gain.", std::abs(deviation)));
            else
            {
                const double excess = std::abs(deviation) - limits.deadbandDb;
                double move = std::min(excess * limits.correctedShare, limits.maxGainDb);
                gain = tenth(deviation > 0.0 ? -move : move);
                needsGain = std::abs(gain) >= 0.5;
                if (!needsGain)
                    gain = 0.0;
            }
        }

        // A boost never goes past the ceiling.
        if (gain > 0.0)
        {
            const double room = ceiling - e.samplePeakDb;
            if (room < gain)
            {
                gain = std::max(0.0, std::floor(room * 10.0) / 10.0);
                p.reasons.push_back(fmt("Boost limited to %.1f dB so the peak stays under the ceiling.", gain));
                needsGain = gain >= 0.5;
                if (!needsGain)
                    gain = 0.0;
            }
        }
        if (needsGain)
            p.reasons.push_back(fmt("Gain %+.1f dB: %.1f dB from the programme reference.", gain, e.lufs - plan.context.referenceLufs));

        // --- housekeeping
        const bool subsonic = e.subsonicRatio > 0.01 || std::abs(e.dcOffset) > 0.002;
        if (subsonic)
            p.reasons.push_back("Subsonic filter: energy below 20 Hz or a DC offset would waste tape level.");

        // --- peak control: only what the ceiling demands, only within the strength's limit
        p.predictedPeakDb = e.samplePeakDb + gain;
        const double excessPeak = p.predictedPeakDb - ceiling;
        double peakControl = 0.0;
        if (excessPeak > 0.0)
        {
            peakControl = tenth(std::ceil(excessPeak * 10.0) / 10.0);
            if (peakControl > limits.maxPeakControlDb)
            {
                auto w = warning(in, fmt("Peaks are %.1f dB over the ceiling: more peak control than the limit of %.1f dB. "
                                         "Lower the level or treat the source.",
                                         excessPeak, limits.maxPeakControlDb));
                w.predictedPeakDb = p.predictedPeakDb;
                plan.tracks.push_back(std::move(w));
                continue;
            }
            p.reasons.push_back(fmt("Peak control up to %.1f dB: peaks %.1f dB over the ceiling.", peakControl, excessPeak));
        }

        // --- low-confidence evidence does not justify a correction
        const bool anything = needsGain || subsonic || peakControl > 0.0;
        if (anything && e.confidence < kMinConfidenceForCorrection)
        {
            plan.tracks.push_back(warning(in, fmt("A correction is called for but the analysis is uncertain (confidence %.2f).", e.confidence)));
            continue;
        }

        p.settings.gainDb = gain;
        p.settings.subsonicFilter = subsonic;
        p.settings.peakControlDb = peakControl;
        p.classification = peakControl > 0.0 ? PreparationClass::Finish : anything ? PreparationClass::Adapt : PreparationClass::Ready;
        if (!anything)
            p.reasons.push_back("Ready: passes with no processing.");
        plan.tracks.push_back(std::move(p));
    }

    int counts[4] = {0, 0, 0, 0};
    for (const auto& t : plan.tracks)
        ++counts[static_cast<int>(t.classification)];
    char buf[120];
    std::snprintf(buf, sizeof buf, "%d ready, %d adapt, %d finish, %d warning.", counts[0], counts[1], counts[2], counts[3]);
    plan.notes.push_back(buf);
    return plan;
}
} // namespace reeltease::preparation
