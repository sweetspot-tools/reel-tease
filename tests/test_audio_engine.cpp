#include <atomic>
#include <memory>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "AudioEngine.h"
#include "FakeAudioDeviceBackend.h"

using namespace reeltease;
using namespace reeltease::audio;

namespace
{
Track makeTrack(std::uint64_t id, double seconds)
{
    Track t;
    t.id = TrackId{id};
    t.path = "/music/" + std::to_string(id) + ".wav";
    t.title = "t" + std::to_string(id);
    t.duration = Duration::fromSeconds(seconds);
    return t;
}

std::shared_ptr<const PlaybackSnapshot> makeSnapshot()
{
    auto snapshot = std::make_shared<PlaybackSnapshot>();
    snapshot->sideA.tracks = {makeTrack(1, 30.0), makeTrack(2, 20.0)};
    snapshot->sideB.tracks = {makeTrack(3, 10.0)};
    return snapshot;
}
} // namespace

TEST_CASE("audio engine starts idle and moves to ready once a snapshot is prepared", "[audio][engine]")
{
    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    CHECK(engine.transport().state == EngineState::Idle);
    CHECK(engine.prepare(makeSnapshot()) == EngineResult::Ok);
    CHECK(engine.transport().state == EngineState::Ready);
}

TEST_CASE("audio engine refuses an empty snapshot and playing before prepare", "[audio][engine]")
{
    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    CHECK(engine.prepare(nullptr) == EngineResult::NoSnapshot);
    CHECK(engine.startSide(SideId::A) == EngineResult::InvalidState);
    CHECK(engine.transport().state == EngineState::Idle);
    CHECK_FALSE(backend.isRunning());
}

TEST_CASE("audio engine refuses to play a side with no tracks", "[audio][engine]")
{
    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    auto snapshot = std::make_shared<PlaybackSnapshot>();
    snapshot->sideA.tracks = {makeTrack(1, 5.0)};
    REQUIRE(engine.prepare(snapshot) == EngineResult::Ok);
    CHECK(engine.startSide(SideId::B) == EngineResult::EmptySide);
    CHECK(engine.transport().state == EngineState::Ready);
    CHECK_FALSE(backend.isRunning());
}

TEST_CASE("starting a side opens the device and the callback advances the position", "[audio][engine]")
{
    FakeAudioDeviceBackend backend(48000.0, 2);
    AudioEngine engine(backend);
    REQUIRE(engine.prepare(makeSnapshot()) == EngineResult::Ok);
    REQUIRE(engine.startSide(SideId::A) == EngineResult::Ok);

    CHECK(backend.isRunning());
    auto t = engine.transport();
    CHECK(t.state == EngineState::Playing);
    CHECK(t.side == SideId::A);
    CHECK(t.positionSamples == 0);

    const auto out = backend.driveBlock(512);
    REQUIRE(out.size() == 2);
    CHECK(engine.transport().positionSamples == 512);
    backend.driveBlock(256);
    CHECK(engine.transport().positionSamples == 768);
}

TEST_CASE("the callback overwrites the whole output buffer", "[audio][engine]")
{
    FakeAudioDeviceBackend backend(44100.0, 2);
    AudioEngine engine(backend);
    REQUIRE(engine.prepare(makeSnapshot()) == EngineResult::Ok);
    REQUIRE(engine.startSide(SideId::B) == EngineResult::Ok);
    backend.fillOutputWith(0.75f); // stale data the engine must not leave behind
    const auto out = backend.driveBlock(64);
    for (const auto& channel : out)
        for (float sample : channel)
            CHECK(sample == 0.0f);
}

TEST_CASE("starting twice is refused and does not disturb the running side", "[audio][engine]")
{
    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    REQUIRE(engine.prepare(makeSnapshot()) == EngineResult::Ok);
    REQUIRE(engine.startSide(SideId::A) == EngineResult::Ok);
    backend.driveBlock(100);
    CHECK(engine.startSide(SideId::B) == EngineResult::InvalidState);
    CHECK(engine.transport().side == SideId::A);
    CHECK(engine.transport().positionSamples == 100);
}

TEST_CASE("a new snapshot cannot replace the one being played", "[audio][engine]")
{
    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    REQUIRE(engine.prepare(makeSnapshot()) == EngineResult::Ok);
    REQUIRE(engine.startSide(SideId::A) == EngineResult::Ok);
    CHECK(engine.prepare(makeSnapshot()) == EngineResult::InvalidState);
    CHECK(engine.transport().state == EngineState::Playing);
}

