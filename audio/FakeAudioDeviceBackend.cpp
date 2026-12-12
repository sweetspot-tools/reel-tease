#include "FakeAudioDeviceBackend.h"

namespace reeltease::audio
{
FakeAudioDeviceBackend::FakeAudioDeviceBackend(double sampleRate, int numChannels) : rate(sampleRate), channels(numChannels) {}

bool FakeAudioDeviceBackend::start(RenderCallback& cb)
{
    if (failStart)
    {
        failStart = false;
        return false;
    }
    callback = &cb;
    return true;
}

void FakeAudioDeviceBackend::stop()
{
    if (stopHook)
        stopHook();
    callback = nullptr;
}

std::vector<std::vector<float>> FakeAudioDeviceBackend::driveBlock(int numSamples)
{
    if (!callback)
        return {};

    std::vector<std::vector<float>> buffers(static_cast<std::size_t>(channels),
                                            std::vector<float>(static_cast<std::size_t>(numSamples), prefill));
    std::vector<float*> pointers;
    for (auto& b : buffers)
        pointers.push_back(b.data());

    callbackThread = std::this_thread::get_id();
    callback->renderBlock(pointers.data(), channels, numSamples);
    return buffers;
}

void FakeAudioDeviceBackend::simulateDeviceLoss()
{
    if (!callback)
        return;
    auto* cb = callback;
    callback = nullptr; // the device is gone: nothing runs any more
    cb->deviceLost();
}
} // namespace reeltease::audio
