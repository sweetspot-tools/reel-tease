#pragma once

#include <functional>

#include <juce_gui_basics/juce_gui_basics.h>

#include "AudioEngine.h"
#include "MeterComponent.h"
#include "UiModel.h"

namespace reeltease::ui
{
// Play a side, stop, and listen to the transitions between tracks. It only shows state and reports button presses;
// MainComponent owns the engine.
class TransportComponent : public juce::Component
{
public:
    TransportComponent();

    std::function<void(audio::SideId)> onPlay;
    std::function<void()> onStop;
    std::function<void()> onPreviousTransition, onNextTransition, onPreviewTransition;
    std::function<void(audio::SideId)> onPreviewSideChanged;

    void setMeters(const audio::MeterSnapshot& m) { meter.setSnapshot(m); }
    std::function<void()> onResetMeters;

    void setReading(const TransportReading& reading, int transitionCount, std::optional<int> currentTransition);
    audio::SideId previewSide() const noexcept { return side; }

    juce::Rectangle<int> boxBounds() const;
    juce::Rectangle<int> readoutBounds() const;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void toggleSide();

    juce::TextButton playA { "Play A" }, playB { "Play B" }, stopButton { "Stop" }, sideButton { "Side A" },
        previousButton { "Prev" }, previewButton { "Preview" }, nextButton { "Next" };
    MeterComponent meter;
    audio::SideId side = audio::SideId::A;
    TransportReading reading;
    int count = 0;
    std::optional<int> current;
};
} // namespace reeltease::ui
