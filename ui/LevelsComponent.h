#pragma once

#include <atomic>
#include <map>
#include <optional>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "JuceTrackSource.h"
#include "LevelsModel.h"
#include "ProjectController.h"

namespace reeltease::ui
{
// Measure the tracks, pick a target (sample peak, RMS or LUFS), see what gain each track would get and why, and apply
// it. Linked tracks share one gain; a track can be detached. Nothing is applied until Apply, and a gain that would clip
// is never proposed.
class LevelsComponent : public juce::Component, private juce::TableListBoxModel
{
public:
    LevelsComponent(ProjectController& controller, std::map<std::uint64_t, TrackMeasurement>& measurements,
                    audio::JuceTrackSourceFactory& factory);
    ~LevelsComponent() override;

    void refresh(); // the project changed
    bool canApply() const noexcept { return applyButton.isEnabled(); }
    void apply();
    int numRows() const noexcept { return static_cast<int>(rows.size()); }
    std::optional<TrimProposal> currentProposal() const { return proposal; }
    void resized() override;
    void paint(juce::Graphics&) override;

private:
    class Measurer;
    class GainLabel;

    int getNumRows() override { return static_cast<int>(rows.size()); }
    void paintRowBackground(juce::Graphics&, int row, int width, int height, bool selected) override;
    void paintCell(juce::Graphics&, int row, int column, int width, int height, bool selected) override;
    void cellClicked(int row, int column, const juce::MouseEvent&) override;
    juce::Component* refreshComponentForCell(int row, int column, bool selected, juce::Component* existing) override;

    void kindChanged();
    void analyze();
    void measured(TrackMeasurement m, int done, int total);
    void recompute();

    ProjectController& controller;
    std::map<std::uint64_t, TrackMeasurement>& results;
    audio::JuceTrackSourceFactory& factory;

    juce::ComboBox kindBox;
    juce::TextEditor valueEditor;
    juce::TextButton analyzeButton { "Analyze" }, applyButton { "Apply" };
    juce::Label targetLabel { {}, "Target" }, status;
    juce::TableListBox table;

    std::vector<LevelsRow> rows;
    std::optional<TrimProposal> proposal;
    std::unique_ptr<Measurer> measurer;
};
} // namespace reeltease::ui
