#include "CapacityBar.h"

#include <fairy_juce_ui/RackLookAndFeel.h>

#include "UiModel.h"

namespace reeltease::ui
{
namespace
{
const juce::Colour red { 0xffe8392b };
using fairy_juce::RackLookAndFeel;
} // namespace

void CapacityBar::setValues(Duration newUsed, Duration newCapacity)
{
    if (used == newUsed && capacity == newCapacity)
        return;
    used = newUsed;
    capacity = newCapacity;
    repaint();
}

void CapacityBar::paint(juce::Graphics& g)
{
    const auto reading = capacityReading(used, capacity, kSegments);
    auto area = getLocalBounds();

    const auto label = juce::String("CAPACITY");
    g.setFont(RackLookAndFeel::silkscreenFont(9.0f, 0.08f));
    g.setColour(fairy_juce::colours::silkscreen);
    const int labelWidth = 62;
    g.drawText(label, area.removeFromLeft(labelWidth), juce::Justification::centredLeft, false);

    const auto value = juce::String(formatClock(used)) + " / " + formatClock(capacity);
    const auto note = reading.over ? "OVER " + juce::String(formatClock(reading.overBy)) : juce::String(formatClock(reading.free)) + " FREE";
    const int valueWidth = 150;
    auto valueArea = area.removeFromRight(valueWidth);
    g.setFont(RackLookAndFeel::silkscreenFont(12.0f));
    g.setColour(reading.over ? red : fairy_juce::colours::amber);
    g.drawText(value, valueArea.removeFromTop(valueArea.getHeight() / 2 + 3), juce::Justification::centredRight, false);
    g.setFont(RackLookAndFeel::silkscreenFont(8.0f, 0.06f));
    g.setColour(reading.over ? red : fairy_juce::colours::silkscreen);
    g.drawText(note, valueArea, juce::Justification::topRight, false);

    // Segments fill what is left between the label and the value.
    area.reduce(6, 0);
    const float pitch = static_cast<float>(area.getWidth()) / kSegments;
    const float h = juce::jmin(11.0f, static_cast<float>(area.getHeight()) - 2.0f);
    const float y = area.getCentreY() - h * 0.5f - 3.0f;
    for (int i = 0; i < kSegments; ++i)
    {
        const bool lit = i < reading.litSegments;
        const juce::Rectangle<float> seg(area.getX() + pitch * static_cast<float>(i), y, juce::jmax(2.0f, pitch * 0.76f), h);
        g.setColour(lit ? (reading.over ? red : fairy_juce::colours::amber) : fairy_juce::colours::ledOff);
        g.fillRoundedRectangle(seg, 0.8f);
        g.setColour(juce::Colours::black);
        g.drawRoundedRectangle(seg, 0.8f, 0.6f);
    }
}
} // namespace reeltease::ui
