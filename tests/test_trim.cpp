#include <cmath>
#include <limits>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ProjectController.h"
#include "TrimModel.h"
#include "TrimAnalyzer.h"
#include "TrackMeasurement.h"
#include "MemoryTrackSource.h"

using namespace reeltease;
using Catch::Approx;

namespace
{
CassetteProject project()
{
    CassetteProject p;
    const auto add = [&](std::vector<Track>& list, const char* title) {
        Track t;
        t.id = p.allocateTrackId();
        t.title = title;
        t.duration = Duration::fromSeconds(60);
        list.push_back(t);
        return t.id;
    };
    add(p.sideA.tracks, "a1");
    add(p.sideA.tracks, "a2");
    add(p.sideB.tracks, "b1");
    add(p.unplaced, "u1");
    return p;
}

const Track& find(const CassetteProject& p, std::uint64_t id) { return *p.findTrack(TrackId{id}); }
} // namespace

TEST_CASE("every track starts linked at 0 dB", "[trim][model]")
{
    const auto p = project();
    for (std::uint64_t id = 1; id <= 4; ++id)
    {
        CHECK(find(p, id).gainDb == 0.0);
        CHECK(find(p, id).trimLinked);
    }
}

TEST_CASE("changing a linked track moves the whole linked group, wherever its tracks are", "[trim][model]")
{
    auto p = project();
    REQUIRE(setTrackGain(p, TrackId{1}, 3.5));
    for (std::uint64_t id = 1; id <= 4; ++id)
        CHECK(find(p, id).gainDb == 3.5); // both sides and the unplaced list
}

TEST_CASE("a detached track keeps its gain and no longer follows the group", "[trim][model]")
{
    auto p = project();
    REQUIRE(setTrackGain(p, TrackId{1}, 2.0));
    REQUIRE(detachTrack(p, TrackId{2}));
    CHECK(find(p, 2).gainDb == 2.0); // retained on detaching
    CHECK_FALSE(find(p, 2).trimLinked);

    REQUIRE(setTrackGain(p, TrackId{1}, -4.0));
    CHECK(find(p, 1).gainDb == -4.0);
    CHECK(find(p, 3).gainDb == -4.0);
    CHECK(find(p, 2).gainDb == 2.0); // untouched

    REQUIRE(setTrackGain(p, TrackId{2}, 6.0)); // moving the detached one moves only it
    CHECK(find(p, 2).gainDb == 6.0);
    CHECK(find(p, 1).gainDb == -4.0);
}

TEST_CASE("reconnecting a track makes it follow the group's gain again", "[trim][model]")
{
    auto p = project();
    REQUIRE(detachTrack(p, TrackId{2}));
    REQUIRE(setTrackGain(p, TrackId{2}, 5.0));
    REQUIRE(setTrackGain(p, TrackId{1}, 1.5)); // the group moves on
    REQUIRE(attachTrack(p, TrackId{2}));
    CHECK(find(p, 2).trimLinked);
    CHECK(find(p, 2).gainDb == 1.5); // the group's gain, so linked tracks always share one value
}

TEST_CASE("the only linked track keeps its own gain when it reconnects", "[trim][model]")
{
    auto p = project();
    for (std::uint64_t id = 1; id <= 4; ++id)
        REQUIRE(detachTrack(p, TrackId{id}));
    REQUIRE(setTrackGain(p, TrackId{3}, -2.5));
    REQUIRE(attachTrack(p, TrackId{3}));
    CHECK(find(p, 3).gainDb == -2.5);
    REQUIRE(setTrackGain(p, TrackId{3}, -1.0));
    CHECK(find(p, 1).gainDb == 0.0); // others stay detached
}

