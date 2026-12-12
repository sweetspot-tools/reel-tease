#include "DeviceRouting.h"

#include <algorithm>

namespace reeltease::audio
{
namespace
{
bool inRange(int channel, std::size_t count) { return channel >= 0 && static_cast<std::size_t>(channel) < count; }

void add(RoutingValidation& v, RoutingProblem p)
{
    if (!v.has(p))
        v.problems.push_back(p);
}
} // namespace

bool RoutingValidation::has(RoutingProblem p) const noexcept
{
    return std::find(problems.begin(), problems.end(), p) != problems.end();
}

const char* describe(RoutingProblem problem) noexcept
{
    switch (problem)
    {
    case RoutingProblem::DeviceUnavailable: return "The selected audio device is not available.";
    case RoutingProblem::OutputChannelUnavailable: return "An output channel does not exist on this device.";
    case RoutingProblem::OutputPairInvalid: return "Left and right must be two different output channels.";
    case RoutingProblem::InputChannelUnavailable: return "A return input channel does not exist on this device.";
    case RoutingProblem::MonitoringLoop: return "The return input must never be monitored to the output.";
    case RoutingProblem::SampleRateUnsupported: return "The device does not offer this sample rate.";
    }
    return "Unknown routing problem.";
}

RoutingValidation validateRouting(const DeviceProfile& device, const RoutingRequest& request)
{
    RoutingValidation v;
    v.sampleRate = request.sampleRate;

    if (!device.available)
        add(v, RoutingProblem::DeviceUnavailable);

    if (request.output.left == request.output.right)
        add(v, RoutingProblem::OutputPairInvalid);
    if (!inRange(request.output.left, device.outputChannelNames.size())
        || !inRange(request.output.right, device.outputChannelNames.size()))
        add(v, RoutingProblem::OutputChannelUnavailable);

    if (request.returnInput)
        if (!inRange(request.returnInput->left, device.inputChannelNames.size())
            || !inRange(request.returnInput->right, device.inputChannelNames.size()))
            add(v, RoutingProblem::InputChannelUnavailable);

    if (request.monitorReturnToOutput)
        add(v, RoutingProblem::MonitoringLoop);

    if (std::find(device.sampleRates.begin(), device.sampleRates.end(), request.sampleRate) == device.sampleRates.end())
        add(v, RoutingProblem::SampleRateUnsupported);

    return v;
}

std::optional<double> negotiateSampleRate(const DeviceProfile& device, double wanted)
{
    if (device.sampleRates.empty())
        return std::nullopt;
    auto rates = device.sampleRates;
    std::sort(rates.begin(), rates.end());
    if (const auto it = std::lower_bound(rates.begin(), rates.end(), wanted); it != rates.end())
        return *it;
    return rates.back();
}

SavedMapping describeMapping(const DeviceProfile& device, ChannelPair output)
{
    SavedMapping s;
    s.backend = device.backend;
    s.deviceName = device.name;
    if (inRange(output.left, device.outputChannelNames.size()))
        s.left = device.outputChannelNames[static_cast<std::size_t>(output.left)];
    if (inRange(output.right, device.outputChannelNames.size()))
        s.right = device.outputChannelNames[static_cast<std::size_t>(output.right)];
    return s;
}

std::optional<ChannelPair> resolveMapping(const DeviceProfile& device, const SavedMapping& saved)
{
    if (device.backend != saved.backend || device.name != saved.deviceName || saved.left.empty() || saved.right.empty())
        return std::nullopt;

    const auto find = [&](const std::string& name) -> std::optional<int> {
        const auto it = std::find(device.outputChannelNames.begin(), device.outputChannelNames.end(), name);
        if (it == device.outputChannelNames.end())
            return std::nullopt;
        return static_cast<int>(it - device.outputChannelNames.begin());
    };
    const auto l = find(saved.left);
    const auto r = find(saved.right);
    if (!l || !r || *l == *r)
        return std::nullopt;
    return ChannelPair{*l, *r};
}
} // namespace reeltease::audio
