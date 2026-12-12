#include "TwoHeadSession.h"

#include <cmath>

namespace reeltease::calibration
{
TwoHeadSession::TwoHeadSession(SequenceOptions options) : session_(options) {}

TwoHeadVerdict TwoHeadSession::conclude(const std::vector<float>& left, const std::vector<float>& right) const
{
    TwoHeadVerdict v;
    const auto& own = session_.sequence().options;
    v.recognition = recognise(own, left, right);
    const auto& rec = v.recognition;
    if (!rec.recognised)
    {
        v.quality = Quality::NoSignal;
        v.message = rec.message;
        return v;
    }
    if (rec.markerVariant != own.markerVariant)
    {
        v.quality = Quality::Inconclusive;
        v.message = "This capture belongs to a different calibration sequence. Record and play back the sequence of this session.";
        return v;
    }
    if (!rec.complete)
    {
        v.quality = Quality::Inconclusive;
        v.message = rec.message;
        return v;
    }
    v.speedErrorPercent = (rec.speedRatio - 1.0) * 100.0;
    if (std::abs(v.speedErrorPercent) > kMaxSpeedErrorPercent)
    {
        v.quality = Quality::Inconclusive;
        v.message = "The tape speed differs by more than 3% between recording and playback; the measurement would not be reliable.";
        return v;
    }
    const auto fixedL = correctSpeed(left, rec.start, rec.speedRatio);
    const auto fixedR = correctSpeed(right, rec.start, rec.speedRatio);
    static_cast<ThreeHeadVerdict&>(v) = session_.conclude(fixedL, fixedR);
    return v;
}
} // namespace reeltease::calibration
