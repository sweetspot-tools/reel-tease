#pragma once

#include <string>
#include <vector>

#include <juce_audio_devices/juce_audio_devices.h>

#include "AudioDeviceBackend.h"
#include "DeviceRouting.h"

namespace reeltease::audio
{
// Plays through a JUCE AudioDeviceManager on the exact device and channel pair the user selected. It never changes
// device by itself: if the device goes away the engine is told and playback stops.
class JuceAudioDeviceBackend final : public AudioDeviceBackend, private juce::AudioIODeviceCallback
{
public:
    explicit JuceAudioDeviceBackend(juce::AudioDeviceManager& manager);
    ~JuceAudioDeviceBackend() override;

    // Every output-capable device of every compiled backend (ALSA, JACK, WASAPI, ASIO, Core Audio...).
    std::vector<DeviceProfile> enumerateDevices();
    // Names of the backends this build offers, in JUCE order.
    std::vector<std::string> backendNames();

    // Remember the target; nothing is opened until start(). Returns the validation of that routing.
    RoutingValidation select(const DeviceProfile& device, const RoutingRequest& request);
    const std::string& lastError() const noexcept { return error; }

    bool start(RenderCallback& callback) override;
    void stop() override;
    bool isRunning() const noexcept override { return callback != nullptr; }
    // The opened device's rate while running; before that, the rate that was selected.
    double sampleRate() const noexcept override { return activeRate > 0.0 ? activeRate : request.sampleRate; }
    int numOutputChannels() const noexcept override { return 2; }

private:
    void audioDeviceIOCallbackWithContext(const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart(juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void audioDeviceError(const juce::String&) override;

    juce::AudioDeviceManager& manager;
    DeviceProfile target;
    RoutingRequest request;
    bool hasTarget = false;
    std::string error;

    RenderCallback* callback = nullptr;
    bool swapChannels = false;
    std::atomic<bool> closingOnPurpose{false};
    double activeRate = 0.0;
};
} // namespace reeltease::audio
