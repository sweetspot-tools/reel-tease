#include "TrackRowComponent.h"

#include <fairy_juce_ui/RackLookAndFeel.h>

namespace reeltease::ui
{
namespace
{
using fairy_juce::RackLookAndFeel;
namespace col = fairy_juce::colours;
const juce::Colour red { 0xffe8392b };
const int kPauseWidth = 58;
const int kDurationWidth = 46;
const int kCounterWidth = 56;
} // namespace

TrackRowComponent::TrackRowComponent()
{
    pauseField.setEditable(true, false, false);
    pauseField.setJustificationType(juce::Justification::centred);
    pauseField.setFont(RackLookAndFeel::silkscreenFont(11.0f));
    pauseField.setColour(juce::Label::textColourId, col::amber);
    pauseField.setColour(juce::Label::backgroundColourId, col::comboFill);
    pauseField.setColour(juce::Label::outlineColourId, col::comboBorder);
    pauseField.setColour(juce::Label::textWhenEditingColourId, col::white);
    pauseField.setColour(juce::Label::backgroundWhenEditingColourId, col::comboFill);
    pauseField.setColour(juce::Label::outlineWhenEditingColourId, col::amber);
    pauseField.onTextChange = [this] {
        if (onPauseEdited)
            onPauseEdited(data.id, pauseField.getText());
    };
    addAndMakeVisible(pauseField);
}

void TrackRowComponent::setData(const Data& d)
{
    data = d;
    pauseField.setText(d.pause, juce::dontSendNotification);
    pauseField.setVisible(d.showPause);
    pauseField.setAlpha(d.pausePlayed ? 1.0f : 0.45f);
    pauseField.setTooltip(d.pausePlayed ? "Pause after this track (click to edit)"
                                        : "Pause after this track. Not played: it is the last track of the side");
    repaint();
}

void TrackRowComponent::resized()
{
    auto area = getLocalBounds().reduced(6, 0);
    pauseField.setBounds(area.removeFromRight(kPauseWidth).withSizeKeepingCentre(kPauseWidth, 22));
}

void TrackRowComponent::paint(juce::Graphics& g)
{
    auto area = getLocalBounds();
    if (data.selected)
    {
        g.setColour(juce::Colour(0xff2b2618));
        g.fillRect(area);
        g.setColour(col::amber);
        g.fillRect(area.removeFromLeft(3));
    }
    g.setColour(juce::Colour(0xff3b3b3d));
    g.drawHorizontalLine(0, 0.0f, static_cast<float>(getWidth()));

    area = getLocalBounds().reduced(8, 0).withTrimmedLeft(2);
    auto numberArea = area.removeFromLeft(24);
    g.setFont(RackLookAndFeel::silkscreenFont(9.0f));
    g.setColour(juce::Colour(0xff777770));
    g.drawText(juce::String(data.index + 1).paddedLeft('0', 2), numberArea, juce::Justification::centredLeft, false);

    area.removeFromRight(kPauseWidth + 8);
    auto durationArea = area.removeFromRight(kDurationWidth);
    if (data.counter.isNotEmpty())
    {
        auto counterArea = area.removeFromRight(kCounterWidth);
        g.setFont(RackLookAndFeel::silkscreenFont(10.0f));
        g.setColour(col::silkscreen);
        g.drawText(data.counter, counterArea, juce::Justification::centredRight, false);
    }
    g.setFont(RackLookAndFeel::silkscreenFont(12.0f));
    g.setColour(col::white);
    g.drawText(data.duration, durationArea, juce::Justification::centredRight, false);

    auto textArea = area.reduced(4, 3);
    g.setFont(RackLookAndFeel::silkscreenFont(13.0f));
    g.setColour(col::white);
    g.drawText(data.title, textArea.removeFromTop(textArea.getHeight() * 11 / 20), juce::Justification::bottomLeft, true);
    g.setFont(RackLookAndFeel::silkscreenFont(9.5f));
    g.setColour(data.missing ? red : col::silkscreen);
    g.drawText(data.missing ? "FILE NOT FOUND" : data.artist, textArea, juce::Justification::topLeft, true);
}

void TrackRowComponent::mouseDown(const juce::MouseEvent&)
{
    dragStarted = false;
    if (onSelect)
        onSelect(data.id);
}

void TrackRowComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (dragStarted || e.getDistanceFromDragStart() < 6)
        return;
    auto* container = juce::DragAndDropContainer::findParentDragContainerFor(this);
    if (container == nullptr)
        return;
    dragStarted = true;
    juce::Array<juce::var> description;
    description.add(juce::var(static_cast<juce::int64>(data.id.value)));
    description.add(juce::var(static_cast<int>(data.list)));
    description.add(juce::var(data.index));
    auto image = createComponentSnapshot(getLocalBounds(), true);
    image.multiplyAllAlphas(0.85f);
    container->startDragging(juce::var(description), this, juce::ScaledImage(image));
}
} // namespace reeltease::ui
