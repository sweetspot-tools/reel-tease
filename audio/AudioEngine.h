#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <memory>
#include <thread>
#include <vector>

#include "AudioDeviceBackend.h"
#include "MeterBridge.h"
#include "PlaybackSnapshot.h"
#include "SidePlayer.h"
#include "TrackSource.h"
#include "TransitionPreview.h"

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
    PreflightFailed, // a file of the side cannot be played; see preflightProblems()
    NoSuchTransition,
    WouldClip // a gain would push a sample past digital full scale; see preflightProblems()
};

enum class TransportMode : std::uint8_t
{
    Side,   // a whole side
    Preview // the excerpt around one transition
};

// Values the UI may read from any thread. Fields are individually atomic, not one atomic record.
struct TransportSnapshot
{
    EngineState state = EngineState::Idle;
    SideId side = SideId::A;
    TransportMode mode = TransportMode::Side;
    int previewTransition = -1;      // while previewing
    std::int64_t positionSamples = 0;
    std::int64_t totalSamples = 0;   // of what is playing; 0 when unknown
    std::int64_t clippedSamples = 0; // frames that went past full scale after the gain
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
    // Plays the end of track `transition`, its real pause and the start of the next one, apart from the side itself.
    EngineResult startPreview(SideId side, int transition, Duration tail, Duration intro);
    EngineResult stop();

    // Without a factory the engine plays silence and only keeps the clock (used by device and state tests).
    void setSourceFactory(std::shared_ptr<TrackSourceFactory> factory) { sourceFactory = std::move(factory); }
    // Peak of the untouched file in dBFS, if it was measured. Used to refuse a gain that would clip before anything plays.
    using PeakProvider = std::function<std::optional<double>(const Track&)>;
    void setPeakProvider(PeakProvider provider) { peakProvider = std::move(provider); }
    // Changes one track's gain while its side plays (smoothed). The track is found by id in the side being played.
    void setLiveGain(TrackId id, double gainDb);
    // Tape preparation while a side or preview plays: one track's settings (found by id) and how Original / Prepared are
    // levelled, and which of the two is heard. Safe while playing.
    void setPreparation(TrackId id, const PreparationSettings& settings, const LoudnessMatch& match);
    void selectAudition(AuditionPath path);
    PreparationReport preparationReport(TrackId id) const;
    const std::vector<PreflightProblem>& preflightProblems() const noexcept { return problems; }

    TransportSnapshot transport() const noexcept;
    // Peak, RMS and loudness of what is being played; reset at the start of every side or preview.
    MeterSnapshot meters() const noexcept { return meterBridge.snapshot(); }
    void resetMeters() noexcept { meterBridge.requestReset(); }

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

    EngineResult launch(SideId which, std::unique_ptr<SidePlayer> next, TransportMode m, int previewIndex);
    bool onControlThread() const noexcept { return std::this_thread::get_id() == controlThread; }

    AudioDeviceBackend& backend;
    Callback callback{*this};
    const std::thread::id controlThread;
    std::shared_ptr<const PlaybackSnapshot> snapshot;
    std::shared_ptr<TrackSourceFactory> sourceFactory;
    PeakProvider peakProvider;
    SideId playingSide = SideId::A;
    std::vector<PreflightProblem> problems;
    bool predictClipping(const TapeSide& side, int firstIndexInSide);
    std::atomic<std::int64_t> clippedCount{0};
    std::unique_ptr<SidePlayer> player; // created before the device starts, destroyed after it has stopped
    std::atomic<EngineState> state{EngineState::Idle};
    std::atomic<SideId> side{SideId::A};
    std::atomic<std::int64_t> position{0};
    std::atomic<TransportMode> mode{TransportMode::Side};
    std::atomic<int> previewIndex{-1};
    std::atomic<std::int64_t> total{0};
    MeterBridge meterBridge;
    std::atomic<std::int64_t> underrunBlocks{0};
    std::atomic<std::int64_t> readErrorCount{0};
};
} // namespace reeltease::audio
