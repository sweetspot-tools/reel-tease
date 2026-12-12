#pragma once

#include <functional>
#include <optional>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "DeviceRouting.h"
#include "JuceAudioDeviceBackend.h"
#include "RoutingSettings.h"

namespace reeltease::ui
{
// Explicit device and channel routing: backend, device, output pair, optional return input pair and sample rate.
// Nothing is switched automatically; a routing that cannot be armed is shown with the reason and is not applied.
class AudioSettingsComponent : public juce::Component
{
public:
    AudioSettingsComponent(audio::JuceAudioDeviceBackend& backend, std::optional<audio::StoredRouting> saved);

    // Called after every user change with the routing as stored and whether it can be armed.
    std::function<void(const audio::StoredRouting&, bool valid)> onRoutingChanged;

    void resized() override;
    void paint(juce::Graphics&) override;

    const audio::RoutingValidation& validation() const noexcept { return lastValidation; }

private:
    void refreshDevices();
    void fillDeviceBox();
    void fillChannelBoxes();
    void apply();
    const audio::DeviceProfile* selectedDevice() const;

    audio::JuceAudioDeviceBackend& backend;
    std::vector<audio::DeviceProfile> devices;
    std::vector<const audio::DeviceProfile*> shown; // devices of the selected backend, in device box order
    std::optional<audio::StoredRouting> saved;
    audio::RoutingValidation lastValidation;
    bool filling = false;

    juce::Label backendLabel { {}, "Backend" }, deviceLabel { {}, "Device" }, leftLabel { {}, "Output left" },
        rightLabel { {}, "Output right" }, returnLeftLabel { {}, "Return left" }, returnRightLabel { {}, "Return right" },
        rateLabel { {}, "Sample rate" };
    juce::ComboBox backendBox, deviceBox, leftBox, rightBox, returnLeftBox, returnRightBox, rateBox;
    juce::TextButton refreshButton { "Rescan" };
    juce::Label status;
};
} // namespace reeltease::ui
