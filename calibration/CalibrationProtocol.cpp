#include "CalibrationProtocol.h"

#include <algorithm>
#include <cmath>

namespace reeltease::calibration
{
const char* toString(ProtocolState s) noexcept
{
    switch (s)
    {
        case ProtocolState::Idle: return "idle";
        case ProtocolState::Blocked: return "blocked";
        case ProtocolState::Ready: return "ready";
        case ProtocolState::Running: return "running";
        case ProtocolState::AwaitingConfirmation: return "awaiting confirmation";
        case ProtocolState::Cancelled: return "cancelled";
        case ProtocolState::Completed: return "completed";
        case ProtocolState::Failed: return "failed";
    }
    return "idle";
}

ProtocolState CalibrationProtocol::load(CalibrationSequence sequence, const RoutingPlan& routing)
{
    sequence_ = std::move(sequence);
    position_ = 0;
    strongConfirmed_ = false;
    failure_.clear();
    emittedPeak_ = -200.0;
    issues_ = checkRouting(routing);
    if (!sequence_.valid())
    {
        issues_.push_back({"The calibration sequence is not valid.", true});
        sequence_ = {};
    }
    state_ = blocked(issues_) ? ProtocolState::Blocked : ProtocolState::Ready;
    return state_;
}

bool CalibrationProtocol::confirmStart()
{
    if (state_ != ProtocolState::Ready)
        return false;
    state_ = ProtocolState::Running;
    return true;
}

bool CalibrationProtocol::confirmStrongerTones()
{
    if (state_ != ProtocolState::AwaitingConfirmation)
        return false;
    strongConfirmed_ = true;
    state_ = ProtocolState::Running;
    return true;
}

void CalibrationProtocol::probeResult(const ProbeAnalysis& probe)
{
    if (state_ != ProtocolState::Running && state_ != ProtocolState::AwaitingConfirmation && state_ != ProtocolState::Ready)
        return;
    if (probe.verdict == LoopVerdict::Safe)
        return;
    state_ = ProtocolState::Failed;
    failure_ = probe.message;
}

void CalibrationProtocol::cancel() noexcept
{
    if (state_ == ProtocolState::Running || state_ == ProtocolState::AwaitingConfirmation || state_ == ProtocolState::Ready)
        state_ = ProtocolState::Cancelled;
}

void CalibrationProtocol::deviceLost() noexcept
{
    if (state_ == ProtocolState::Running || state_ == ProtocolState::AwaitingConfirmation)
    {
        state_ = ProtocolState::Failed;
        failure_ = "The audio device was lost during the calibration.";
    }
}

void CalibrationProtocol::reset() noexcept
{
    position_ = 0;
    strongConfirmed_ = false;
    emittedPeak_ = -200.0;
    failure_.clear();
    state_ = sequence_.valid() ? ProtocolState::Idle : ProtocolState::Idle;
}

std::int64_t CalibrationProtocol::nextConfirmationAt() const noexcept
{
    if (strongConfirmed_)
        return -1;
    for (const auto& seg : sequence_.segments)
        if (seg.needsConfirmation)
            return seg.start;
    return -1;
}

const Segment* CalibrationProtocol::currentSegment() const noexcept
{
    for (const auto& seg : sequence_.segments)
        if (position_ >= seg.start && position_ < seg.start + seg.length)
            return &seg;
    return nullptr;
}

void CalibrationProtocol::renderNext(std::int64_t count, float* left, float* right) noexcept
{
    std::fill(left, left + count, 0.0f);
    std::fill(right, right + count, 0.0f);
    if (state_ != ProtocolState::Running)
        return;

    std::int64_t todo = std::min(count, sequence_.totalSamples - position_);
    const auto gate = nextConfirmationAt();
    if (gate >= 0 && position_ + todo > gate)
        todo = std::max<std::int64_t>(0, gate - position_);
    if (todo > 0)
    {
        render(sequence_, position_, todo, left, right);
        for (std::int64_t i = 0; i < todo; ++i)
        {
            const double a = std::max(std::abs(static_cast<double>(left[i])), std::abs(static_cast<double>(right[i])));
            if (a > 0.0)
                emittedPeak_ = std::max(emittedPeak_, 20.0 * std::log10(a));
        }
        position_ += todo;
    }
    if (gate >= 0 && position_ >= gate)
        state_ = ProtocolState::AwaitingConfirmation; // the rest of this block, and everything after it, is silent
    else if (position_ >= sequence_.totalSamples)
        state_ = ProtocolState::Completed;
}
} // namespace reeltease::calibration
