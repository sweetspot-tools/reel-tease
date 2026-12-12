#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

#include "AudioDeviceBackend.h"
#include "PlaybackSnapshot.h"
#include "SidePlayer.h"
#include "TrackSource.h"

namespace reeltease::audio
{
enum class EngineState : std::uint8_t
{
    Idle,    // nothing prepared
    Ready,   // snapshot prepared, device closed
    Playing, // device open, callback running
    Finished, // the side played to its end; the device is still open until stop()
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
    BackendFailed,
    PreflightFailed // a file of the side cannot be played; see preflightProblems()
};

// Values the UI may read from any thread. Fields are individually atomic, not one atomic record.
struct TransportSnapshot
{
    EngineState state = EngineState::Idle;
    SideId side = SideId::A;
    std::int64_t positionSamples = 0;
    std::int64_t underruns = 0;  // blocks in which audio was missing
    std::int64_t readErrors = 0; // damaged or short reads
    bool trusted = true;         // false once anything was missing: the recording cannot be trusted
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

    // Without a factory the engine plays silence and only keeps the clock (used by device and state tests).
    void setSourceFactory(std::shared_ptr<TrackSourceFactory> factory) { sourceFactory = std::move(factory); }
    const std::vector<PreflightProblem>& preflightProblems() const noexcept { return problems; }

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
    std::shared_ptr<TrackSourceFactory> sourceFactory;
    std::vector<PreflightProblem> problems;
    std::unique_ptr<SidePlayer> player; // created before the device starts, destroyed after it has stopped
    std::atomic<EngineState> state{EngineState::Idle};
    std::atomic<SideId> side{SideId::A};
    std::atomic<std::int64_t> position{0};
    std::atomic<std::int64_t> underrunBlocks{0};
    std::atomic<std::int64_t> readErrorCount{0};
};
} // namespace reeltease::audio
