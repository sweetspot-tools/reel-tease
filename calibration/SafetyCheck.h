#pragma once

// What must be true before a tone is allowed out, and what the first quiet probe says about the loop. Nothing here
// emits sound. The calibration never turns input monitoring on and refuses to start if it is on.

#include <cstdint>
#include <string>
#include <vector>

namespace reeltease::calibration
{
struct RoutingPlan
{
    std::string outputDevice;
    std::string inputDevice;
    std::vector<int> outputChannels; // exactly two: left, right
    std::vector<int> inputChannels;  // exactly two: left, right
    bool inputMonitoringEnabled = false; // the interface or software passes the input straight to the output
};

struct SafetyIssue
{
    std::string message;
    bool blocking = true;
};

std::vector<SafetyIssue> checkRouting(const RoutingPlan& plan);
bool blocked(const std::vector<SafetyIssue>& issues) noexcept;

enum class LoopVerdict
{
    Safe,
    NoReturn,       // the probe did not come back: nothing is connected, or the wrong inputs are selected
    GainTooHigh,    // the return is much louder than what was sent: stop before stronger tones
    Regenerative    // the probe returns again and again: a feedback loop
};

struct ProbeAnalysis
{
    LoopVerdict verdict = LoopVerdict::NoReturn;
    double gainDb = 0.0;       // return level over send level, if it came back
    std::int64_t delay = 0;    // samples
    double echoRatio = 0.0;    // a second copy at twice the delay, relative to the first
    std::string message;
};

// `sent` is the probe as played, `returned` what the input heard during and after it.
ProbeAnalysis analyseProbe(const std::vector<float>& sent, const std::vector<float>& returned, double maxGainDb = 6.0);
std::string describe(LoopVerdict v);
} // namespace reeltease::calibration
