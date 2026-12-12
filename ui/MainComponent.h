#pragma once

#include <memory>

#include <juce_gui_basics/juce_gui_basics.h>

#include "ArrangementChooser.h"
#include "AudioSettingsComponent.h"
#include "JuceAudioDeviceBackend.h"
#include "M3uExporter.h"
#include "AudioFileInspector.h"
#include "ProjectController.h"
#include "ReelTeaseLookAndFeel.h"
#include "SideListComponent.h"
#include "UiState.h"

#include <fairy_juce_ui/WearLayer.h>

namespace reeltease::ui
{
// The Arrange view: side A and side B next to each other, the unplaced tracks and the arrangement proposals below.
class MainComponent : public juce::Component, public juce::DragAndDropContainer
{
public:
    explicit MainComponent(CassetteProject project = {});
    ~MainComponent() override;

    ProjectController& getController() noexcept { return controller; }
    UiState& getState() noexcept { return state; }

    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

    void importFiles(std::vector<juce::File>); // also used by the file chooser

private:
    void projectChanged();
    void addTracks();
    void exportPlaylists();
    void openAudioSettings();

    ReelTeaseLookAndFeel lookAndFeel;
    ProjectController controller;
    UiState state;

    SideListComponent sideA, sideB, unplaced;
    ArrangementChooser chooser;
    juce::TextButton addButton { "Add tracks" };
    juce::TextButton exportButton { "Export M3U8" };
    juce::TextButton audioButton { "Audio" };
    juce::TextButton undoButton { "Undo" };
    juce::TextButton redoButton { "Redo" };
    fairy_juce::WearLayer background { fairy_juce::WearLayer::Layer::Background };
    fairy_juce::WearLayer tape { fairy_juce::WearLayer::Layer::Tape };

    juce::AudioDeviceManager deviceManager;
    audio::JuceAudioDeviceBackend deviceBackend { deviceManager };
    juce::Component::SafePointer<juce::DialogWindow> audioDialog;

    std::unique_ptr<juce::FileChooser> fileChooser;
    AudioInspectionJob job;
    AnalysisCache* cache = nullptr;
};
} // namespace reeltease::ui
