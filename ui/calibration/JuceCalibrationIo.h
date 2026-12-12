#pragma once

// Connects the calibration controller to a real device: opens the chosen interface with the two output and two input
// channels, and hands every audio block to CalibrationWizardController::process(). Outputs on any other channel stay
// silent; the input is never copied to an output. Not validated on hardware yet: see docs/calibration-validation.md.

#include <atomic>
#include <functional>
#include <string>

#include <juce_audio_devices/juce_audio_devices.h>

#include "CalibrationWizardController.h"

namespace reeltease::ui
{
struct CalibrationDevice
{
    std::string backend;      // JUCE device type, "ALSA", "CoreAudio"...
    std::string deviceName;
    int outLeft = 0, outRight = 1;
    int inLeft = 0, inRight = 1;
    double sampleRate = 48000.0;
};

class JuceCalibrationIo : private juce::AudioIODeviceCallback
{
public:
    JuceCalibrationIo(juce::AudioDeviceManager& manager, calibration::CalibrationWizardController& controller);
    ~JuceCalibrationIo() override;

    // Opens the device and starts streaming (silence until the controller is told to emit). Empty string on success.
    std::string start(const CalibrationDevice& device);
    void stop();
    bool running() const noexcept { return active; }
    double sampleRate() const noexcept { return rate; }

    std::function<void()> onDeviceLost; // called on the message thread

private:
    void audioDeviceIOCallbackWithContext(const float* const* in, int numIn, float* const* out, int numOut, int frames,
                                          const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;
    void audioDeviceError(const juce::String&) override;

    juce::AudioDeviceManager& manager;
    calibration::CalibrationWizardController& controller;
    CalibrationDevice target;
    bool active = false;
    std::atomic<bool> stopping { false };
    double rate = 0.0;
};
} // namespace reeltease::ui
