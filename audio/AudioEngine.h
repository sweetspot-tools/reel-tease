#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>

#include "AudioDeviceBackend.h"
#include "PlaybackSnapshot.h"

namespace reeltease::audio
{
enum class EngineState : std::uint8_t
{
    Idle,    // nothing prepared
    Ready,   // snapshot prepared, device closed
    Playing, // device open, callback running
    Stopping,
    Error // device lost; prepare() again to recover
};

enum class EngineResult
{
    Ok,
    WrongThread,
    InvalidState,
    NoSnapshot,
    EmptySide,
    BackendFailed
};

// Values the UI may read from any thread. Fields are individually atomic, not one atomic record.
struct TransportSnapshot
{
    EngineState state = EngineState::Idle;
    SideId side = SideId::A;
    std::int64_t positionSamples = 0;
};

// Control methods belong to the thread that created the engine; the callback only touches atomics.
class AudioEngine
{
public:
    explicit AudioEngine(AudioDeviceBackend& backend);
    ~AudioEngine();
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    EngineResult prepare(std::shared_ptr<const PlaybackSnapshot> snapshot);
    EngineResult startSide(SideId side);
    EngineResult stop();

    TransportSnapshot transport() const noexcept;

private:
    class Callback final : public RenderCallback
    {
    public:
        explicit Callback(AudioEngine& e) : engine(e) {}
        void renderBlock(float* const* outputs, int numChannels, int numSamples) noexcept override;
        void deviceLost() noexcept override;

    private:
        AudioEngine& engine;
    };

    bool onControlThread() const noexcept { return std::this_thread::get_id() == controlThread; }

    AudioDeviceBackend& backend;
    Callback callback{*this};
    const std::thread::id controlThread;
    std::shared_ptr<const PlaybackSnapshot> snapshot;
    std::atomic<EngineState> state{EngineState::Idle};
    std::atomic<SideId> side{SideId::A};
    std::atomic<std::int64_t> position{0};
};
} // namespace reeltease::audio
