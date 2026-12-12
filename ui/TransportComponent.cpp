#include "TransportComponent.h"

#include <fairy_juce_ui/RackLookAndFeel.h>

namespace reeltease::ui
{
using fairy_juce::RackLookAndFeel;

TransportComponent::TransportComponent()
{
    for (auto* b : {&playA, &playB, &stopButton, &sideButton, &previousButton, &previewButton, &nextButton})
        addAndMakeVisible(*b);
    addAndMakeVisible(meter);
    meter.onReset = [this] { if (onResetMeters) onResetMeters(); };

    playA.onClick = [this] { if (onPlay) onPlay(audio::SideId::A); };
    playB.onClick = [this] { if (onPlay) onPlay(audio::SideId::B); };
    stopButton.onClick = [this] { if (onStop) onStop(); };
    sideButton.onClick = [this] { toggleSide(); };
    previousButton.onClick = [this] { if (onPreviousTransition) onPreviousTransition(); };
    nextButton.onClick = [this] { if (onNextTransition) onNextTransition(); };
    previewButton.onClick = [this] { if (onPreviewTransition) onPreviewTransition(); };
    setReading({}, 0, std::nullopt);
}

void TransportComponent::toggleSide()
{
    side = side == audio::SideId::A ? audio::SideId::B : audio::SideId::A;
    sideButton.setButtonText(side == audio::SideId::A ? "Side A" : "Side B");
    if (onPreviewSideChanged)
        onPreviewSideChanged(side);
}

void TransportComponent::setReading(const TransportReading& r, int transitionCount, std::optional<int> currentTransition)
{
    reading = r;
    count = transitionCount;
    current = currentTransition;

    playA.setToggleState(r.active && r.status.find("SIDE A") != std::string::npos, juce::dontSendNotification);
    playB.setToggleState(r.active && r.status.find("SIDE B") != std::string::npos, juce::dontSendNotification);
    stopButton.setEnabled(r.active || r.status == "FINISHED");
    const bool any = transitionCount > 0;
    previousButton.setEnabled(any);
    nextButton.setEnabled(any);
    previewButton.setEnabled(any);
    repaint();
}

juce::Rectangle<int> TransportComponent::readoutBounds() const
{
    auto box = boxBounds().reduced(14, 8);
    return box.removeFromRight(juce::jmin(220, box.getWidth() / 3));
}

juce::Rectangle<int> TransportComponent::boxBounds() const
{
    return getLocalBounds().withTrimmedBottom(10);
}

void TransportComponent::paint(juce::Graphics& g)
{
    RackLookAndFeel::drawBoxWithTitle(g, boxBounds(), "TRANSPORT", RackLookAndFeel::TitleSide::bottom);

    auto readout = readoutBounds();
    g.setFont(RackLookAndFeel::silkscreenFont(11.0f));
    g.setColour(reading.active ? fairy_juce::colours::amber : fairy_juce::colours::white);
    g.drawText(juce::String(reading.status), readout.removeFromTop(16), juce::Justification::centredRight, false);
    g.setFont(RackLookAndFeel::silkscreenFont(15.0f));
    g.setColour(fairy_juce::colours::white);
    g.drawText(juce::String(reading.remaining), readout.removeFromTop(18), juce::Justification::centredRight, false);
    if (!reading.counter.empty())
    {
        g.setFont(RackLookAndFeel::silkscreenFont(9.0f));
        g.setColour(fairy_juce::colours::silkscreen);
        g.drawText(juce::String(reading.counter), readout.removeFromTop(13), juce::Justification::centredRight, false);
    }
    if (!reading.warning.empty())
    {
        g.setFont(RackLookAndFeel::silkscreenFont(8.0f));
        g.setColour(fairy_juce::colours::amber);
        g.drawFittedText(juce::String(reading.warning), readout, juce::Justification::centredRight, 2, 1.0f);
    }
    else if (count > 0)
    {
        g.setFont(RackLookAndFeel::silkscreenFont(8.0f));
        g.setColour(fairy_juce::colours::silkscreen);
        g.drawText(current ? "TRANSITION " + juce::String(*current + 1) + "/" + juce::String(count)
                           : juce::String(count) + (count == 1 ? " TRANSITION" : " TRANSITIONS"),
                   readout, juce::Justification::centredRight, false);
    }
}

void TransportComponent::resized()
{
    auto box = boxBounds().reduced(12, 8);
    box.removeFromRight(readoutBounds().getWidth() + 8);
    auto row = box.removeFromTop(26);
    box.removeFromTop(6);
    meter.setBounds(box);
    const auto place = [&](juce::Component& c, int w, int gapAfter) {
        c.setBounds(row.removeFromLeft(w));
        row.removeFromLeft(gapAfter);
    };
    place(playA, 62, 4);
    place(playB, 62, 4);
    place(stopButton, 54, 18);
    place(sideButton, 62, 6);
    place(previousButton, 46, 4);
    place(previewButton, 66, 4);
    place(nextButton, 46, 0);
}
} // namespace reeltease::ui