TEST_CASE("no-op and invalid trim changes report false", "[trim][model]")
{
    auto p = project();
    CHECK_FALSE(setTrackGain(p, TrackId{1}, 0.0));
    CHECK_FALSE(setTrackGain(p, TrackId{99}, 1.0));
    CHECK_FALSE(setTrackGain(p, TrackId{1}, std::numeric_limits<double>::quiet_NaN()));
    CHECK_FALSE(setTrackGain(p, TrackId{1}, std::numeric_limits<double>::infinity()));
    CHECK_FALSE(attachTrack(p, TrackId{1})); // already linked
    CHECK_FALSE(detachTrack(p, TrackId{99}));
    REQUIRE(detachTrack(p, TrackId{1}));
    CHECK_FALSE(detachTrack(p, TrackId{1})); // already detached
}

TEST_CASE("gain is limited to a sane range", "[trim][model]")
{
    auto p = project();
    REQUIRE(setTrackGain(p, TrackId{1}, 100.0));
    CHECK(find(p, 1).gainDb == kMaxGainDb);
    REQUIRE(setTrackGain(p, TrackId{1}, -100.0));
    CHECK(find(p, 1).gainDb == kMinGainDb);
}

TEST_CASE("applying a proposal sets several tracks at once", "[trim][model]")
{
    auto p = project();
    const bool changed = applyTrimChanges(p, {{TrackId{1}, -3.0, true}, {TrackId{2}, -3.0, true}, {TrackId{3}, 1.2, false}, {TrackId{99}, 5.0, true}});
    CHECK(changed);
    CHECK(find(p, 1).gainDb == -3.0);
    CHECK(find(p, 2).gainDb == -3.0);
    CHECK(find(p, 3).gainDb == 1.2);
    CHECK_FALSE(find(p, 3).trimLinked);
    CHECK(find(p, 4).gainDb == 0.0);
    CHECK_FALSE(applyTrimChanges(p, {{TrackId{1}, -3.0, true}})); // nothing new
}

TEST_CASE("the controller makes every trim edit one undo step and ignores no-ops", "[trim][controller]")
{
    ProjectController c(project());
    int notified = 0;
    c.addListener([&] { ++notified; });

    CHECK(c.setTrackGain(TrackId{1}, 2.0));
    CHECK(c.project().sideA.tracks[1].gainDb == 2.0);
    CHECK_FALSE(c.setTrackGain(TrackId{1}, 2.0));
    CHECK(notified == 1);

    CHECK(c.detachTrim(TrackId{2}));
    CHECK(c.attachTrim(TrackId{2}));
    CHECK(c.undo());
    CHECK_FALSE(c.project().sideA.tracks[1].trimLinked);
    CHECK(c.undo());
    CHECK(c.project().sideA.tracks[1].trimLinked);
    CHECK(c.undo());
    CHECK(c.project().sideA.tracks[0].gainDb == 0.0);
    CHECK_FALSE(c.canUndo());
}

TEST_CASE("a track added while the group has a gain does not silently inherit it", "[trim][controller]")
{
    ProjectController c(project());
    Track t;
    t.title = "new";
    t.duration = Duration::fromSeconds(10);

    const auto first = c.addTrack(t); // group at 0 dB: joins it
    CHECK(c.project().findTrack(first)->trimLinked);

    REQUIRE(c.setTrackGain(TrackId{1}, 4.0));
    const auto second = c.addTrack(t); // group at +4: a new, unmeasured file is not boosted behind the user's back
    CHECK_FALSE(c.project().findTrack(second)->trimLinked);
    CHECK(c.project().findTrack(second)->gainDb == 0.0);
}

// ---------------------------------------------------------------- proposals

namespace
{
TrackMeasurement meas(std::uint64_t id, double peakDb, double rmsDb, double lufs)
{
    TrackMeasurement m;
    m.id = TrackId{id};
    m.samplePeakDb = peakDb;
    m.rmsDb = rmsDb;
    m.lufs = lufs;
    return m;
}

const TrackProposal& of(const TrimProposal& p, std::uint64_t id)
{
    for (const auto& t : p.tracks)
        if (t.id.value == id)
            return t;
    FAIL("no proposal for the track");
    return p.tracks.front();
}
} // namespace

