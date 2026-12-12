#pragma once

#include <map>
#include <memory>

#include <juce_gui_basics/juce_gui_basics.h>

#include "ArrangementChooser.h"
#include "AudioSettingsComponent.h"
#include "LevelsComponent.h"
#include "CalibrationHost.h"
#include "PreparePanel.h"
#include "PresetEditor.h"
#include "PrepareController.h"
#include "AudioEngine.h"
#include "CounterView.h"
#include "JuceAudioDeviceBackend.h"
#include "JuceTrackSource.h"
#include "TransportComponent.h"
#include "TransitionPreview.h"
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
class MainComponent : public juce::Component, public juce::DragAndDropContainer, private juce::Timer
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
    void updateCounters();
    std::optional<presets::DeckPreset> currentDeck() const;
    void addTracks();
    void exportPlaylists();
    void openAudioSettings();
    void openLevels();
    void openPrepare();
    void showCalibrationMenu();
    void openCalibration(bool quick);
    std::optional<calibration::MeasurementRecord> projectCalibration(presets::PresetSelection& current) const;
    void openPresets();
    void keepCalibration(const calibration::MeasurementRecord& record);
    void refreshCalibration(); // tells the preparation engine what the project's measurement says
    void applyListen(PreparePanel::Listen listen);
    void timerCallback() override;
    std::shared_ptr<const audio::PlaybackSnapshot> makeSnapshot() const;
    bool ensureRouting();
    void play(audio::SideId side);
    void stopPlayback();
    void stepTransition(int direction);
    void startPreview(audio::SideId side, int transition);
    void reportStart(audio::EngineResult result);
    void showPlaybackMessage(const juce::String& text);

    ReelTeaseLookAndFeel lookAndFeel;
    ProjectController controller;
    UiState state;

    SideListComponent sideA, sideB, unplaced;
    CounterView counterA, counterB; // the same views the side lists use, for the transport
    ArrangementChooser chooser;
    juce::TextButton addButton { "Add tracks" };
    juce::TextButton exportButton { "Export M3U8" };
    juce::TextButton audioButton { "Audio" };
    juce::TextButton levelsButton { "Levels" };
    juce::TextButton prepareButton { "Prepare" };
    juce::TextButton calibrateButton { "Calibrate" };
    juce::TextButton undoButton { "Undo" };
    juce::TextButton redoButton { "Redo" };
    fairy_juce::WearLayer background { fairy_juce::WearLayer::Layer::Background };
    fairy_juce::WearLayer tape { fairy_juce::WearLayer::Layer::Tape };

    juce::AudioDeviceManager deviceManager;
    audio::JuceAudioDeviceBackend deviceBackend { deviceManager };
    juce::Component::SafePointer<juce::DialogWindow> audioDialog;
    juce::Component::SafePointer<juce::DialogWindow> levelsDialog;
    juce::Component::SafePointer<LevelsComponent> levelsView;
    juce::Component::SafePointer<juce::DialogWindow> prepareDialog;
    juce::Component::SafePointer<PreparePanel> prepareView;
    juce::Component::SafePointer<juce::DialogWindow> calibrateDialog;
    juce::Component::SafePointer<juce::DialogWindow> presetsDialog;
    static juce::File dataFolder(const char* sub);
    presets::PresetStore presetStore { dataFolder("presets") };
    calibration::MeasurementStore measurementStore { dataFolder("measurements") };
    calibration::SessionLog sessionLog { dataFolder("logs").getChildFile("sessions.jsonl") };
    preparation::PrepareController prepareController { controller };
    PreparePanel::Listen listenMode = PreparePanel::Listen::Recording;
    std::map<std::uint64_t, TrackMeasurement> measurements; // what Analyze found, by track id; not saved

    juce::AudioFormatManager formats;
    audio::JuceTrackSourceFactory trackSources { formats };
    audio::AudioEngine engine { deviceBackend };
    audio::TransitionNavigator navigator;
    TransportComponent transport;
    bool routingReady = false;

    std::unique_ptr<juce::FileChooser> fileChooser;
    AudioInspectionJob job;
    AnalysisCache* cache = nullptr;
};
} // namespace reeltease::ui
