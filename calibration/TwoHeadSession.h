#pragma once

// A two-head deck has no monitor return: the sequence is recorded to tape, the tape is rewound and played back into the
// interface. This session recognises the playback (which sequence, where, whole or cut short, how fast the tape ran),
// refuses a capture whose speed or completeness cannot be trusted, undoes a small speed error, and then analyses it as
// a three-head return. Nothing here changes the deck's level; the verdict reports headroom.

#include "CaptureRecognizer.h"
#include "ThreeHeadSession.h"

namespace reeltease::calibration
{
struct TwoHeadVerdict : ThreeHeadVerdict
{
    Recognition recognition;
    double speedErrorPercent = 0.0;
};

class TwoHeadSession
{
public:
    explicit TwoHeadSession(SequenceOptions options = {});
    const CalibrationSequence& sequence() const noexcept { return session_.sequence(); }
    TwoHeadVerdict conclude(const std::vector<float>& left, const std::vector<float>& right) const;

private:
    ThreeHeadSession session_;
};
} // namespace reeltease::calibration
