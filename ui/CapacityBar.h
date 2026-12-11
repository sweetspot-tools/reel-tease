#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Duration.h"

namespace reeltease::ui
{
// How full a side of the cassette is: LED segments in amber, red when the side holds more than the tape, with the
// used and free time in text (colour is never the only signal).
class CapacityBar : public juce::Component
{
public:
    void setValues(Duration used, Duration capacity);
    void paint(juce::Graphics&) override;

    static constexpr int kSegments = 45;

private:
    Duration used;
    Duration capacity = Duration::fromSeconds(2700);
};
} // namespace reeltease::ui
