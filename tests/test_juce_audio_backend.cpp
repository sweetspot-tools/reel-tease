#include <catch2/catch_test_macros.hpp>

#include <juce_gui_basics/juce_gui_basics.h>

#include "JuceAudioDeviceBackend.h"

using namespace reeltease::audio;

// No sound card is needed: enumeration must simply work (and may return nothing) on a headless CI machine.
TEST_CASE("the JUCE backend enumerates devices without opening any", "[audio][juce]")
{
    juce::ScopedJuceInitialiser_GUI gui; // the device manager needs a message manager
    juce::AudioDeviceManager manager;
    JuceAudioDeviceBackend backend(manager);

    const auto names = backend.backendNames();
    for (const auto& n : names)
        CHECK_FALSE(n.empty());

    for (const auto& d : backend.enumerateDevices())
    {
        CHECK_FALSE(d.name.empty());
        CHECK_FALSE(d.backend.empty());
        CHECK(d.available == !d.outputChannelNames.empty());
    }
    CHECK_FALSE(backend.isRunning());
}

TEST_CASE("the JUCE backend refuses to start before a routing is selected", "[audio][juce]")
{
    juce::ScopedJuceInitialiser_GUI gui; // the device manager needs a message manager
    juce::AudioDeviceManager manager;
    JuceAudioDeviceBackend backend(manager);

    struct Null : RenderCallback
    {
        void renderBlock(float* const*, int, int) noexcept override {}
        void deviceLost() noexcept override {}
    } sink;

    CHECK_FALSE(backend.start(sink));
    CHECK_FALSE(backend.lastError().empty());
    CHECK_FALSE(backend.isRunning());
}

TEST_CASE("an invalid routing is not remembered by the JUCE backend", "[audio][juce]")
{
    juce::ScopedJuceInitialiser_GUI gui; // the device manager needs a message manager
    juce::AudioDeviceManager manager;
    JuceAudioDeviceBackend backend(manager);

    DeviceProfile gone;
    gone.backend = "ALSA";
    gone.name = "Unplugged";
    gone.available = false;
    RoutingRequest request;
    CHECK_FALSE(backend.select(gone, request).ok());

    struct Null : RenderCallback
    {
        void renderBlock(float* const*, int, int) noexcept override {}
        void deviceLost() noexcept override {}
    } sink;
    CHECK_FALSE(backend.start(sink));
}