TEST_CASE("linked tracks get one shared gain, set by the loudest, so their balance is kept", "[trim][analyzer]")
{
    const std::vector<TrimInput> in = {{meas(1, -6.0, -20.0, -16.0), 0.0, true},
                                       {meas(2, -3.0, -17.0, -13.0), 0.0, true},
                                       {meas(3, -9.0, -24.0, -20.0), 0.0, true}};
    const auto p = analyzeTrim({TargetKind::Lufs, -16.0}, in);
    // The loudest track (-13) must land on -16: 3 dB down for everyone.
    for (std::uint64_t id = 1; id <= 3; ++id)
    {
        CHECK(of(p, id).gainDb == Approx(-3.0));
        CHECK(of(p, id).linked);
    }
    CHECK(p.linkedGainDb == Approx(-3.0));
    CHECK_FALSE(p.anyLimited);
}

TEST_CASE("detached tracks are each brought to the target on their own", "[trim][analyzer]")
{
    const std::vector<TrimInput> in = {{meas(1, -12.0, -24.0, -20.0), 0.0, false},
                                       {meas(2, -6.0, -20.0, -17.0), 0.0, false}};
    const auto p = analyzeTrim({TargetKind::Lufs, -16.0}, in);
    CHECK(of(p, 1).gainDb == Approx(4.0));
    CHECK(of(p, 2).gainDb == Approx(1.0));
    CHECK_FALSE(of(p, 1).linked);
}

TEST_CASE("peak and RMS targets use the matching reading", "[trim][analyzer]")
{
    const std::vector<TrimInput> in = {{meas(1, -6.0, -20.0, -16.0), 0.0, false}};
    CHECK(of(analyzeTrim({TargetKind::SamplePeak, -1.0}, in), 1).gainDb == Approx(5.0));
    CHECK(of(analyzeTrim({TargetKind::Rms, -18.0}, in), 1).gainDb == Approx(2.0));
}

TEST_CASE("a gain that would clip is cut back to the safe value and says why", "[trim][analyzer]")
{
    // Quiet on average but with a high peak: reaching -10 LUFS would need +6 dB, the peak allows only +2.5.
    const std::vector<TrimInput> in = {{meas(1, -2.5, -20.0, -16.0), 0.0, false}};
    const auto p = analyzeTrim({TargetKind::Lufs, -10.0}, in);
    CHECK(of(p, 1).gainDb == Approx(2.5).margin(0.1));
    CHECK(of(p, 1).predictedPeakDb <= 0.0);
    CHECK(of(p, 1).limited);
    CHECK(of(p, 1).note.find("clip") != std::string::npos);
    CHECK(p.anyLimited);
}

TEST_CASE("one linked track that would clip limits the whole linked group", "[trim][analyzer]")
{
    const std::vector<TrimInput> in = {{meas(1, -1.0, -20.0, -17.0), 0.0, true},
                                       {meas(2, -12.0, -24.0, -21.0), 0.0, true}};
    const auto p = analyzeTrim({TargetKind::Lufs, -14.0}, in);
    // Wanted +3 (the loudest is -17); track 1's peak allows +1.
    CHECK(of(p, 1).gainDb == Approx(1.0).margin(0.1));
    CHECK(of(p, 2).gainDb == Approx(of(p, 1).gainDb)); // still one shared value
    CHECK(of(p, 1).limited);
    CHECK(of(p, 2).limited);
}

TEST_CASE("a proposal never rounds up into clipping", "[trim][analyzer]")
{
    const std::vector<TrimInput> in = {{meas(1, -0.04, -20.0, -16.0), 0.0, false}};
    const auto p = analyzeTrim({TargetKind::Lufs, -5.0}, in);
    CHECK(of(p, 1).predictedPeakDb <= 0.0);
    CHECK(of(p, 1).gainDb < 0.05);
}

TEST_CASE("silent or unmeasured tracks are left alone with a reason", "[trim][analyzer]")
{
    const auto ninf = -std::numeric_limits<double>::infinity();
    auto bad = meas(2, 0.0, 0.0, 0.0);
    bad.valid = false;
    const std::vector<TrimInput> in = {{meas(1, ninf, ninf, ninf), 1.5, false}, {bad, -2.0, false}};
    const auto p = analyzeTrim({TargetKind::Lufs, -16.0}, in);
    CHECK(of(p, 1).gainDb == 1.5); // keeps what it has
    CHECK(of(p, 2).gainDb == -2.0);
    CHECK_FALSE(of(p, 1).note.empty());
    CHECK_FALSE(of(p, 2).note.empty());
}

