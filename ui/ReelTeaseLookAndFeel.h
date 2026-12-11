#pragma once

#include <fairy_juce_ui/RackLookAndFeel.h>

namespace reeltease::ui
{
// The Fairy Tapes rack look (fairy_juce::RackLookAndFeel) with the aluminium button of the current design system:
// grey aluminium face with a light border and dark name, lit amber for the active choice, a small shadow that
// disappears when pressed.
class ReelTeaseLookAndFeel : public fairy_juce::RackLookAndFeel
{
public:
    ReelTeaseLookAndFeel();

    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
};
} // namespace reeltease::ui
