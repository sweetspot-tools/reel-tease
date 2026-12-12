#pragma once

#include <memory>

#include <juce_gui_basics/juce_gui_basics.h>

#include "CapacityBar.h"
#include "CounterView.h"
#include "ProjectController.h"
#include "TrackRowComponent.h"
#include "UiState.h"

namespace reeltease::ui
{
// One list of tracks in a rack box: side A, side B or the unplaced tracks. Rows are virtualized. Tracks move by drag and
// drop (an amber line shows where it will land) or from the keyboard: Alt+Up / Alt+Down within the list, Alt+Left /
// Alt+Right to the other side.
class SideListComponent : public juce::Component,
                          public juce::ListBoxModel,
                          public juce::DragAndDropTarget
{
public:
    SideListComponent(ProjectController&, UiState&, ListId, juce::String title);
    ~SideListComponent() override;

    ListId listId() const noexcept { return list; }
    void refresh();              // after the project or the selection changed
    void setCounter(CounterView view) { counterView = std::move(view); } // sides only; call refresh() after
    bool containsSelection() const;
    void focusList();
    bool listHasFocus() const;

    // Where the box is drawn, so the panel can keep wear off it.
    juce::Rectangle<int> boxBounds() const;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;

    // ListBoxModel
    int getNumRows() override;
    void paintListBoxItem(int, juce::Graphics&, int, int, bool) override {}
    juce::Component* refreshComponentForRow(int row, bool isSelected, juce::Component* existing) override;
    void selectedRowsChanged(int lastRowSelected) override;

    // DragAndDropTarget
    bool isInterestedInDragSource(const SourceDetails&) override;
    void itemDragEnter(const SourceDetails&) override;
    void itemDragMove(const SourceDetails&) override;
    void itemDragExit(const SourceDetails&) override;
    void itemDropped(const SourceDetails&) override;

private:
    class KeyedListBox;

    const std::vector<Track>& tracks() const;
    int gapAt(juce::Point<int> inThisComponent) const;
    bool handleKey(const juce::KeyPress&);
    int rowOfSelection() const;

    ProjectController& controller;
    UiState& state;
    ListId list;
    juce::String title;
    CounterView counterView;
    CapacityBar capacity;
    juce::Label summary; // unplaced: "3 tracks · 12:40"
    std::unique_ptr<KeyedListBox> listBox;
    int dropGap = -1;
    bool syncing = false;
};
} // namespace reeltease::ui
