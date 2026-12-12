#pragma once

#include <functional>
#include <thread>
#include <vector>

#include "AudioDeviceBackend.h"

namespace reeltease::audio
{
// Deterministic stand-in for a sound card: the test decides when each block is rendered.
class FakeAudioDeviceBackend final : public AudioDeviceBackend
{
public:
    explicit FakeAudioDeviceBackend(double sampleRate = 48000.0, int numChannels = 2);

    bool start(RenderCallback& callback) override;
    void stop() override;
    bool isRunning() const noexcept override { return callback != nullptr; }
    double sampleRate() const noexcept override { return rate; }
    int numOutputChannels() const noexcept override { return channels; }

    // Renders one block through the callback on the calling thread. Empty when the device is not running.
    std::vector<std::vector<float>> driveBlock(int numSamples);
    // Value written into the buffers before each block, to prove the engine overwrites them.
    void fillOutputWith(float value) { prefill = value; }

    void failNextStart() { failStart = true; }
    void simulateDeviceLoss();
    void onStop(std::function<void()> hook) { stopHook = std::move(hook); }
    std::thread::id lastCallbackThread() const { return callbackThread; }

private:
    double rate;
    int channels;
    RenderCallback* callback = nullptr;
    bool failStart = false;
    float prefill = 1.0f;
    std::function<void()> stopHook;
    std::thread::id callbackThread;
};
} // namespace reeltease::audio
