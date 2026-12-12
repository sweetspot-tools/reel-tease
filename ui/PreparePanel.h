#pragma once

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "JuceTrackSource.h"
#include "PrepareController.h"

namespace reeltease::ui
{
// Analyze, Prepare All, Gentle / Normal / Strong, Apply All, and Recording / Original / Prepared. Per track it shows
// the state as text (READY / ADAPT / FINISH / WARNING), loudness, gain, peak, the measured margin when there is a
// calibration, and why. Nothing is applied until Apply All (or Apply on one track); blocked tracks say so and offer
// an explicit, recorded override.
class PreparePanel : public juce::Component, private juce::TableListBoxModel
{
public:
    // How the audible path is chosen while a side plays; set by the panel, acted on by the owner.
    enum class Listen
    {
        Recording, // the prepared signal as it will be recorded
        Original,
        Prepared   // level-matched to the original, for listening only
    };

    PreparePanel(preparation::PrepareController& prepare, ProjectController& project, audio::JuceTrackSourceFactory& factory);
    ~PreparePanel() override;

    void refresh(); // the project changed
    void resized() override;
    void paint(juce::Graphics&) override;

    std::function<void(Listen)> onListen;
    Listen listen() const noexcept { return mode; }

    // For tests and the owner.
    void startAnalysis();
    void cancelAnalysis();
    void applyAll();
    void selectRow(int row);
    int numRows() const noexcept { return static_cast<int>(rows.size()); }
    const std::vector<preparation::TrackStatus>& statuses() const noexcept { return rows; }
    juce::String detailText() const { return details.getText(); }

private:
    class Analyzer;
    class GainLabel;

    int getNumRows() override { return static_cast<int>(rows.size()); }
    void paintRowBackground(juce::Graphics&, int row, int width, int height, bool selected) override;
    void paintCell(juce::Graphics&, int row, int column, int width, int height, bool selected) override;
    void cellClicked(int row, int column, const juce::MouseEvent&) override;
    void selectedRowsChanged(int row) override { selectRow(row); }
    juce::Component* refreshComponentForCell(int row, int column, bool selected, juce::Component* existing) override;

    void analysed(int token, preparation::PreparationEvidence e, int done, int total);
    void setStrength(preparation::Strength s);
    void setListen(Listen l);
    void rebuild();
    void updateDetails();

    preparation::PrepareController& prepare;
    ProjectController& project;
    audio::JuceTrackSourceFactory& factory;

    juce::TextButton analyzeButton { "Analyze" }, cancelButton { "Cancel" }, prepareButton { "Prepare All" },
        applyButton { "Apply All" }, applyOneButton { "Apply" }, clearButton { "Clear" }, allowButton { "Allow clipping" };
    juce::TextButton gentle { "Gentle" }, normal { "Normal" }, strong { "Strong" };
    juce::TextButton recording { "Recording" }, original { "Original" }, preparedButton { "Prepared" };
    juce::Label status, calibration, listenLabel { {}, "Listen" }, details;
    juce::TableListBox table;

    std::vector<preparation::TrackStatus> rows;
    std::vector<preparation::PlaybackBlock> blocks;
    Listen mode = Listen::Recording;
    std::unique_ptr<Analyzer> analyzer;
    int selected = -1;
};
} // namespace reeltease::ui
