#pragma once

#include <functional>

#include <juce_gui_basics/juce_gui_basics.h>

#include "MeterBridge.h"

namespace reeltease::ui
{
// Two LED rows (left, right) lit by RMS with a white marker on the sample peak, and the loudness readings. The peak is
// a SAMPLE peak and says so; nothing here is a true-peak reading.
class MeterComponent : public juce::Component
{
public:
    MeterComponent();
    void setSnapshot(const audio::MeterSnapshot&);
    std::function<void()> onReset;

    void paint(juce::Graphics&) override;
    void resized() override;

    static constexpr int kSegments = 48;

private:
    audio::MeterSnapshot snapshot;
    juce::TextButton resetButton { "Reset" };
};
} // namespace reeltease::ui
