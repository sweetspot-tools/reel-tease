#pragma once

#include <atomic>
#include <memory>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "Arrangement.h"
#include "ProjectController.h"

namespace reeltease::ui
{
// Asks the arrangement engine for proposals and applies the one the user picks. Nothing is reordered until APPLY, and
// editing the lists by hand never triggers a new search: proposals come only on command.
class ArrangementChooser : public juce::Component, private juce::Thread
{
public:
    explicit ArrangementChooser(ProjectController&);
    ~ArrangementChooser() override;

    juce::Rectangle<int> boxBounds() const;
    void projectChanged(); // stale proposals are dropped

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void run() override;
    void suggest();
    void showResult(std::vector<ArrangementCandidate> result, int generation);
    void updateButtons();

    ProjectController& controller;
    juce::TextButton strategyButtons[4];
    juce::TextButton suggestButton { "Suggest" };
    juce::TextButton candidateButtons[3];
    juce::TextButton applyButton { "Apply" };
    juce::String message;

    ArrangementRequest pending;
    std::vector<ArrangementCandidate> candidates;
    int selected = -1;
    int strategy = 0;
    std::atomic<int> generation { 0 };
    bool busy = false;
};
} // namespace reeltease::ui
