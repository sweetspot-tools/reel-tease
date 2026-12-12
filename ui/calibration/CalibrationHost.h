#pragma once

// What the calibration dialog holds: the controller, the device connection and the window, created and destroyed in the
// order that keeps the audio callback from outliving what it calls.

#include "CalibrationWizard.h"
#include "JuceCalibrationIo.h"

namespace reeltease::ui
{
class CalibrationHost : public juce::Component
{
public:
    CalibrationHost(juce::AudioDeviceManager& manager, presets::PresetStore& presets, calibration::MeasurementStore& store,
                    calibration::WizardOptions options, const CalibrationDevice& device, calibration::RoutingPlan plan, const juce::String& routingText)
        : controller(options), io(manager, controller), wizard(controller, presets, store)
    {
        controller.setSampleRate(options.sampleRate);
        addAndMakeVisible(wizard);
        wizard.setRoutingPlan(std::move(plan), routingText);
        io.onDeviceLost = [this] { controller.deviceLost(); };
        startError = io.start(device);
        if (startError.empty() && io.sampleRate() > 0.0 && std::abs(io.sampleRate() - options.sampleRate) > 1.0)
            controller.setSampleRate(io.sampleRate()); // the device chose another rate: the sequences follow it
        wizard.onKept = [this](const calibration::MeasurementRecord& r) { if (onKept) onKept(r); };
        wizard.onClose = [this] { if (onClose) onClose(); };
        setSize(wizard.getWidth(), wizard.getHeight());
    }
    ~CalibrationHost() override { io.stop(); }
    void resized() override { wizard.setBounds(getLocalBounds()); }
    void reloadPresets() { wizard.reloadPresets(); }
    void setQuickLog(calibration::SessionLog* log, std::string project) { wizard.setQuickLog(log, std::move(project)); }
    void setEditPresets(std::function<void()> f) { wizard.onEditPresets = std::move(f); }

    std::string startError;
    std::function<void(const calibration::MeasurementRecord&)> onKept;
    std::function<void()> onClose;

private:
    calibration::CalibrationWizardController controller;
    JuceCalibrationIo io;
    CalibrationWizard wizard;
};
} // namespace reeltease::ui
