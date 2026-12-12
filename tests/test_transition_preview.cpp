#include <memory>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "AudioEngine.h"
#include "FakeAudioDeviceBackend.h"
#include "MemoryTrackSource.h"
#include "TransitionPreview.h"

using namespace reeltease;
using namespace reeltease::audio;

namespace
{
Track makeTrack(std::uint64_t id, double seconds, double pauseSeconds)
{
    Track t;
    t.id = TrackId{id};
    t.path = "/music/" + std::to_string(id) + ".wav";
    t.title = "t" + std::to_string(id);
    t.duration = Duration::fromSeconds(seconds);
    t.transition.pause = Duration::fromSeconds(pauseSeconds);
    return t;
}

TapeSide sideOf(std::initializer_list<Track> tracks)
{
    TapeSide s;
    s.tracks = tracks;
    return s;
}

float value(std::int64_t i, float scale) { return static_cast<float>(i + 1) * scale; }

std::unique_ptr<MemoryTrackSource> ramp(std::int64_t frames, double rate, float scale)
{
    std::vector<float> l(static_cast<std::size_t>(frames));
    for (std::int64_t i = 0; i < frames; ++i)
        l[static_cast<std::size_t>(i)] = value(i, scale);
    return std::make_unique<MemoryTrackSource>(l, l, rate);
}
} // namespace

TEST_CASE("a transition preview is the end of one track, the real pause, and the start of the next", "[audio][preview]")
{
    const auto side = sideOf({makeTrack(1, 120.0, 3.0), makeTrack(2, 90.0, 5.0), makeTrack(3, 60.0, 0.0)});
    const auto plan = planTransition(side, 0, Duration::fromSeconds(10.0), Duration::fromSeconds(8.0));
    REQUIRE(plan.has_value());
    CHECK(plan->fromTrack == 0);
    CHECK(plan->toTrack == 1);
    CHECK(plan->tail == Duration::fromSeconds(10.0));
    CHECK(plan->intro == Duration::fromSeconds(8.0));
    CHECK(plan->pause == Duration::fromSeconds(3.0)); // the pause configured after the first track
}

TEST_CASE("each transition uses the pause of the track it follows", "[audio][preview]")
{
    const auto side = sideOf({makeTrack(1, 120.0, 3.0), makeTrack(2, 90.0, 5.0), makeTrack(3, 60.0, 0.0)});
    CHECK(planTransition(side, 1, Duration::fromSeconds(10.0), Duration::fromSeconds(10.0))->pause == Duration::fromSeconds(5.0));
}

TEST_CASE("a preview never asks for more audio than a short track has", "[audio][preview]")
{
    const auto side = sideOf({makeTrack(1, 4.0, 2.0), makeTrack(2, 2.5, 1.0)});
    const auto plan = planTransition(side, 0, Duration::fromSeconds(10.0), Duration::fromSeconds(10.0));
    REQUIRE(plan.has_value());
    CHECK(plan->tail == Duration::fromSeconds(4.0));
    CHECK(plan->intro == Duration::fromSeconds(2.5));
}

TEST_CASE("only transitions between two tracks exist: first and last are valid, outside is not", "[audio][preview]")
{
    const auto side = sideOf({makeTrack(1, 60.0, 1.0), makeTrack(2, 60.0, 1.0), makeTrack(3, 60.0, 1.0), makeTrack(4, 60.0, 1.0)});
    const auto tail = Duration::fromSeconds(5.0);
    CHECK(transitionCount(side) == 3);
    CHECK(planTransition(side, 0, tail, tail).has_value());
    CHECK(planTransition(side, 2, tail, tail).has_value());
    CHECK_FALSE(planTransition(side, 3, tail, tail).has_value());
    CHECK_FALSE(planTransition(side, -1, tail, tail).has_value());
}

TEST_CASE("a side with fewer than two tracks has no transitions", "[audio][preview]")
{
    const auto tail = Duration::fromSeconds(5.0);
    CHECK(transitionCount(TapeSide{}) == 0);
    CHECK(transitionCount(sideOf({makeTrack(1, 60.0, 1.0)})) == 0);
    CHECK_FALSE(planTransition(sideOf({makeTrack(1, 60.0, 1.0)}), 0, tail, tail).has_value());
}