TEST_CASE("silent tracks do not set the linked gain", "[trim][analyzer]")
{
    const auto ninf = -std::numeric_limits<double>::infinity();
    const std::vector<TrimInput> in = {{meas(1, -6.0, -20.0, -16.0), 0.0, true}, {meas(2, ninf, ninf, ninf), 0.0, true}};
    const auto p = analyzeTrim({TargetKind::Lufs, -18.0}, in);
    CHECK(of(p, 1).gainDb == Approx(-2.0));
}

TEST_CASE("measuring a track reads its peak, RMS and loudness", "[trim][measure]")
{
    const double rate = 48000.0;
    const auto n = static_cast<std::size_t>(rate * 12.0);
    std::vector<float> tone(n);
    for (std::size_t i = 0; i < n; ++i)
        tone[i] = static_cast<float>(0.07079458 * std::sin(2.0 * 3.14159265358979323846 * 997.0 * static_cast<double>(i) / rate + 1.5707963267948966));
    audio::MemoryTrackSource source(tone, tone, rate); // -23 dBFS

    const auto m = audio::measureTrack(TrackId{7}, source, nullptr);
    REQUIRE(m.has_value());
    CHECK(m->valid);
    CHECK(m->id.value == 7);
    CHECK(m->samplePeakDb == Approx(-23.0).margin(0.05));
    CHECK(m->rmsDb == Approx(-26.0).margin(0.1)); // RMS of a sine is 3 dB under its peak
    CHECK(m->lufs == Approx(-23.0).margin(0.1));
}

TEST_CASE("measuring can be cancelled and reports nothing then", "[trim][measure]")
{
    std::vector<float> v(48000 * 5, 0.1f);
    audio::MemoryTrackSource source(v, v, 48000.0);
    std::atomic<bool> cancel{true};
    CHECK_FALSE(audio::measureTrack(TrackId{1}, source, &cancel).has_value());
}

TEST_CASE("a file that cannot be read to the end is not measured", "[trim][measure]")
{
    std::vector<float> v(48000 * 5, 0.1f);
    audio::MemoryTrackSource source(v, v, 48000.0);
    source.failReadsFrom(100000);
    const auto m = audio::measureTrack(TrackId{1}, source, nullptr);
    REQUIRE(m.has_value());
    CHECK_FALSE(m->valid);
}

// ---------------------------------------------------------------- realtime gain

#include "AudioEngine.h"
#include "FakeAudioDeviceBackend.h"
#include "GainStage.h"
#include "SidePlayer.h"

TEST_CASE("gain stage: 0 dB is a bit-exact pass-through", "[trim][gain]")
{
    audio::GainStage g;
    g.prepare(48000.0);
    std::vector<float> l = {0.1f, -0.5f, 0.999f, 1.0f}, r = l;
    const auto before = l;
    g.process(l.data(), r.data(), 4);
    CHECK(l == before);
    CHECK(r == before);
}

TEST_CASE("gain stage: a fixed gain scales exactly", "[trim][gain]")
{
    audio::GainStage g;
    g.prepare(48000.0);
    g.snapToDb(-6.0206);
    std::vector<float> l(100, 0.8f), r(100, -0.4f);
    g.process(l.data(), r.data(), 100);
    CHECK(l[0] == Approx(0.4f).margin(1e-4));
    CHECK(l[99] == Approx(0.4f).margin(1e-4));
    CHECK(r[50] == Approx(-0.2f).margin(1e-4));
}

