#pragma once

// One three-head calibration: the sequence to record, and the verdict on what the monitor return says. The deck's
// own record level is never touched by the software; the session reports the margin the user has, and the
// recommendation step (later) turns that into a level for transfers.

#include "ReturnAnalyzer.h"

namespace reeltease::calibration
{
struct ThreeHeadVerdict
{
    Quality quality = Quality::NoSignal;
    std::string message;
    ReturnAnalysis analysis;
    // The smaller of the two channels' headroom above the reference level, when both are known.
    std::optional<double> marginDb;
    bool saturated = false;   // either channel saturated inside the tested range
    bool balanceOk = true;    // left and right within 1.5 dB of each other
    std::vector<std::string> notes; // swapped, inverted, imbalance... for the user to act on
};

class ThreeHeadSession
{
public:
    explicit ThreeHeadSession(SequenceOptions options = {});
    const CalibrationSequence& sequence() const noexcept { return sequence_; }
    ThreeHeadVerdict conclude(const std::vector<float>& left, const std::vector<float>& right) const;

private:
    CalibrationSequence sequence_;
};
} // namespace reeltease::calibration
