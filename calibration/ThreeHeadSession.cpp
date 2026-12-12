#include "ThreeHeadSession.h"

#include <algorithm>
#include <cmath>

namespace reeltease::calibration
{
ThreeHeadSession::ThreeHeadSession(SequenceOptions options) : sequence_(buildSequence(options)) {}

ThreeHeadVerdict ThreeHeadSession::conclude(const std::vector<float>& left, const std::vector<float>& right) const
{
    ThreeHeadVerdict v;
    v.analysis = analyzeReturn(sequence_, left, right);
    v.quality = v.analysis.quality;
    v.message = v.analysis.message;
    const auto& lb = v.analysis.loopback;
    if (lb.quality == Quality::Ok)
    {
        if (lb.swapped) v.notes.push_back("Left and right are swapped between the deck and the input.");
        if (lb.left.inverted != lb.right.inverted) v.notes.push_back("One channel has inverted polarity.");
        else if (lb.left.inverted) v.notes.push_back("Both channels have inverted polarity.");
        v.balanceOk = std::abs(lb.imbalanceDb) <= 1.5;
        if (!v.balanceOk) v.notes.push_back("Left and right differ by more than 1.5 dB.");
    }
    if (v.quality != Quality::Ok)
        return v;
    const auto& a = v.analysis;
    v.saturated = a.left.saturationLevelDbfs.has_value() || a.right.saturationLevelDbfs.has_value();
    if (a.left.marginDb && a.right.marginDb)
        v.marginDb = std::min(*a.left.marginDb, *a.right.marginDb);
    return v;
}
} // namespace reeltease::calibration
