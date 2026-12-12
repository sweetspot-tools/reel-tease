#pragma once

// The state machine that decides when a calibration sequence may emit samples. It never produces sound before the
// routing has passed the safety checks and the user has confirmed the start; it stops before the first segment above the
// low-level ceiling until the user confirms stronger tones; and a cancel or a lost device ends the run at once.
// Control thread, called from the output callback's owner; it does no allocation after construction.

#include <atomic>
#include <string>
#include <vector>

#include "SafetyCheck.h"
#include "TestSignalGenerator.h"

namespace reeltease::calibration
{
enum class ProtocolState
{
    Idle,                 // nothing loaded
    Blocked,              // the routing failed a safety check
    Ready,                // routing passed; waiting for the user's confirmation of the start
    Running,
    AwaitingConfirmation, // about to leave the low-level range: silent until the user confirms
    Cancelled,
    Completed,
    Failed                // device lost or similar
};

const char* toString(ProtocolState s) noexcept;

class CalibrationProtocol
{
public:
    // Loads a sequence and checks the routing. The state becomes Ready or Blocked; nothing is emitted either way.
    ProtocolState load(CalibrationSequence sequence, const RoutingPlan& routing);
    const std::vector<SafetyIssue>& issues() const noexcept { return issues_; }

    // The user has seen the connections and the starting level and agrees. Only valid from Ready.
    bool confirmStart();
    // The user agrees to the stronger tones ahead. Only valid while AwaitingConfirmation.
    bool confirmStrongerTones();
    // The first quiet probe came back unsafe: the run ends and the reason is kept.
    void probeResult(const ProbeAnalysis& probe);

    void cancel() noexcept;
    void deviceLost() noexcept;
    // Start over from the beginning (after Cancelled, Failed or Completed); routing is checked again by load().
    void reset() noexcept;

    // Fills the next `count` frames: samples while Running, exact silence in every other state.
    void renderNext(std::int64_t count, float* left, float* right) noexcept;

    ProtocolState state() const noexcept { return state_; }
    std::int64_t position() const noexcept { return position_; }
    std::int64_t total() const noexcept { return sequence_.totalSamples; }
    double progress() const noexcept { return sequence_.totalSamples > 0 ? static_cast<double>(position_) / static_cast<double>(sequence_.totalSamples) : 0.0; }
    // The segment about to play or playing, for the instructions the UI shows.
    const Segment* currentSegment() const noexcept;
    const std::string& failureReason() const noexcept { return failure_; }
    // Peak level actually emitted so far in dBFS (so the UI can show what happened).
    double emittedPeakDbfs() const noexcept { return emittedPeak_; }

private:
    std::int64_t nextConfirmationAt() const noexcept; // start of the first unconfirmed strong segment, or -1

    CalibrationSequence sequence_;
    ProtocolState state_ = ProtocolState::Idle;
    std::vector<SafetyIssue> issues_;
    std::int64_t position_ = 0;
    bool strongConfirmed_ = false;
    std::string failure_;
    double emittedPeak_ = -200.0;
};
} // namespace reeltease::calibration