TEST_CASE("the navigator steps through transitions and stops at both ends", "[audio][preview][navigator]")
{
    TransitionNavigator nav(3);
    CHECK_FALSE(nav.current().has_value());
    CHECK(nav.next() == 0);
    CHECK(nav.next() == 1);
    CHECK(nav.next() == 2);
    CHECK_FALSE(nav.next().has_value()); // nothing after the last
    CHECK(nav.current() == 2);
    CHECK(nav.previous() == 1);
    CHECK(nav.previous() == 0);
    CHECK_FALSE(nav.previous().has_value()); // nothing before the first
    CHECK(nav.current() == 0);
}

TEST_CASE("the navigator starts from the last transition when going back first", "[audio][preview][navigator]")
{
    TransitionNavigator nav(4);
    CHECK(nav.previous() == 3);
}

TEST_CASE("a navigator over no transitions never moves", "[audio][preview][navigator]")
{
    TransitionNavigator nav(0);
    CHECK_FALSE(nav.next().has_value());
    CHECK_FALSE(nav.previous().has_value());
}

TEST_CASE("the preview timeline takes the tail from the real end of the file", "[audio][preview]")
{
    const auto side = sideOf({makeTrack(1, 100.0, 2.0), makeTrack(2, 100.0, 1.0)});
    const auto plan = *planTransition(side, 0, Duration::fromSeconds(1.0), Duration::fromSeconds(0.5));
    // The files are shorter than the metadata says: the tail is the end of the file, not of the metadata.
    const auto t = buildPreviewTimeline(plan, {48000 * 3, 48000.0}, {48000 * 2, 48000.0}, 48000.0);
    const auto& s = t.segments();
    REQUIRE(s.size() == 3);
    CHECK(s[0].kind == SegmentKind::Track);
    CHECK(s[0].length == 48000);
    CHECK(s[0].sourceStart == 48000 * 2);
    CHECK(s[1].kind == SegmentKind::Pause);
    CHECK(s[1].length == 96000); // the real 2 s pause
    CHECK(s[2].kind == SegmentKind::Track);
    CHECK(s[2].length == 24000);
    CHECK(s[2].sourceStart == 0);
}

TEST_CASE("the preview plays exactly that excerpt through the player", "[audio][preview][player]")
{
    const auto side = sideOf({makeTrack(1, 1.0, 0.001), makeTrack(2, 1.0, 0.0)}); // 48 samples of pause
    const auto plan = *planTransition(side, 0, Duration::fromSeconds(0.002), Duration::fromSeconds(0.001));
    std::vector<std::unique_ptr<TrackSource>> sources;
    sources.push_back(ramp(1000, 48000.0, 1e-4f));
    sources.push_back(ramp(1000, 48000.0, 1e-3f));
    const auto timeline = buildPreviewTimeline(plan, sources[0]->info(), sources[1]->info(), 48000.0);
    SidePlayer player(timeline, std::move(sources), ReaderMode::Manual);

    REQUIRE(timeline.totalSamples() == 96 + 48 + 48);
    std::vector<float> l(192), r(192);
    float* ptrs[2] = {l.data(), r.data()};
    player.fill();
    player.render(ptrs, 2, 192);
    for (int i = 0; i < 96; ++i)
        REQUIRE(l[static_cast<std::size_t>(i)] == value(1000 - 96 + i, 1e-4f)); // last 96 frames of track 1
    for (int i = 96; i < 144; ++i)
        REQUIRE(l[static_cast<std::size_t>(i)] == 0.0f);
    for (int i = 0; i < 48; ++i)
        REQUIRE(l[static_cast<std::size_t>(144 + i)] == value(i, 1e-3f)); // first 48 frames of track 2
    CHECK(player.finished());
}