TEST_CASE("gain stage: a change is smoothed, monotonic, never overshoots and settles", "[trim][gain]")
{
    audio::GainStage g;
    g.prepare(48000.0);
    g.snapToDb(0.0);
    g.setTargetDb(-12.0);
    std::vector<float> l(4800, 1.0f), r(4800, 1.0f); // 100 ms of a constant signal
    g.process(l.data(), r.data(), 4800);

    const float target = static_cast<float>(std::pow(10.0, -12.0 / 20.0));
    CHECK(l[0] > 0.9f);                  // no click: it does not jump on the first sample
    for (std::size_t i = 1; i < l.size(); ++i)
    {
        REQUIRE(l[i] <= l[i - 1]);       // monotonic
        REQUIRE(l[i] >= target - 1e-6f); // no undershoot
    }
    CHECK(l.back() == Approx(target).margin(1e-5));
}

TEST_CASE("gain stage: a raise never overshoots either", "[trim][gain]")
{
    audio::GainStage g;
    g.prepare(44100.0);
    g.snapToDb(-20.0);
    g.setTargetDb(-3.0);
    std::vector<float> l(4410, 1.0f), r(4410, 1.0f);
    g.process(l.data(), r.data(), 4410);
    const float target = static_cast<float>(std::pow(10.0, -3.0 / 20.0));
    for (float v : l)
        REQUIRE(v <= target + 1e-6f);
    CHECK(l.back() == Approx(target).margin(1e-5));
}

namespace
{
std::unique_ptr<audio::MemoryTrackSource> flat(std::int64_t frames, float value, double rate = 48000.0)
{
    std::vector<float> v(static_cast<std::size_t>(frames), value);
    return std::make_unique<audio::MemoryTrackSource>(v, v, rate);
}

Track gained(std::uint64_t id, double gainDb, double pause = 0.0)
{
    Track t;
    t.id = TrackId{id};
    t.path = "/music/" + std::to_string(id) + ".wav";
    t.duration = Duration::fromSeconds(1.0);
    t.transition.pause = Duration::fromSeconds(pause);
    t.gainDb = gainDb;
    return t;
}
} // namespace

TEST_CASE("each track of a side plays at its own gain, starting exactly at that gain", "[trim][gain][player]")
{
    TapeSide side;
    side.tracks = {gained(1, -6.0206, 0.0), gained(2, 0.0, 0.0)};
    std::vector<std::unique_ptr<audio::TrackSource>> sources;
    sources.push_back(flat(1000, 0.5f));
    sources.push_back(flat(1000, 0.5f));
    audio::SidePlayer player(side, std::move(sources), 48000.0, audio::ReaderMode::Manual);
    player.fill();

    std::vector<float> l(2000), r(2000);
    float* ptrs[2] = {l.data(), r.data()};
    player.render(ptrs, 2, 2000);
    CHECK(l[0] == Approx(0.25f).margin(1e-4));    // first track at -6 dB from its first sample
    CHECK(l[999] == Approx(0.25f).margin(1e-4));
    CHECK(l[1000] == Approx(0.5f).margin(1e-4));  // second track at 0 dB from its first sample, no ramp across the join
    CHECK(l[1999] == Approx(0.5f).margin(1e-4));
}

TEST_CASE("a live gain change while playing is smoothed", "[trim][gain][player]")
{
    TapeSide side;
    side.tracks = {gained(1, 0.0)};
    std::vector<std::unique_ptr<audio::TrackSource>> sources;
    sources.push_back(flat(9600, 0.5f));
    audio::SidePlayer player(side, std::move(sources), 48000.0, audio::ReaderMode::Manual);
    player.fill();

    std::vector<float> l(2400), r(2400);
    float* ptrs[2] = {l.data(), r.data()};
    player.render(ptrs, 2, 2400);
    CHECK(l[2399] == Approx(0.5f).margin(1e-5));

    player.setTrackGainDb(0, -6.0206);
    player.render(ptrs, 2, 2400);
    CHECK(l[0] > 0.45f);                              // starts from where it was
    CHECK(l[2399] == Approx(0.25f).margin(1e-3));     // and ends at the new gain
    for (std::size_t i = 1; i < l.size(); ++i)
        REQUIRE(l[i] <= l[i - 1] + 1e-7f);
}

