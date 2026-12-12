#include "AudioEngine.h"

#include <algorithm>

namespace reeltease::audio
{
AudioEngine::AudioEngine(AudioDeviceBackend& b) : backend(b), controlThread(std::this_thread::get_id()) {}

AudioEngine::~AudioEngine()
{
    // The backend holds a pointer to our callback: it must be quiet before we go away.
    if (backend.isRunning())
        backend.stop();
}

EngineResult AudioEngine::prepare(std::shared_ptr<const PlaybackSnapshot> next)
{
    if (!onControlThread())
        return EngineResult::WrongThread;
    if (!next)
        return EngineResult::NoSnapshot;
    const auto current = state.load();
    if (current == EngineState::Playing || current == EngineState::Stopping)
        return EngineResult::InvalidState;

    if (backend.isRunning())
        backend.stop(); // leaving the error state: make sure a half-dead device is closed
    snapshot = std::move(next);
    state.store(EngineState::Ready);
    return EngineResult::Ok;
}

EngineResult AudioEngine::startSide(SideId which)
{
    if (!onControlThread())
        return EngineResult::WrongThread;
    if (state.load() != EngineState::Ready || !snapshot)
        return EngineResult::InvalidState;
    if (snapshot->side(which).tracks.empty())
        return EngineResult::EmptySide;

    side.store(which);
    position.store(0);
    // Publish Playing before the device can call us, so the first block already counts.
    state.store(EngineState::Playing);
    if (!backend.start(callback))
    {
        state.store(EngineState::Ready);
        return EngineResult::BackendFailed;
    }
    return EngineResult::Ok;
}

EngineResult AudioEngine::stop()
{
    if (!onControlThread())
        return EngineResult::WrongThread;

    auto expected = EngineState::Playing;
    if (state.compare_exchange_strong(expected, EngineState::Stopping))
    {
        backend.stop();
        auto stopping = EngineState::Stopping;
        state.compare_exchange_strong(stopping, EngineState::Ready);
    }
    else if (state.load() == EngineState::Error && backend.isRunning())
    {
        backend.stop();
    }
    return EngineResult::Ok;
}

TransportSnapshot AudioEngine::transport() const noexcept
{
    TransportSnapshot t;
    t.state = state.load();
    t.side = side.load();
    t.positionSamples = position.load();
    return t;
}

void AudioEngine::Callback::renderBlock(float* const* outputs, int numChannels, int numSamples) noexcept
{
    // Task 3 renders the side here; for now the engine writes silence and keeps the clock.
    for (int c = 0; c < numChannels; ++c)
        std::fill(outputs[c], outputs[c] + numSamples, 0.0f);

    if (engine.state.load(std::memory_order_acquire) == EngineState::Playing)
        engine.position.fetch_add(numSamples, std::memory_order_acq_rel);
}

void AudioEngine::Callback::deviceLost() noexcept
{
    auto expected = EngineState::Playing;
    engine.state.compare_exchange_strong(expected, EngineState::Error);
}
} // namespace reeltease::audio
