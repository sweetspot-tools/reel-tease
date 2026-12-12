#include "JuceAudioDeviceBackend.h"

#include <algorithm>
#include <memory>

namespace reeltease::audio
{
namespace
{
std::vector<std::string> toStd(const juce::StringArray& names)
{
    std::vector<std::string> out;
    for (const auto& n : names)
        out.push_back(n.toStdString());
    return out;
}
} // namespace

JuceAudioDeviceBackend::JuceAudioDeviceBackend(juce::AudioDeviceManager& m) : manager(m) {}

JuceAudioDeviceBackend::~JuceAudioDeviceBackend()
{
    if (callback)
        stop();
}

std::vector<std::string> JuceAudioDeviceBackend::backendNames()
{
    std::vector<std::string> names;
    for (auto* type : manager.getAvailableDeviceTypes())
        names.push_back(type->getTypeName().toStdString());
    return names;
}

std::vector<DeviceProfile> JuceAudioDeviceBackend::enumerateDevices()
{
    std::vector<DeviceProfile> result;
    for (auto* type : manager.getAvailableDeviceTypes())
    {
        type->scanForDevices();
        const auto inputs = type->getDeviceNames(true);
        for (const auto& name : type->getDeviceNames(false))
        {
            std::unique_ptr<juce::AudioIODevice> output(type->createDevice(name, {}));
            if (!output)
                continue;

            DeviceProfile d;
            d.backend = type->getTypeName().toStdString();
            d.name = name.toStdString();
            d.outputChannelNames = toStd(output->getOutputChannelNames());
            for (double rate : output->getAvailableSampleRates())
                d.sampleRates.push_back(rate);
            d.available = !d.outputChannelNames.empty();

            if (inputs.contains(name))
                if (std::unique_ptr<juce::AudioIODevice> input(type->createDevice({}, name)); input)
                    d.inputChannelNames = toStd(input->getInputChannelNames());

            result.push_back(std::move(d));
        }
    }
    return result;
}

RoutingValidation JuceAudioDeviceBackend::select(const DeviceProfile& device, const RoutingRequest& r)
{
    auto validation = validateRouting(device, r);
    if (validation.ok())
    {
        target = device;
        request = r;
        hasTarget = true;
    }
    return validation;
}

bool JuceAudioDeviceBackend::start(RenderCallback& cb)
{
    if (!hasTarget)
    {
        error = "No audio output selected";
        return false;
    }

    manager.setCurrentAudioDeviceType(juce::String(target.backend), true);

    auto setup = manager.getAudioDeviceSetup();
    setup.outputDeviceName = juce::String(target.name);
    setup.inputDeviceName = request.returnInput ? juce::String(target.name) : juce::String();
    setup.useDefaultOutputChannels = false;
    setup.useDefaultInputChannels = false;
    setup.outputChannels.clear();
    setup.outputChannels.setBit(std::min(request.output.left, request.output.right));
    setup.outputChannels.setBit(std::max(request.output.left, request.output.right));
    setup.inputChannels.clear();
    if (request.returnInput)
    {
        setup.inputChannels.setBit(std::min(request.returnInput->left, request.returnInput->right));
        setup.inputChannels.setBit(std::max(request.returnInput->left, request.returnInput->right));
    }
    setup.sampleRate = request.sampleRate;

    const auto problem = manager.setAudioDeviceSetup(setup, true);
    if (problem.isNotEmpty() || manager.getCurrentAudioDevice() == nullptr)
    {
        error = problem.isNotEmpty() ? problem.toStdString() : "The audio device could not be opened";
        return false;
    }

    swapChannels = request.output.left > request.output.right;
    callback = &cb;
    manager.addAudioCallback(this);
    error.clear();
    return true;
}

void JuceAudioDeviceBackend::stop()
{
    closingOnPurpose = true;
    manager.removeAudioCallback(this); // waits for a running callback to finish
    manager.closeAudioDevice();
    callback = nullptr;
    activeRate = 0.0;
    closingOnPurpose = false;
}

void JuceAudioDeviceBackend::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    activeRate = device != nullptr ? device->getCurrentSampleRate() : 0.0;
}

void JuceAudioDeviceBackend::audioDeviceStopped()
{
    if (!closingOnPurpose && callback != nullptr)
        callback->deviceLost();
}

void JuceAudioDeviceBackend::audioDeviceError(const juce::String& message)
{
    error = message.toStdString();
    if (!closingOnPurpose && callback != nullptr)
        callback->deviceLost();
}

void JuceAudioDeviceBackend::audioDeviceIOCallbackWithContext(const float* const*, int, float* const* outputs, int numOutputs,
                                                              int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    if (callback == nullptr || numOutputs < 2)
    {
        for (int c = 0; c < numOutputs; ++c)
            juce::FloatVectorOperations::clear(outputs[c], numSamples);
        return;
    }

    // JUCE hands the active channels in ascending order; the user's "left" may be the higher one.
    float* pair[2] = {swapChannels ? outputs[1] : outputs[0], swapChannels ? outputs[0] : outputs[1]};
    callback->renderBlock(pair, 2, numSamples);
}
} // namespace reeltease::audio
