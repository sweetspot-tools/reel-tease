#pragma once

#include <functional>

#include <juce_gui_basics/juce_gui_basics.h>

#include "ProjectController.h"
#include "Track.h"

namespace reeltease::ui
{
// One track of a list: number, title, artist, duration and the "pause after this track" field. Drag it to move it.
class TrackRowComponent : public juce::Component
{
public:
    struct Data
    {
        TrackId id;
        ListId list = ListId::SideA;
        int index = 0;
        juce::String title;
        juce::String artist;
        juce::String duration; // "3:27"
        juce::String pause;    // "2.0 s"
        juce::String counter;  // "~142": where the tape counter should read at the start of this track; empty if unknown
        bool selected = false;
        bool missing = false;     // the audio file was not found
        bool pausePlayed = true;  // false for the last track of a side: kept, not played
        bool showPause = true;
    };

    TrackRowComponent();

    void setData(const Data&);
    const Data& getData() const noexcept { return data; }

    std::function<void(TrackId)> onSelect;
    std::function<void(TrackId, const juce::String&)> onPauseEdited;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;

private:
    Data data;
    juce::Label pauseField;
    bool dragStarted = false;
};
} // namespace reeltease::ui
