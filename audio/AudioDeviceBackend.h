#pragma once

namespace reeltease::audio
{
// Implemented by the engine; called by a backend from its audio thread.
class RenderCallback
{
public:
    virtual ~RenderCallback() = default;
    // Must fill every channel of `outputs` for `numSamples` frames. Called on the realtime thread.
    virtual void renderBlock(float* const* outputs, int numChannels, int numSamples) noexcept = 0;
    // The device vanished or failed while running. May be called from any thread.
    virtual void deviceLost() noexcept = 0;
};

// One output device. The engine never switches device on its own; the backend is chosen by the user and stays open for a whole side.
class AudioDeviceBackend
{
public:
    virtual ~AudioDeviceBackend() = default;
    // Opens the device and begins calling `callback`. Returns false if the device cannot be started.
    virtual bool start(RenderCallback& callback) = 0;
    // Stops the callbacks; once it returns, no more callbacks are running.
    virtual void stop() = 0;
    virtual bool isRunning() const noexcept = 0;
    virtual double sampleRate() const noexcept = 0;
    virtual int numOutputChannels() const noexcept = 0;
};
} // namespace reeltease::audio