TEST_CASE("samples that go past full scale are counted and untrust the recording", "[trim][gain][player]")
{
    TapeSide side;
    side.tracks = {gained(1, 6.0206)}; // +6 dB on 0.8 -> 1.6
    std::vector<std::unique_ptr<audio::TrackSource>> sources;
    sources.push_back(flat(1000, 0.8f));
    audio::SidePlayer player(side, std::move(sources), 48000.0, audio::ReaderMode::Manual);
    player.fill();
    std::vector<float> l(1000), r(1000);
    float* ptrs[2] = {l.data(), r.data()};
    player.render(ptrs, 2, 1000);
    CHECK(player.clippedSamples() >= 1000);
    CHECK_FALSE(player.trusted());
    CHECK(l[10] > 1.0f); // nothing quietly limits it
}

TEST_CASE("the engine refuses to play a side whose gain would clip, and says which track", "[trim][gain][engine]")
{
    auto snapshot = std::make_shared<audio::PlaybackSnapshot>();
    snapshot->sideA.tracks = {gained(1, 3.0), gained(2, 3.0), gained(3, -2.0)};
    auto factory = std::make_shared<audio::MemoryTrackSourceFactory>();
    for (std::uint64_t id = 1; id <= 3; ++id)
        factory->add(TrackId{id}, [] { return flat(4800, 0.1f); });

    audio::FakeAudioDeviceBackend backend;
    audio::AudioEngine engine(backend);
    engine.setSourceFactory(factory);
    engine.setPeakProvider([](const Track& t) -> std::optional<double> {
        if (t.id.value == 1)
            return -6.0; // -6 + 3 = -3: fine
        if (t.id.value == 2)
            return -1.0; // -1 + 3 = +2: clips
        return std::nullopt;
    });
    REQUIRE(engine.prepare(snapshot) == audio::EngineResult::Ok);
    CHECK(engine.startSide(audio::SideId::A) == audio::EngineResult::WouldClip);
    CHECK_FALSE(backend.isRunning());
    REQUIRE(engine.preflightProblems().size() == 1);
    CHECK(engine.preflightProblems()[0].trackIndex == 1);
}

TEST_CASE("a boost on a file nobody measured is not allowed, a cut or no change is", "[trim][gain][engine]")
{
    auto factory = std::make_shared<audio::MemoryTrackSourceFactory>();
    factory->add(TrackId{1}, [] { return flat(4800, 0.1f); });

    const auto start = [&](double gain) {
        auto snapshot = std::make_shared<audio::PlaybackSnapshot>();
        snapshot->sideA.tracks = {gained(1, gain)};
        audio::FakeAudioDeviceBackend backend;
        audio::AudioEngine engine(backend);
        engine.setSourceFactory(factory);
        engine.setPeakProvider([](const Track&) -> std::optional<double> { return std::nullopt; });
        REQUIRE(engine.prepare(snapshot) == audio::EngineResult::Ok);
        const auto result = engine.startSide(audio::SideId::A);
        engine.stop();
        return result;
    };
    CHECK(start(2.0) == audio::EngineResult::WouldClip);
    CHECK(start(0.0) == audio::EngineResult::Ok);
    CHECK(start(-3.0) == audio::EngineResult::Ok);
}

TEST_CASE("the engine passes the project's gains to the player and reports clipping", "[trim][gain][engine]")
{
    auto snapshot = std::make_shared<audio::PlaybackSnapshot>();
    snapshot->sideA.tracks = {gained(1, -6.0206)};
    auto factory = std::make_shared<audio::MemoryTrackSourceFactory>();
    factory->add(TrackId{1}, [] { return flat(4800, 0.8f); });

    audio::FakeAudioDeviceBackend backend(48000.0, 2);
    audio::AudioEngine engine(backend);
    engine.setSourceFactory(factory);
    REQUIRE(engine.prepare(snapshot) == audio::EngineResult::Ok);
    REQUIRE(engine.startSide(audio::SideId::A) == audio::EngineResult::Ok);
    const auto block = backend.driveBlock(100);
    CHECK(block[0][0] == Approx(0.4f).margin(1e-4));
    CHECK(engine.transport().clippedSamples == 0);
    engine.stop();
}