TEST_CASE("stop passes through stopping, closes the device and keeps the position", "[audio][engine]")
{
    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    REQUIRE(engine.prepare(makeSnapshot()) == EngineResult::Ok);
    REQUIRE(engine.startSide(SideId::A) == EngineResult::Ok);
    backend.driveBlock(480);

    EngineState seenWhileClosing = EngineState::Idle;
    backend.onStop([&] { seenWhileClosing = engine.transport().state; });
    CHECK(engine.stop() == EngineResult::Ok);

    CHECK(seenWhileClosing == EngineState::Stopping);
    CHECK_FALSE(backend.isRunning());
    CHECK(engine.transport().state == EngineState::Ready);
    CHECK(engine.transport().positionSamples == 480);
}

TEST_CASE("stop when nothing is playing is harmless", "[audio][engine]")
{
    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    CHECK(engine.stop() == EngineResult::Ok);
    CHECK(engine.transport().state == EngineState::Idle);
    REQUIRE(engine.prepare(makeSnapshot()) == EngineResult::Ok);
    CHECK(engine.stop() == EngineResult::Ok);
    CHECK(engine.transport().state == EngineState::Ready);
}

TEST_CASE("a side can be started again after a stop and restarts from zero", "[audio][engine]")
{
    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    REQUIRE(engine.prepare(makeSnapshot()) == EngineResult::Ok);
    REQUIRE(engine.startSide(SideId::A) == EngineResult::Ok);
    backend.driveBlock(1000);
    REQUIRE(engine.stop() == EngineResult::Ok);
    REQUIRE(engine.startSide(SideId::B) == EngineResult::Ok);
    CHECK(engine.transport().side == SideId::B);
    CHECK(engine.transport().positionSamples == 0);
}

TEST_CASE("blocks driven after stop do nothing", "[audio][engine]")
{
    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    REQUIRE(engine.prepare(makeSnapshot()) == EngineResult::Ok);
    REQUIRE(engine.startSide(SideId::A) == EngineResult::Ok);
    backend.driveBlock(100);
    REQUIRE(engine.stop() == EngineResult::Ok);
    CHECK(backend.driveBlock(100).empty());
    CHECK(engine.transport().positionSamples == 100);
}

TEST_CASE("a backend that fails to start leaves the engine ready", "[audio][engine]")
{
    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    REQUIRE(engine.prepare(makeSnapshot()) == EngineResult::Ok);
    backend.failNextStart();
    CHECK(engine.startSide(SideId::A) == EngineResult::BackendFailed);
    CHECK(engine.transport().state == EngineState::Ready);
    CHECK(engine.startSide(SideId::A) == EngineResult::Ok);
}

TEST_CASE("device loss during playback moves to error and keeps the position", "[audio][engine]")
{
    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    REQUIRE(engine.prepare(makeSnapshot()) == EngineResult::Ok);
    REQUIRE(engine.startSide(SideId::A) == EngineResult::Ok);
    backend.driveBlock(700);
    backend.simulateDeviceLoss();

    CHECK(engine.transport().state == EngineState::Error);
    CHECK(engine.transport().positionSamples == 700);
    CHECK(engine.startSide(SideId::A) == EngineResult::InvalidState);
    CHECK(engine.stop() == EngineResult::Ok);
    CHECK(engine.transport().state == EngineState::Error);
    // Preparing again is the explicit way out of the error state.
    CHECK(engine.prepare(makeSnapshot()) == EngineResult::Ok);
    CHECK(engine.transport().state == EngineState::Ready);
}

TEST_CASE("control calls from another thread are refused", "[audio][engine][threads]")
{
    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    EngineResult prepared{}, started{}, stopped{};
    std::thread other([&] {
        prepared = engine.prepare(makeSnapshot());
        started = engine.startSide(SideId::A);
        stopped = engine.stop();
    });
    other.join();
    CHECK(prepared == EngineResult::WrongThread);
    CHECK(started == EngineResult::WrongThread);
    CHECK(stopped == EngineResult::WrongThread);
    CHECK(engine.transport().state == EngineState::Idle);
}

TEST_CASE("the callback runs on its own thread while the transport is readable everywhere", "[audio][engine][threads]")
{
    FakeAudioDeviceBackend backend(48000.0, 2);
    AudioEngine engine(backend);
    REQUIRE(engine.prepare(makeSnapshot()) == EngineResult::Ok);
    REQUIRE(engine.startSide(SideId::A) == EngineResult::Ok);

    std::atomic<bool> done{false};
    std::thread audio([&] {
        for (int i = 0; i < 200; ++i)
            backend.driveBlock(128);
        done = true;
    });

    std::int64_t last = 0;
    bool monotonic = true;
    while (!done)
    {
        const auto position = engine.transport().positionSamples;
        monotonic = monotonic && position >= last;
        last = position;
    }
    audio.join();

    CHECK(monotonic);
    CHECK(engine.transport().positionSamples == 200 * 128);
    CHECK(backend.lastCallbackThread() != std::this_thread::get_id());
}
