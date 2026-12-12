#include "SafetyCheck.h"

#include <algorithm>
#include <cmath>

#include "SignalAligner.h"

namespace reeltease::calibration
{
std::vector<SafetyIssue> checkRouting(const RoutingPlan& p)
{
    std::vector<SafetyIssue> issues;
    if (p.outputDevice.empty() || p.inputDevice.empty())
        issues.push_back({"Choose the audio interface for the output and the input.", true});
    if (p.outputChannels.size() != 2 || p.outputChannels[0] == p.outputChannels[1])
        issues.push_back({"Choose two different output channels (left and right).", true});
    if (p.inputChannels.size() != 2 || p.inputChannels[0] == p.inputChannels[1])
        issues.push_back({"Choose two different input channels (left and right).", true});
    for (int c : p.outputChannels)
        if (c < 0)
            issues.push_back({"An output channel is not valid.", true});
    for (int c : p.inputChannels)
        if (c < 0)
            issues.push_back({"An input channel is not valid.", true});
    if (p.inputMonitoringEnabled)
        issues.push_back({"Turn input monitoring off on the interface: the test signal must not be fed back to the output.", true});
    return issues;
}

bool blocked(const std::vector<SafetyIssue>& issues) noexcept
{
    return std::any_of(issues.begin(), issues.end(), [](const SafetyIssue& i) { return i.blocking; });
}

std::string describe(LoopVerdict v)
{
    switch (v)
    {
        case LoopVerdict::Safe: return "The probe came back as expected.";
        case LoopVerdict::NoReturn: return "The probe did not come back. Check the cables and the selected inputs.";
        case LoopVerdict::GainTooHigh: return "The return is much louder than the signal sent. Lower the gain before going on.";
        case LoopVerdict::Regenerative: return "The probe keeps returning: this looks like a feedback loop. Stopped.";
    }
    return {};
}

ProbeAnalysis analyseProbe(const std::vector<float>& sent, const std::vector<float>& returned, double maxGainDb)
{
    ProbeAnalysis a;
    const auto aligned = alignSignal(sent, returned);
    if (!aligned.found)
    {
        a.verdict = LoopVerdict::NoReturn;
        a.message = describe(a.verdict);
        return a;
    }
    // Normalised correlation ignores level, so every copy of the probe scores about the same: take the first as the
    // return and judge any later copy by its energy against the first.
    const auto lags = peakLags(normalisedCorrelation(sent, returned), 0.6, sent.size() / 2);
    const std::int64_t first = lags.empty() ? aligned.offset : lags.front();
    a.delay = first;

    const auto energyAt = [&](std::int64_t at) {
        double e = 0.0;
        for (std::size_t i = 0; i < sent.size() && static_cast<std::size_t>(at) + i < returned.size(); ++i)
        {
            const double v = returned[static_cast<std::size_t>(at) + i];
            e += v * v;
        }
        return e;
    };
    double sentEnergy = 0.0;
    for (float v : sent)
        sentEnergy += static_cast<double>(v) * v;
    const double backEnergy = energyAt(first);
    a.gainDb = 10.0 * std::log10(std::max(backEnergy, 1.0e-30) / std::max(sentEnergy, 1.0e-30));
    double later = 0.0;
    for (std::size_t k = 1; k < lags.size(); ++k)
        later = std::max(later, energyAt(lags[k]));
    a.echoRatio = backEnergy > 0.0 ? std::sqrt(later / backEnergy) : 0.0;

    if (a.echoRatio > 0.3)
        a.verdict = LoopVerdict::Regenerative;
    else if (a.gainDb > maxGainDb)
        a.verdict = LoopVerdict::GainTooHigh;
    else
        a.verdict = LoopVerdict::Safe;
    a.message = describe(a.verdict);
    return a;
}
} // namespace reeltease::calibration
