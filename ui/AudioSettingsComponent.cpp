#include "AudioSettingsComponent.h"

#include <algorithm>

namespace reeltease::ui
{
namespace
{
constexpr int kNone = 1; // combo id of "None" in the return boxes; channels start at 2

juce::String rateText(double rate) { return juce::String(rate / 1000.0, 1) + " kHz"; }
} // namespace

AudioSettingsComponent::AudioSettingsComponent(audio::JuceAudioDeviceBackend& b, std::optional<audio::StoredRouting> s)
    : backend(b), saved(std::move(s))
{
    for (auto* l : {&backendLabel, &deviceLabel, &leftLabel, &rightLabel, &returnLeftLabel, &returnRightLabel, &rateLabel})
        addAndMakeVisible(l);
    for (auto* c : {&backendBox, &deviceBox, &leftBox, &rightBox, &returnLeftBox, &returnRightBox, &rateBox})
        addAndMakeVisible(c);
    addAndMakeVisible(refreshButton);
    addAndMakeVisible(status);
    status.setJustificationType(juce::Justification::topLeft);

    backendBox.onChange = [this] { if (!filling) { fillDeviceBox(); apply(); } };
    deviceBox.onChange = [this] { if (!filling) { fillChannelBoxes(); apply(); } };
    for (auto* c : {&leftBox, &rightBox, &returnLeftBox, &returnRightBox, &rateBox})
        c->onChange = [this] { if (!filling) apply(); };
    refreshButton.onClick = [this] { refreshDevices(); };

    refreshDevices();
    setSize(480, 330);
}

void AudioSettingsComponent::refreshDevices()
{
    devices = backend.enumerateDevices();

    filling = true;
    backendBox.clear(juce::dontSendNotification);
    int id = 1, wanted = 0;
    std::vector<std::string> seen;
    for (const auto& d : devices)
    {
        if (std::find(seen.begin(), seen.end(), d.backend) != seen.end())
            continue;
        seen.push_back(d.backend);
        backendBox.addItem(juce::String(d.backend), id);
        if (saved && d.backend == saved->output.backend)
            wanted = id;
        ++id;
    }
    if (backendBox.getNumItems() > 0)
        backendBox.setSelectedId(wanted != 0 ? wanted : 1, juce::dontSendNotification);
    filling = false;

    fillDeviceBox();
    apply();
}

void AudioSettingsComponent::fillDeviceBox()
{
    filling = true;
    deviceBox.clear(juce::dontSendNotification);
    shown.clear();
    const auto backendName = backendBox.getText().toStdString();
    int wanted = 0;
    for (const auto& d : devices)
        if (d.backend == backendName)
        {
            shown.push_back(&d);
            deviceBox.addItem(juce::String(d.name), static_cast<int>(shown.size()));
            if (saved && d.name == saved->output.deviceName)
                wanted = static_cast<int>(shown.size());
        }
    if (!shown.empty())
        deviceBox.setSelectedId(wanted != 0 ? wanted : 1, juce::dontSendNotification);
    filling = false;
    fillChannelBoxes();
}

const audio::DeviceProfile* AudioSettingsComponent::selectedDevice() const
{
    const int index = deviceBox.getSelectedId() - 1;
    return index >= 0 && index < static_cast<int>(shown.size()) ? shown[static_cast<std::size_t>(index)] : nullptr;
}

void AudioSettingsComponent::fillChannelBoxes()
{
    filling = true;
    for (auto* c : {&leftBox, &rightBox, &returnLeftBox, &returnRightBox, &rateBox})
        c->clear(juce::dontSendNotification);

    if (const auto* d = selectedDevice())
    {
        for (std::size_t i = 0; i < d->outputChannelNames.size(); ++i)
        {
            leftBox.addItem(juce::String(d->outputChannelNames[i]), static_cast<int>(i) + 1);
            rightBox.addItem(juce::String(d->outputChannelNames[i]), static_cast<int>(i) + 1);
        }
        returnLeftBox.addItem("None", kNone);
        returnRightBox.addItem("None", kNone);
        for (std::size_t i = 0; i < d->inputChannelNames.size(); ++i)
        {
            returnLeftBox.addItem(juce::String(d->inputChannelNames[i]), static_cast<int>(i) + 2);
            returnRightBox.addItem(juce::String(d->inputChannelNames[i]), static_cast<int>(i) + 2);
        }
        for (std::size_t i = 0; i < d->sampleRates.size(); ++i)
            rateBox.addItem(rateText(d->sampleRates[i]), static_cast<int>(i) + 1);

        // Defaults: the first two outputs, no return, the highest rate not below 48 kHz.
        int left = 1, right = std::min<int>(2, static_cast<int>(d->outputChannelNames.size()));
        int retLeft = kNone, retRight = kNone;
        int rate = 1;
        if (const auto r = audio::negotiateSampleRate(*d, 48000.0))
            rate = static_cast<int>(std::find(d->sampleRates.begin(), d->sampleRates.end(), *r) - d->sampleRates.begin()) + 1;

        // A saved mapping wins when it still matches this device by names.
        if (saved && saved->output.backend == d->backend && saved->output.deviceName == d->name)
        {
            if (const auto pair = audio::resolveMapping(*d, saved->output))
            {
                left = pair->left + 1;
                right = pair->right + 1;
            }
            if (saved->returnInput)
            {
                const auto& names = d->inputChannelNames;
                const auto l = std::find(names.begin(), names.end(), saved->returnInput->left);
                const auto r = std::find(names.begin(), names.end(), saved->returnInput->right);
                if (l != names.end() && r != names.end())
                {
                    retLeft = static_cast<int>(l - names.begin()) + 2;
                    retRight = static_cast<int>(r - names.begin()) + 2;
                }
            }
            const auto it = std::find(d->sampleRates.begin(), d->sampleRates.end(), saved->sampleRate);
            if (it != d->sampleRates.end())
                rate = static_cast<int>(it - d->sampleRates.begin()) + 1;
        }

        leftBox.setSelectedId(left, juce::dontSendNotification);
        rightBox.setSelectedId(right, juce::dontSendNotification);
        returnLeftBox.setSelectedId(retLeft, juce::dontSendNotification);
        returnRightBox.setSelectedId(retRight, juce::dontSendNotification);
        if (!d->sampleRates.empty())
            rateBox.setSelectedId(rate, juce::dontSendNotification);
    }
    filling = false;
}

void AudioSettingsComponent::apply()
{
    const auto* d = selectedDevice();
    if (d == nullptr)
    {
        lastValidation = {};
        lastValidation.problems = {audio::RoutingProblem::DeviceUnavailable};
        status.setText("No audio output device was found. Connect the interface and press Rescan.", juce::dontSendNotification);
        if (onRoutingChanged)
            onRoutingChanged({}, false);
        return;
    }

    audio::RoutingRequest request;
    request.output = {leftBox.getSelectedId() - 1, rightBox.getSelectedId() - 1};
    if (returnLeftBox.getSelectedId() > kNone && returnRightBox.getSelectedId() > kNone)
        request.returnInput = audio::ChannelPair{returnLeftBox.getSelectedId() - 2, returnRightBox.getSelectedId() - 2};
    const int rateIndex = rateBox.getSelectedId() - 1;
    request.sampleRate = rateIndex >= 0 && rateIndex < static_cast<int>(d->sampleRates.size())
                             ? d->sampleRates[static_cast<std::size_t>(rateIndex)]
                             : 0.0;

    lastValidation = backend.select(*d, request);

    juce::String text;
    if (lastValidation.ok())
        text = "Ready: " + juce::String(d->backend) + " / " + juce::String(d->name) + ", " + leftBox.getText() + " + "
               + rightBox.getText() + ", " + rateText(request.sampleRate) + ".";
    else
        for (auto p : lastValidation.problems)
            text += juce::String(audio::describe(p)) + "\n";
    status.setText(text, juce::dontSendNotification);

    audio::StoredRouting stored;
    stored.output = audio::describeMapping(*d, request.output);
    if (request.returnInput)
    {
        stored.returnInput = audio::describeMapping(*d, {0, 1});
        stored.returnInput->left = d->inputChannelNames[static_cast<std::size_t>(request.returnInput->left)];
        stored.returnInput->right = d->inputChannelNames[static_cast<std::size_t>(request.returnInput->right)];
    }
    stored.sampleRate = request.sampleRate;
    saved = stored;
    if (onRoutingChanged)
        onRoutingChanged(stored, lastValidation.ok());
}

void AudioSettingsComponent::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff161617));
}

void AudioSettingsComponent::resized()
{
    auto area = getLocalBounds().reduced(14);
    const auto row = [&](juce::Label& l, juce::Component& c) {
        auto r = area.removeFromTop(30);
        l.setBounds(r.removeFromLeft(110));
        c.setBounds(r.reduced(0, 2));
        area.removeFromTop(4);
    };
    row(backendLabel, backendBox);
    row(deviceLabel, deviceBox);
    row(leftLabel, leftBox);
    row(rightLabel, rightBox);
    row(returnLeftLabel, returnLeftBox);
    row(returnRightLabel, returnRightBox);
    row(rateLabel, rateBox);
    auto bottom = area.removeFromBottom(28);
    refreshButton.setBounds(bottom.removeFromRight(100));
    status.setBounds(area);
}
} // namespace reeltease::ui