TEST_CASE("the engine previews a transition without touching the side or the snapshot", "[audio][preview][engine]")
{
    auto snapshot = std::make_shared<PlaybackSnapshot>();
    snapshot->sideA = sideOf({makeTrack(1, 1.0, 0.001), makeTrack(2, 1.0, 0.0)});
    const auto before = snapshot->sideA;
    auto factory = std::make_shared<MemoryTrackSourceFactory>();
    factory->add(TrackId{1}, [] { return ramp(48000, 48000.0, 1e-6f); });
    factory->add(TrackId{2}, [] { return ramp(48000, 48000.0, 1e-6f); });

    FakeAudioDeviceBackend backend(48000.0, 2);
    AudioEngine engine(backend);
    engine.setSourceFactory(factory);
    REQUIRE(engine.prepare(snapshot) == EngineResult::Ok);
    REQUIRE(engine.startPreview(SideId::A, 0, Duration::fromSeconds(0.01), Duration::fromSeconds(0.01)) == EngineResult::Ok);
    CHECK(engine.transport().mode == TransportMode::Preview);
    CHECK(engine.transport().totalSamples == 480 + 48 + 480);

    std::vector<float> heard;
    for (int i = 0; i < 40 && engine.transport().state == EngineState::Playing; ++i)
    {
        const auto block = backend.driveBlock(64);
        heard.insert(heard.end(), block[0].begin(), block[0].end());
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK(engine.transport().state == EngineState::Finished);
    CHECK(heard[0] == value(48000 - 480, 1e-6f));
    CHECK(heard[480] == 0.0f);
    CHECK(heard[480 + 48] == value(0, 1e-6f));

    REQUIRE(engine.stop() == EngineResult::Ok);
    CHECK(snapshot->sideA.tracks.size() == before.tracks.size());
    CHECK(snapshot->sideA.tracks[0].id == before.tracks[0].id);
    CHECK(snapshot->sideA.tracks[1].id == before.tracks[1].id);

    // The real side still plays afterwards, from its own start.
    REQUIRE(engine.startSide(SideId::A) == EngineResult::Ok);
    CHECK(engine.transport().mode == TransportMode::Side);
    CHECK(engine.transport().positionSamples == 0);
    engine.stop();
}

TEST_CASE("a preview can be cancelled and another started at once", "[audio][preview][engine]")
{
    auto snapshot = std::make_shared<PlaybackSnapshot>();
    snapshot->sideA = sideOf({makeTrack(1, 5.0, 1.0), makeTrack(2, 5.0, 1.0), makeTrack(3, 5.0, 0.0)});
    auto factory = std::make_shared<MemoryTrackSourceFactory>();
    for (std::uint64_t id = 1; id <= 3; ++id)
        factory->add(TrackId{id}, [] { return ramp(48000 * 5, 48000.0, 1e-7f); });

    FakeAudioDeviceBackend backend(48000.0, 2);
    AudioEngine engine(backend);
    engine.setSourceFactory(factory);
    REQUIRE(engine.prepare(snapshot) == EngineResult::Ok);
    REQUIRE(engine.startPreview(SideId::A, 0, Duration::fromSeconds(2.0), Duration::fromSeconds(2.0)) == EngineResult::Ok);
    backend.driveBlock(1000);
    CHECK(engine.stop() == EngineResult::Ok); // cancelled halfway
    CHECK(engine.transport().state == EngineState::Ready);
    CHECK(engine.startPreview(SideId::A, 1, Duration::fromSeconds(2.0), Duration::fromSeconds(2.0)) == EngineResult::Ok);
    CHECK(engine.transport().previewTransition == 1);
    engine.stop();
}

TEST_CASE("the engine refuses a preview of a transition that does not exist", "[audio][preview][engine]")
{
    auto snapshot = std::make_shared<PlaybackSnapshot>();
    snapshot->sideA = sideOf({makeTrack(1, 5.0, 1.0)});
    auto factory = std::make_shared<MemoryTrackSourceFactory>();
    factory->add(TrackId{1}, [] { return ramp(48000, 48000.0, 1e-7f); });
    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    engine.setSourceFactory(factory);
    REQUIRE(engine.prepare(snapshot) == EngineResult::Ok);
    CHECK(engine.startPreview(SideId::A, 0, Duration::fromSeconds(1.0), Duration::fromSeconds(1.0)) == EngineResult::NoSuchTransition);
    CHECK(engine.transport().state == EngineState::Ready);
}

TEST_CASE("a preview fails up front when one of its two files cannot be read", "[audio][preview][engine]")
{
    auto snapshot = std::make_shared<PlaybackSnapshot>();
    snapshot->sideA = sideOf({makeTrack(1, 5.0, 1.0), makeTrack(2, 5.0, 0.0)});
    auto factory = std::make_shared<MemoryTrackSourceFactory>();
    factory->add(TrackId{1}, [] { return ramp(48000, 48000.0, 1e-7f); });
    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    engine.setSourceFactory(factory);
    REQUIRE(engine.prepare(snapshot) == EngineResult::Ok);
    CHECK(engine.startPreview(SideId::A, 0, Duration::fromSeconds(1.0), Duration::fromSeconds(1.0)) == EngineResult::PreflightFailed);
    REQUIRE(engine.preflightProblems().size() == 1);
    CHECK(engine.preflightProblems()[0].trackIndex == 1);
}
