#include "ReelTeaseLookAndFeel.h"

namespace reeltease::ui
{
namespace
{
const juce::Colour aluminium { 0xff9a9ca1 };
const juce::Colour aluminiumBorder { 0xffb8b8bb };
const juce::Colour aluminiumText { 0xff1a1a1c };
bool isLit(const juce::Button& b) { return b.getClickingTogglesState() && b.getToggleState(); }
} // namespace

ReelTeaseLookAndFeel::ReelTeaseLookAndFeel()
{
    // Message boxes (export result, errors) in the rack colours.
    setColour(juce::AlertWindow::backgroundColourId, fairy_juce::colours::panel);
    setColour(juce::AlertWindow::textColourId, fairy_juce::colours::white);
    setColour(juce::AlertWindow::outlineColourId, fairy_juce::colours::white);
}

void ReelTeaseLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour&,
                                                bool highlighted, bool down)
{
    auto face = button.getLocalBounds().toFloat().reduced(1.5f);
    const bool lit = isLit(button);
    const float press = down ? 1.0f : 0.0f;
    if (!down)
    {
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillRoundedRectangle(face.translated(0.8f, 1.4f), 2.0f);
    }
    face = face.translated(press * 0.8f, press * 1.2f);
    auto fill = lit ? fairy_juce::colours::amber : aluminium;
    if (highlighted && !down)
        fill = fill.brighter(0.06f);
    g.setColour(fill);
    g.fillRoundedRectangle(face, 2.0f);
    g.setColour(lit ? fairy_juce::colours::faceButtonLitBorder : aluminiumBorder);
    g.drawRoundedRectangle(face, 2.0f, 1.0f);
}

juce::Font ReelTeaseLookAndFeel::getTextButtonFont(juce::TextButton&, int)
{
    return silkscreenFont(9.0f, 0.04f);
}

void ReelTeaseLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button, bool, bool down)
{
    g.setFont(getTextButtonFont(button, button.getHeight()));
    g.setColour((isLit(button) ? fairy_juce::colours::faceButtonLitText : aluminiumText)
                    .withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.45f));
    auto area = button.getLocalBounds();
    if (down)
        area = area.translated(1, 1);
    g.drawText(button.getButtonText().toUpperCase(), area, juce::Justification::centred, false);
}
} // namespace reeltease::ui
