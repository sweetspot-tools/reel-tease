#include "MeterComponent.h"

#include <fairy_juce_ui/RackLookAndFeel.h>

#include "UiModel.h"

namespace reeltease::ui
{
using fairy_juce::RackLookAndFeel;

namespace
{
const juce::Colour red { 0xffe8392b };
constexpr int kRedSegments = 3; // the top three LEDs (above about -4 dBFS) are red
} // namespace

MeterComponent::MeterComponent()
{
    addAndMakeVisible(resetButton);
    resetButton.onClick = [this] { if (onReset) onReset(); };
}

void MeterComponent::setSnapshot(const audio::MeterSnapshot& s)
{
    snapshot = s;
    repaint();
}

void MeterComponent::resized()
{
    resetButton.setBounds(getLocalBounds().removeFromRight(46).withSizeKeepingCentre(46, 22));
}

void MeterComponent::paint(juce::Graphics& g)
{
    auto area = getLocalBounds();
    area.removeFromRight(52);
    auto text = area.removeFromRight(juce::jmin(150, area.getWidth() / 2));
    area.removeFromRight(8);

    // LED rows
    const int rowH = area.getHeight() / 2;
    for (int c = 0; c < 2; ++c)
    {
        auto row = area.removeFromTop(rowH);
        g.setFont(RackLookAndFeel::silkscreenFont(9.0f));
        g.setColour(fairy_juce::colours::silkscreen);
        g.drawText(c == 0 ? "L" : "R", row.removeFromLeft(14), juce::Justification::centredLeft, false);

        const int lit = litSegmentsFor(snapshot.rmsDb[c], kSegments);
        const int peak = litSegmentsFor(snapshot.samplePeakDb[c], kSegments);
        const float pitch = static_cast<float>(row.getWidth()) / kSegments;
        const float h = juce::jmin(9.0f, static_cast<float>(row.getHeight()) - 3.0f);
        const float y = row.getCentreY() - h * 0.5f;
        for (int i = 0; i < kSegments; ++i)
        {
            const bool isPeak = peak > 0 && i == peak - 1;
            const bool isRed = i >= kSegments - kRedSegments;
            juce::Colour colour = fairy_juce::colours::ledOff;
            if (i < lit)
                colour = isRed ? red : fairy_juce::colours::amber;
            if (isPeak)
                colour = isRed ? red : fairy_juce::colours::white;
            const juce::Rectangle<float> seg(row.getX() + pitch * static_cast<float>(i), y, juce::jmax(2.0f, pitch * 0.74f), h);
            g.setColour(colour);
            g.fillRoundedRectangle(seg, 0.7f);
        }
    }

    // Readings
    g.setFont(RackLookAndFeel::silkscreenFont(9.0f));
    g.setColour(fairy_juce::colours::white);
    const auto line = [&](const juce::String& label, const std::string& value, juce::Rectangle<int> r) {
        g.setColour(fairy_juce::colours::silkscreen);
        g.drawText(label, r.removeFromLeft(50), juce::Justification::centredLeft, false);
        g.setColour(fairy_juce::colours::white);
        g.drawText(juce::String(value), r, juce::Justification::centredRight, false);
    };
    const int third = text.getHeight() / 3;
    line("MOMENT", formatLevel(snapshot.momentaryLufs) + " LUFS", text.removeFromTop(third));
    line("SHORT", formatLevel(snapshot.shortTermLufs) + " LUFS", text.removeFromTop(third));
    line("INTEGR", formatLevel(snapshot.integratedLufs) + " LUFS", text.removeFromTop(third));
}
} // namespace reeltease::ui
