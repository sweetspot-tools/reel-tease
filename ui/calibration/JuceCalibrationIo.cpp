#include "JuceCalibrationIo.h"

#include <algorithm>

namespace reeltease::ui
{
JuceCalibrationIo::JuceCalibrationIo(juce::AudioDeviceManager& m, calibration::CalibrationWizardController& c) : manager(m), controller(c) {}

JuceCalibrationIo::~JuceCalibrationIo()
{
    stop();
}

std::string JuceCalibrationIo::start(const CalibrationDevice& d)
{
    stop();
    target = d;
    if (d.outLeft == d.outRight || d.inLeft == d.inRight || std::min({d.outLeft, d.outRight, d.inLeft, d.inRight}) < 0)
        return "The channel selection is not valid.";
    if (!d.backend.empty())
        manager.setCurrentAudioDeviceType(juce::String(d.backend), true);

    juce::AudioDeviceManager::AudioDeviceSetup setup;
    manager.getAudioDeviceSetup(setup);
    setup.outputDeviceName = juce::String::fromUTF8(d.deviceName.c_str());
    setup.inputDeviceName = setup.outputDeviceName;
    setup.sampleRate = d.sampleRate;
    setup.bufferSize = 0;
    setup.useDefaultInputChannels = false;
    setup.useDefaultOutputChannels = false;
    setup.inputChannels.clear();
    setup.inputChannels.setBit(d.inLeft);
    setup.inputChannels.setBit(d.inRight);
    setup.outputChannels.clear();
    setup.outputChannels.setBit(d.outLeft);
    setup.outputChannels.setBit(d.outRight);
    const auto error = manager.setAudioDeviceSetup(setup, true);
    if (error.isNotEmpty())
        return error.toStdString();
    auto* device = manager.getCurrentAudioDevice();
    if (device == nullptr)
        return "The audio device could not be opened.";
    rate = device->getCurrentSampleRate();
    stopping = false;
    manager.addAudioCallback(this);
    active = true;
    return {};
}

void JuceCalibrationIo::stop()
{
    if (!active)
        return;
    stopping = true;
    manager.removeAudioCallback(this);
    active = false;
}

void JuceCalibrationIo::audioDeviceAboutToStart(juce::AudioIODevice*) {}
void JuceCalibrationIo::audioDeviceStopped() {}

void JuceCalibrationIo::audioDeviceError(const juce::String&)
{
    if (stopping.load())
        return;
    juce::MessageManager::callAsync([this] {
        if (onDeviceLost)
            onDeviceLost();
    });
}

void JuceCalibrationIo::audioDeviceIOCallbackWithContext(const float* const* in, int numIn, float* const* out, int numOut, int frames,
                                                         const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < numOut; ++c)
        if (out[c] != nullptr)
            std::fill(out[c], out[c] + frames, 0.0f);
    // JUCE hands over only the channels that were opened, in ascending order
    const auto position = [](int wanted, int other) { return wanted < other ? 0 : 1; };
    const float* inL = nullptr;
    const float* inR = nullptr;
    if (numIn >= 2)
    {
        inL = in[position(target.inLeft, target.inRight)];
        inR = in[position(target.inRight, target.inLeft)];
    }
    // the controller writes into two scratch blocks; they go to the chosen output channels, nowhere else
    static thread_local std::vector<float> l, r;
    if (static_cast<int>(l.size()) < frames)
    {
        l.assign(static_cast<std::size_t>(frames), 0.0f);
        r.assign(static_cast<std::size_t>(frames), 0.0f);
    }
    controller.process(inL, inR, l.data(), r.data(), frames);
    if (numOut >= 2)
    {
        float* outL = out[position(target.outLeft, target.outRight)];
        float* outR = out[position(target.outRight, target.outLeft)];
        if (outL != nullptr) std::copy(l.begin(), l.begin() + frames, outL);
        if (outR != nullptr) std::copy(r.begin(), r.begin() + frames, outR);
    }
}
} // namespace reeltease::ui
