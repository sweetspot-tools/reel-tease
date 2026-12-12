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
    auto current = state.load();
    if (current == EngineState::Playing || current == EngineState::Stopping)
        return EngineResult::InvalidState;
    if (current == EngineState::Finished)
        stop(); // a side that played to its end still has the device open

    if (backend.isRunning())
        backend.stop(); // leaving the error state: make sure a half-dead device is closed
    player.reset();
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

    problems.clear();
    std::unique_ptr<SidePlayer> next;
    if (sourceFactory)
    {
        auto preflight = preflightSide(snapshot->side(which), *sourceFactory);
        if (!preflight.ok())
        {
            problems = std::move(preflight.problems);
            return EngineResult::PreflightFailed;
        }
        const auto rate = backend.sampleRate() > 0.0 ? backend.sampleRate() : 48000.0;
        next = std::make_unique<SidePlayer>(snapshot->side(which), std::move(preflight.sources), rate, ReaderMode::Threaded);
    }
    return launch(which, std::move(next), TransportMode::Side, -1);
}

EngineResult AudioEngine::startPreview(SideId which, int transition, Duration tail, Duration intro)
{
    if (!onControlThread())
        return EngineResult::WrongThread;
    if (state.load() != EngineState::Ready || !snapshot || !sourceFactory)
        return EngineResult::InvalidState;

    const auto plan = planTransition(snapshot->side(which), transition, tail, intro);
    if (!plan)
        return EngineResult::NoSuchTransition;

    // Only the two files of the transition are opened; the side itself is left alone.
    TapeSide pair;
    pair.tracks = {snapshot->side(which).tracks[static_cast<std::size_t>(plan->fromTrack)],
                   snapshot->side(which).tracks[static_cast<std::size_t>(plan->toTrack)]};
    problems.clear();
    auto preflight = preflightSide(pair, *sourceFactory);
    if (!preflight.ok())
    {
        for (auto& p : preflight.problems)
            p.trackIndex += plan->fromTrack; // report the position in the real side
        problems = std::move(preflight.problems);
        return EngineResult::PreflightFailed;
    }

    const auto rate = backend.sampleRate() > 0.0 ? backend.sampleRate() : 48000.0;
    auto timeline = buildPreviewTimeline(*plan, preflight.sources[0]->info(), preflight.sources[1]->info(), rate);
    auto next = std::make_unique<SidePlayer>(std::move(timeline), std::move(preflight.sources), ReaderMode::Threaded);
    return launch(which, std::move(next), TransportMode::Preview, transition);
}

EngineResult AudioEngine::launch(SideId which, std::unique_ptr<SidePlayer> next, TransportMode m, int previewTransition)
{
    player = std::move(next); // the device is closed here: nothing can be using the old player
    if (player)
        player->prime(std::chrono::milliseconds(2000));

    meterBridge.prepare(backend.sampleRate() > 0.0 ? backend.sampleRate() : 48000.0);
    side.store(which);
    mode.store(m);
    previewIndex.store(previewTransition);
    total.store(player ? player->timeline().totalSamples() : 0);
    position.store(0);
    underrunBlocks.store(0);
    readErrorCount.store(0);
    // Publish Playing before the device can call us, so the first block already counts.
    state.store(EngineState::Playing);
    if (!backend.start(callback))
    {
        state.store(EngineState::Ready);
        player.reset();
        return EngineResult::BackendFailed;
    }
    return EngineResult::Ok;
}

EngineResult AudioEngine::stop()
{
    if (!onControlThread())
        return EngineResult::WrongThread;

    auto expected = EngineState::Playing;
    bool running = state.compare_exchange_strong(expected, EngineState::Stopping);
    if (!running)
    {
        expected = EngineState::Finished;
        running = state.compare_exchange_strong(expected, EngineState::Stopping);
    }
    if (running)
    {
        backend.stop();
        player.reset(); // the device is quiet now: no callback can touch it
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
    t.mode = mode.load();
    t.previewTransition = previewIndex.load();
    t.positionSamples = position.load();
    t.totalSamples = total.load();
    t.underruns = underrunBlocks.load();
    t.readErrors = readErrorCount.load();
    t.trusted = t.underruns == 0 && t.readErrors == 0;
    return t;
}

void AudioEngine::Callback::renderBlock(float* const* outputs, int numChannels, int numSamples) noexcept
{
    for (int c = 0; c < numChannels; ++c)
        std::fill(outputs[c], outputs[c] + numSamples, 0.0f);

    if (engine.state.load(std::memory_order_acquire) != EngineState::Playing)
        return;

    if (auto* p = engine.player.get())
    {
        p->render(outputs, numChannels, numSamples);
        if (numChannels >= 2)
            engine.meterBridge.process(outputs[0], outputs[1], numSamples);
        engine.position.store(p->position(), std::memory_order_release);
        engine.underrunBlocks.store(p->underrunBlocks(), std::memory_order_relaxed);
        engine.readErrorCount.store(p->readErrors(), std::memory_order_relaxed);
        if (p->finished())
        {
            auto playing = EngineState::Playing;
            engine.state.compare_exchange_strong(playing, EngineState::Finished);
        }
    }
    else
    {
        engine.position.fetch_add(numSamples, std::memory_order_acq_rel); // no source: silence, clock only
    }
}

void AudioEngine::Callback::deviceLost() noexcept
{
    auto expected = EngineState::Playing;
    engine.state.compare_exchange_strong(expected, EngineState::Error);
}
} // namespace reeltease::audio
