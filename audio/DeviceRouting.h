#pragma once

#include <optional>
#include <string>
#include <vector>

namespace reeltease::audio
{
// What a backend reports about one audio device. Pure data: filled by the JUCE backend or by tests.
struct DeviceProfile
{
    std::string backend; // "ALSA", "JACK", "Core Audio", "WASAPI", "ASIO"...
    std::string name;
    std::vector<std::string> outputChannelNames;
    std::vector<std::string> inputChannelNames;
    std::vector<double> sampleRates;
    bool available = false;
};

struct ChannelPair
{
    int left = 0;
    int right = 1;
    bool operator==(const ChannelPair&) const = default;
};

struct RoutingRequest
{
    ChannelPair output;
    std::optional<ChannelPair> returnInput; // the deck's return, for metering/recording only
    bool monitorReturnToOutput = false;     // never allowed: it would feed the return back into the deck
    double sampleRate = 48000.0;
};

enum class RoutingProblem
{
    DeviceUnavailable,
    OutputChannelUnavailable,
    OutputPairInvalid,
    InputChannelUnavailable,
    MonitoringLoop,
    SampleRateUnsupported
};

struct RoutingValidation
{
    std::vector<RoutingProblem> problems;
    double sampleRate = 0.0;

    bool ok() const noexcept { return problems.empty(); }
    bool has(RoutingProblem p) const noexcept;
};

// One plain sentence per problem, for the settings screen.
const char* describe(RoutingProblem problem) noexcept;

RoutingValidation validateRouting(const DeviceProfile& device, const RoutingRequest& request);

// The rate to open the device at: the wanted one if offered, else the nearest offered rate above it, else the highest.
std::optional<double> negotiateSampleRate(const DeviceProfile& device, double wanted);

// A mapping as stored on disk: names, so it survives a changed channel order.
struct SavedMapping
{
    std::string backend;
    std::string deviceName;
    std::string left;
    std::string right;
    bool operator==(const SavedMapping&) const = default;
};

SavedMapping describeMapping(const DeviceProfile& device, ChannelPair output);
std::optional<ChannelPair> resolveMapping(const DeviceProfile& device, const SavedMapping& saved);
} // namespace reeltease::audio
