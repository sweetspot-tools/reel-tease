#pragma once

// The guided calibration window: one step at a time, in plain language, with separate left and right results. It only
// shows and forwards: every decision, safety check and measurement lives in CalibrationWizardController.

#include <functional>

#include <juce_gui_basics/juce_gui_basics.h>

#include "CalibrationWizardController.h"
#include "PresetStore.h"

namespace reeltease::ui
{
class CalibrationWizard : public juce::Component, private juce::Timer
{
public:
    CalibrationWizard(calibration::CalibrationWizardController& controller, presets::PresetStore& presets, calibration::MeasurementStore& store);
    ~CalibrationWizard() override;

    void resized() override;
    void paint(juce::Graphics&) override;

    // The routing the user chose in Audio settings, shown in the Routing step. Input monitoring counts as ON until
    // the user ticks the box that says it is off.
    void setRoutingPlan(calibration::RoutingPlan p, const juce::String& description);
    // What the window does when the user keeps a result or closes it.
    std::function<void(const calibration::MeasurementRecord&)> onKept;
    std::function<void()> onClose;
    std::function<void()> onEditPresets; // the owner opens the preset editor
    void reloadPresets();                // after the library changed
    // Quick check: where the check and any decision to go ahead against it are logged.
    void setQuickLog(calibration::SessionLog* log, std::string project) { quickLog = log; projectName = std::move(project); }
    // For tests: one tick without waiting for the timer.
    void tick() { timerCallback(); }

    juce::String titleText() const { return title.getText(); }
    juce::String bodyText() const { return body.getText(); }
    juce::String resultText() const { return results.getText(); }
    juce::String primaryText() const { return primary.getButtonText(); }
    bool monitoringConfirmed() const { return monitoring.getToggleState(); }
    void setMonitoringConfirmed(bool v) { monitoring.setToggleState(v, juce::dontSendNotification); applyChoices(); }
    void chooseDefaults(); // first interface, deck and cassette of the library
    void clickPrimary() { primaryClicked(); }
    void clickSecondary() { secondary.onClick(); }

private:
    void timerCallback() override;
    void refresh();
    void applyChoices();
    void primaryClicked();
    void fillResults();

    calibration::CalibrationWizardController& controller;
    presets::PresetStore& presets;
    calibration::MeasurementStore& store;

    juce::Label title, stepLine, body, message, routingText, results, progressText;
    juce::ComboBox interfaceBox, deckBox, cassetteBox;
    juce::ToggleButton monitoring { "Input monitoring is off on my interface" };
    juce::TextButton editPresets { "Edit presets..." }, back { "Back" }, cancel { "Cancel" }, primary { "Next" }, secondary { "" }, tertiary { "" };
    double progressValue = 0.0;
    juce::ProgressBar bar { progressValue };
    juce::String routingDescription;
    std::vector<presets::AudioInterfacePreset> interfaces;
    std::vector<presets::DeckPreset> decks;
    std::vector<presets::CassettePreset> cassettes;
    calibration::RoutingPlan plan;
    calibration::SessionLog* quickLog = nullptr;
    std::string projectName;
};
} // namespace reeltease::ui
