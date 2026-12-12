#include <cmath>
#include <memory>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "AudioEngine.h"
#include "FakeAudioDeviceBackend.h"
#include "MemoryTrackSource.h"
#include "SidePlayer.h"
#include "SideTimeline.h"

using namespace reeltease;
using namespace reeltease::audio;

namespace
{
// Distinct, exactly representable values so copies can be compared bit for bit.
float rampValue(std::int64_t i, float scale) { return static_cast<float>(i + 1) * scale; }

std::unique_ptr<MemoryTrackSource> ramp(std::int64_t frames, double rate, float scale)
{
    std::vector<float> l(static_cast<std::size_t>(frames)), r(static_cast<std::size_t>(frames));
    for (std::int64_t i = 0; i < frames; ++i)
    {
        l[static_cast<std::size_t>(i)] = rampValue(i, scale);
        r[static_cast<std::size_t>(i)] = -rampValue(i, scale);
    }
    return std::make_unique<MemoryTrackSource>(std::move(l), std::move(r), rate);
}

std::unique_ptr<MemoryTrackSource> sine(double hz, double seconds, double rate, float amplitude)
{
    const auto frames = static_cast<std::int64_t>(seconds * rate);
    std::vector<float> l(static_cast<std::size_t>(frames));
    for (std::int64_t i = 0; i < frames; ++i)
        l[static_cast<std::size_t>(i)] = amplitude * static_cast<float>(std::sin(2.0 * 3.14159265358979323846 * hz * static_cast<double>(i) / rate));
    return std::make_unique<MemoryTrackSource>(l, l, rate);
}

Track makeTrack(std::uint64_t id, double pauseSeconds)
{
    Track t;
    t.id = TrackId{id};
    t.path = "/music/" + std::to_string(id) + ".wav";
    t.title = "t" + std::to_string(id);
    t.duration = Duration::fromSeconds(1.0);
    t.transition.pause = Duration::fromSeconds(pauseSeconds);
    return t;
}

struct Rendered
{
    std::vector<float> left, right;
};

Rendered renderAll(SidePlayer& player, int block, bool fillBetween = true)
{
    Rendered out;
    std::vector<float> l(static_cast<std::size_t>(block)), r(static_cast<std::size_t>(block));
    std::int64_t guard = player.timeline().totalSamples() / block + 8;
    while (!player.finished() && guard-- > 0)
    {
        if (fillBetween)
            player.fill();
        float* ptrs[2] = {l.data(), r.data()};
        std::fill(l.begin(), l.end(), 9.0f); // stale data the player must overwrite
        std::fill(r.begin(), r.end(), 9.0f);
        player.render(ptrs, 2, block);
        out.left.insert(out.left.end(), l.begin(), l.end());
        out.right.insert(out.right.end(), r.begin(), r.end());
    }
    return out;
}

std::vector<std::unique_ptr<TrackSource>> sources(std::unique_ptr<MemoryTrackSource> a, std::unique_ptr<MemoryTrackSource> b = nullptr)
{
    std::vector<std::unique_ptr<TrackSource>> v;
    v.push_back(std::move(a));
    if (b)
        v.push_back(std::move(b));
    return v;
}
} // namespace

TEST_CASE("the timeline lays out pre-roll, tracks, exact pauses and post-roll in samples", "[audio][timeline]")
{
    const auto t = SideTimeline::build(48000.0, Duration::fromSeconds(0.5), Duration::fromSeconds(0.25),
                                       {{48000, 48000.0, Duration::fromSeconds(2.0)}, {96000, 48000.0, Duration::fromSeconds(5.0)}});
    const auto& s = t.segments();
    REQUIRE(s.size() == 5);
    CHECK(s[0].kind == SegmentKind::PreRoll);
    CHECK(s[0].length == 24000);
    CHECK(s[1].kind == SegmentKind::Track);
    CHECK(s[1].length == 48000);
    CHECK(s[2].kind == SegmentKind::Pause);
    CHECK(s[2].length == 96000); // exactly the configured 2 s
    CHECK(s[3].kind == SegmentKind::Track);
    CHECK(s[3].length == 96000);
    CHECK(s[4].kind == SegmentKind::PostRoll);
    CHECK(s[4].length == 12000);
    CHECK(t.totalSamples() == 24000 + 48000 + 96000 + 96000 + 12000); // the last track's 5 s pause is not played
    CHECK(t.streamSamples() == 48000 + 96000);
    CHECK(s[3].streamStart == 48000);
}

TEST_CASE("segments follow one another with no gap or overlap", "[audio][timeline]")
{
    const auto t = SideTimeline::build(44100.0, Duration::fromSeconds(1.5), Duration::fromSeconds(0.3),
                                       {{44100, 44100.0, Duration::fromSeconds(1.234567)}, {1000, 44100.0, Duration::fromSeconds(2.0)}, {5, 44100.0, Duration()}});
    std::int64_t expected = 0;
    for (const auto& s : t.segments())
    {
        CHECK(s.start == expected);
        expected += s.length;
    }
    CHECK(expected == t.totalSamples());
}

TEST_CASE("a pause of zero and no rolls produce no silent segments", "[audio][timeline]")
{
    const auto t = SideTimeline::build(48000.0, Duration(), Duration(), {{100, 48000.0, Duration()}, {200, 48000.0, Duration()}});
    REQUIRE(t.segments().size() == 2);
    CHECK(t.totalSamples() == 300);
}

TEST_CASE("track lengths follow the device rate, not the file rate", "[audio][timeline]")
{
    const auto t = SideTimeline::build(48000.0, Duration(), Duration(), {{44100, 44100.0, Duration()}, {96000, 96000.0, Duration()}});
    REQUIRE(t.segments().size() == 2);
    CHECK(t.segments()[0].length == 48000);
    CHECK(t.segments()[1].length == 48000);
}

TEST_CASE("playback at the file rate is a bit-exact copy with exact silence between tracks", "[audio][player]")
{
    TapeSide side;
    side.preRoll = Duration::fromSeconds(0.001);   // 48 samples
    side.postRoll = Duration::fromSeconds(0.002);  // 96 samples
    side.tracks = {makeTrack(1, 0.0005), makeTrack(2, 9.0)}; // 24 samples between; the 9 s after the last is never played
    SidePlayer player(side, sources(ramp(1000, 48000.0, 1e-4f), ramp(700, 48000.0, 1e-3f)), 48000.0, ReaderMode::Manual);

    const auto out = renderAll(player, 333);
    const std::int64_t total = 48 + 1000 + 24 + 700 + 96;
    REQUIRE(player.timeline().totalSamples() == total);
    REQUIRE(out.left.size() >= static_cast<std::size_t>(total));

    for (std::int64_t i = 0; i < total; ++i)
    {
        float el = 0.0f, er = 0.0f;
        if (i >= 48 && i < 1048)
            el = rampValue(i - 48, 1e-4f), er = -el;
        else if (i >= 1072 && i < 1772)
            el = rampValue(i - 1072, 1e-3f), er = -el;
        INFO("sample " << i);
        REQUIRE(out.left[static_cast<std::size_t>(i)] == el);
        REQUIRE(out.right[static_cast<std::size_t>(i)] == er);
    }
    // After the end only silence comes out, and the player reports that it is done.
    for (std::size_t i = static_cast<std::size_t>(total); i < out.left.size(); ++i)
        REQUIRE(out.left[i] == 0.0f);
    CHECK(player.finished());
    CHECK(player.position() == total);
    CHECK(player.trusted());
}

TEST_CASE("the output does not depend on the block size", "[audio][player]")
{
    TapeSide side;
    side.tracks = {makeTrack(1, 0.01), makeTrack(2, 0.0)};
    side.preRoll = Duration::fromSeconds(0.002);

    SidePlayer a(side, sources(ramp(2500, 48000.0, 1e-5f), ramp(1800, 48000.0, 2e-5f)), 48000.0, ReaderMode::Manual);
    SidePlayer b(side, sources(ramp(2500, 48000.0, 1e-5f), ramp(1800, 48000.0, 2e-5f)), 48000.0, ReaderMode::Manual);
    const auto one = renderAll(a, 1);
    const auto big = renderAll(b, 512);
    const auto n = static_cast<std::size_t>(a.timeline().totalSamples());
    REQUIRE(one.left.size() >= n);
    REQUIRE(big.left.size() >= n);
    for (std::size_t i = 0; i < n; ++i)
        REQUIRE(one.left[i] == big.left[i]);
}

TEST_CASE("a 44.1 kHz file plays at the right speed and pitch on a 48 kHz device", "[audio][player][resample]")
{
    TapeSide side;
    side.tracks = {makeTrack(1, 0.0)};
    SidePlayer player(side, sources(sine(1000.0, 1.0, 44100.0, 0.5f)), 48000.0, ReaderMode::Manual);
    REQUIRE(player.timeline().totalSamples() == 48000); // one second stays one second

    const auto out = renderAll(player, 480);
    int crossings = 0;
    float peak = 0.0f;
    std::int64_t longestZeroRun = 0, run = 0;
    for (std::size_t i = 1; i < 48000; ++i)
    {
        if ((out.left[i - 1] < 0.0f) != (out.left[i] < 0.0f))
            ++crossings;
        peak = std::max(peak, std::abs(out.left[i]));
        run = out.left[i] == 0.0f ? run + 1 : 0;
        longestZeroRun = std::max(longestZeroRun, run);
    }
    CHECK(crossings >= 1998);
    CHECK(crossings <= 2002); // 1 kHz = 2000 crossings in a second: same pitch as the file
    CHECK(peak > 0.49f);
    CHECK(peak < 0.52f);
    CHECK(longestZeroRun < 4); // no accidental gap inside the track
}

TEST_CASE("mixed sample rates in one side keep every segment length and transition cleanly", "[audio][player][resample]")
{
    TapeSide side;
    side.tracks = {makeTrack(1, 0.5), makeTrack(2, 0.0)};
    SidePlayer player(side, sources(sine(440.0, 0.5, 44100.0, 0.4f), sine(440.0, 0.5, 96000.0, 0.4f)), 48000.0, ReaderMode::Manual);
    const auto& s = player.timeline().segments();
    REQUIRE(s.size() == 3);
    CHECK(s[0].length == 24000);
    CHECK(s[1].length == 24000); // 0.5 s of silence
    CHECK(s[2].length == 24000);

    const auto out = renderAll(player, 256);
    // The pause is pure silence and the second track starts right after it.
    for (std::int64_t i = s[1].start; i < s[1].start + s[1].length; ++i)
        REQUIRE(out.left[static_cast<std::size_t>(i)] == 0.0f);
    float firstTrackEnergy = 0.0f, secondTrackEnergy = 0.0f;
    for (std::int64_t i = 0; i < s[0].length; ++i)
        firstTrackEnergy += std::abs(out.left[static_cast<std::size_t>(i)]);
    for (std::int64_t i = s[2].start; i < s[2].start + s[2].length; ++i)
        secondTrackEnergy += std::abs(out.left[static_cast<std::size_t>(i)]);
    CHECK(firstTrackEnergy > 1000.0f);
    CHECK(secondTrackEnergy > 1000.0f);
}

TEST_CASE("a file that ends early leaves silence, keeps the length and is reported", "[audio][player]")
{
    TapeSide side;
    side.tracks = {makeTrack(1, 0.0)};
    auto source = ramp(1000, 48000.0, 1e-4f);
    source->failReadsFrom(600);
    SidePlayer player(side, sources(std::move(source)), 48000.0, ReaderMode::Manual);
    const auto out = renderAll(player, 100);

    CHECK(player.timeline().totalSamples() == 1000);
    CHECK(out.left[599] == rampValue(599, 1e-4f));
    CHECK(out.left[600] == 0.0f);
    CHECK(out.left[999] == 0.0f);
    CHECK(player.readErrors() > 0);
    CHECK_FALSE(player.trusted());
    CHECK(player.finished());
}

TEST_CASE("a block rendered before the read-ahead is ready is an underrun and untrusts the side", "[audio][player]")
{
    TapeSide side;
    side.tracks = {makeTrack(1, 0.0)};
    SidePlayer player(side, sources(ramp(1000, 48000.0, 1e-4f)), 48000.0, ReaderMode::Manual);

    std::vector<float> l(100), r(100);
    float* ptrs[2] = {l.data(), r.data()};
    player.render(ptrs, 2, 100); // nothing was read ahead yet
    CHECK(player.underrunBlocks() == 1);
    CHECK(player.underrunSamples() == 100);
    CHECK(l[10] == 0.0f);
    CHECK_FALSE(player.trusted());
    CHECK(player.position() == 100); // time keeps going: the recording is wrong but never out of step

    // The audio that arrives afterwards is the right audio for where the tape now is.
    player.fill();
    player.render(ptrs, 2, 100);
    CHECK(l[0] == rampValue(100, 1e-4f));
    CHECK(l[99] == rampValue(199, 1e-4f));
    CHECK(player.underrunBlocks() == 1);
}

TEST_CASE("preflight names the track whose file cannot be opened", "[audio][player][preflight]")
{
    TapeSide side;
    side.tracks = {makeTrack(1, 1.0), makeTrack(2, 1.0), makeTrack(3, 1.0)};
    MemoryTrackSourceFactory factory;
    factory.add(TrackId{1}, [] { return ramp(500, 48000.0, 1e-4f); });
    // track 2 is missing
    factory.add(TrackId{3}, [] { return ramp(500, 48000.0, 1e-4f); });

    const auto result = preflightSide(side, factory);
    CHECK_FALSE(result.ok());
    REQUIRE(result.problems.size() == 1);
    CHECK(result.problems[0].trackIndex == 1);
    CHECK(result.problems[0].path == "/music/2.wav");
    CHECK_FALSE(result.problems[0].message.empty());
}

TEST_CASE("preflight rejects empty and unreadable files before anything plays", "[audio][player][preflight]")
{
    TapeSide side;
    side.tracks = {makeTrack(1, 1.0), makeTrack(2, 1.0), makeTrack(3, 1.0)};
    MemoryTrackSourceFactory factory;
    factory.add(TrackId{1}, [] { return std::make_unique<MemoryTrackSource>(std::vector<float>{}, std::vector<float>{}, 48000.0); });
    factory.add(TrackId{2}, [] {
        auto s = ramp(500, 48000.0, 1e-4f);
        s->failReadsFrom(0);
        return s;
    });
    factory.add(TrackId{3}, [] {
        auto s = ramp(5000, 48000.0, 1e-4f);
        s->failReadsFrom(4990); // damaged near the end only
        return s;
    });

    const auto result = preflightSide(side, factory);
    CHECK(result.problems.size() == 3);
}

TEST_CASE("preflight accepts a healthy side and hands back its sources", "[audio][player][preflight]")
{
    TapeSide side;
    side.tracks = {makeTrack(1, 1.0), makeTrack(2, 1.0)};
    MemoryTrackSourceFactory factory;
    factory.add(TrackId{1}, [] { return ramp(500, 48000.0, 1e-4f); });
    factory.add(TrackId{2}, [] { return ramp(800, 44100.0, 1e-4f); });
    const auto result = preflightSide(side, factory);
    CHECK(result.ok());
    CHECK(result.sources.size() == 2);
}

TEST_CASE("the reader thread keeps a real-time side fed without underruns", "[audio][player][threads]")
{
    TapeSide side;
    side.preRoll = Duration::fromSeconds(0.01);
    side.tracks = {makeTrack(1, 0.05), makeTrack(2, 0.0)};
    SidePlayer player(side, sources(ramp(30000, 48000.0, 1e-6f), ramp(20000, 44100.0, 1e-6f)), 48000.0, ReaderMode::Threaded);
    REQUIRE(player.prime(std::chrono::milliseconds(2000)));

    std::vector<float> l(512), r(512);
    float* ptrs[2] = {l.data(), r.data()};
    std::int64_t blocks = 0;
    while (!player.finished() && blocks < 1000)
    {
        player.render(ptrs, 2, 512);
        ++blocks;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(player.finished());
    CHECK(player.underrunBlocks() == 0);
    CHECK(player.trusted());
}

TEST_CASE("the engine plays a prepared side through the device and stops by itself", "[audio][engine][player]")
{
    auto snapshot = std::make_shared<PlaybackSnapshot>();
    snapshot->sideA.tracks = {makeTrack(1, 0.0)};
    auto factory = std::make_shared<MemoryTrackSourceFactory>();
    factory->add(TrackId{1}, [] { return ramp(2000, 48000.0, 1e-4f); });

    FakeAudioDeviceBackend backend(48000.0, 2);
    AudioEngine engine(backend);
    engine.setSourceFactory(factory);
    REQUIRE(engine.prepare(snapshot) == EngineResult::Ok);
    REQUIRE(engine.startSide(SideId::A) == EngineResult::Ok);

    std::vector<float> heard;
    for (int i = 0; i < 40 && engine.transport().state == EngineState::Playing; ++i)
    {
        const auto block = backend.driveBlock(100);
        heard.insert(heard.end(), block[0].begin(), block[0].end());
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK(engine.transport().state == EngineState::Finished);
    CHECK(engine.transport().positionSamples == 2000);
    REQUIRE(heard.size() >= 2000);
    CHECK(heard[0] == rampValue(0, 1e-4f));
    CHECK(heard[1999] == rampValue(1999, 1e-4f));

    REQUIRE(engine.stop() == EngineResult::Ok);
    CHECK(engine.transport().state == EngineState::Ready);
    CHECK_FALSE(backend.isRunning());
    CHECK(engine.transport().positionSamples == 2000);
}

TEST_CASE("the engine refuses to start a side with an unreadable next file and says which", "[audio][engine][player]")
{
    auto snapshot = std::make_shared<PlaybackSnapshot>();
    snapshot->sideA.tracks = {makeTrack(1, 1.0), makeTrack(2, 1.0)};
    auto factory = std::make_shared<MemoryTrackSourceFactory>();
    factory->add(TrackId{1}, [] { return ramp(2000, 48000.0, 1e-4f); });
    factory->add(TrackId{2}, [] {
        auto s = ramp(2000, 48000.0, 1e-4f);
        s->failReadsFrom(0);
        return s;
    });

    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    engine.setSourceFactory(factory);
    REQUIRE(engine.prepare(snapshot) == EngineResult::Ok);
    CHECK(engine.startSide(SideId::A) == EngineResult::PreflightFailed);
    CHECK(engine.transport().state == EngineState::Ready);
    CHECK_FALSE(backend.isRunning());
    REQUIRE(engine.preflightProblems().size() == 1);
    CHECK(engine.preflightProblems()[0].trackIndex == 1);
}

TEST_CASE("the engine reports underruns and untrusts the recording", "[audio][engine][player]")
{
    auto snapshot = std::make_shared<PlaybackSnapshot>();
    snapshot->sideA.tracks = {makeTrack(1, 0.0)};
    auto factory = std::make_shared<MemoryTrackSourceFactory>();
    factory->add(TrackId{1}, [] {
        auto s = ramp(48000 * 4, 48000.0, 1e-7f);
        return s;
    });

    FakeAudioDeviceBackend backend;
    AudioEngine engine(backend);
    engine.setSourceFactory(factory);
    REQUIRE(engine.prepare(snapshot) == EngineResult::Ok);
    REQUIRE(engine.startSide(SideId::A) == EngineResult::Ok);
    CHECK(engine.transport().trusted);

    // A device that asks for far more audio than the reader can have prepared in the meantime.
    backend.driveBlock(48000 * 3);
    CHECK(engine.transport().underruns >= 1);
    CHECK_FALSE(engine.transport().trusted);
    engine.stop();
}

#include <juce_audio_formats/juce_audio_formats.h>

#include "JuceTrackSource.h"

namespace
{
juce::File writeWav(const juce::File& dir, const juce::String& name, double rate, int channels, int frames, float scale)
{
    auto file = dir.getChildFile(name);
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer(
        wav.createWriterFor(new juce::FileOutputStream(file), rate, static_cast<unsigned>(channels), 32, {}, 0));
    REQUIRE(writer != nullptr);
    juce::AudioBuffer<float> buffer(channels, frames);
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < frames; ++i)
            buffer.setSample(c, i, (c == 0 ? 1.0f : -1.0f) * rampValue(i, scale));
    REQUIRE(writer->writeFromAudioSampleBuffer(buffer, 0, frames));
    return file;
}
} // namespace

TEST_CASE("real files play through the JUCE track source: stereo exact, mono on both channels", "[audio][player][files]")
{
    const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("reel-tease-player-test");
    dir.createDirectory();
    const auto stereo = writeWav(dir, "stereo.wav", 48000.0, 2, 3000, 1e-5f);
    const auto mono = writeWav(dir, "mono.wav", 48000.0, 1, 2000, 1e-5f);

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    JuceTrackSourceFactory factory(formats);

    TapeSide side;
    Track a = makeTrack(1, 0.0), b = makeTrack(2, 0.0), c = makeTrack(3, 0.0);
    a.path = stereo.getFullPathName().toStdString();
    b.path = mono.getFullPathName().toStdString();
    c.path = dir.getChildFile("missing.wav").getFullPathName().toStdString();
    side.tracks = {a, b};

    auto result = preflightSide(side, factory);
    REQUIRE(result.ok());
    SidePlayer player(side, std::move(result.sources), 48000.0, ReaderMode::Manual);
    const auto out = renderAll(player, 500);
    REQUIRE(out.left.size() >= 5000);
    CHECK(out.left[0] == rampValue(0, 1e-5f));
    CHECK(out.right[2999] == -rampValue(2999, 1e-5f));
    CHECK(out.left[3000] == rampValue(0, 1e-5f));  // mono: same on both channels
    CHECK(out.right[3000] == rampValue(0, 1e-5f));
    CHECK(out.left[4999] == rampValue(1999, 1e-5f));

    TapeSide broken;
    broken.tracks = {a, c};
    const auto failed = preflightSide(broken, factory);
    REQUIRE(failed.problems.size() == 1);
    CHECK(failed.problems[0].trackIndex == 1);
    CHECK(failed.problems[0].message == "file not found");

    dir.deleteRecursively();
}

namespace
{
std::vector<std::unique_ptr<TrackSource>> threeSources()
{
    std::vector<std::unique_ptr<TrackSource>> v;
    for (int i = 0; i < 3; ++i)
        v.push_back(sine(440.0, 1.0, 48000.0, 0.1f));
    return v;
}

double peakOfRange(const std::vector<float>& v, std::size_t from, std::size_t to)
{
    float p = 0.0f;
    for (std::size_t i = from; i < to && i < v.size(); ++i)
        p = std::max(p, std::abs(v[i]));
    return static_cast<double>(p);
}
} // namespace

TEST_CASE("accepted preparation is heard on the track that has it, and only on that track", "[audio][player][preparation]")
{
    TapeSide side;
    side.tracks = {makeTrack(1, 0.1), makeTrack(2, 0.1), makeTrack(3, 0.1)};
    side.tracks[0].preparation = PreparationSettings{.gainDb = 6.0};
    side.tracks[2].preparation = PreparationSettings{.bypass = true, .gainDb = -6.0}; // configured but bypassed
    SidePlayer player(side, threeSources(),
                      48000.0, ReaderMode::Manual);
    const auto out = renderAll(player, 480);
    const std::size_t second = 48000 + 4800, third = 2 * second;
    CHECK(peakOfRange(out.left, 24000, 48000) == Catch::Approx(0.1 * 1.9953).margin(0.002)); // +6 dB
    CHECK(peakOfRange(out.left, second + 1000, second + 48000) == Catch::Approx(0.1).margin(0.0005)); // none
    CHECK(peakOfRange(out.left, third + 1000, third + 48000) == Catch::Approx(0.1).margin(0.0005)); // bypass: untouched
}

TEST_CASE("the prepared track starts prepared, with no crossfade from the original", "[audio][player][preparation]")
{
    TapeSide side;
    side.tracks = {makeTrack(1, 0.0)};
    side.tracks[0].preparation = PreparationSettings{.gainDb = 6.0};
    SidePlayer player(side, sources(ramp(2000, 48000.0, 1e-4f)), 48000.0, ReaderMode::Manual);
    const auto out = renderAll(player, 500);
    // the very first samples carry the full gain already (a ramp sample times +6 dB), not 0 dB fading up
    CHECK(out.left[1000] == Catch::Approx(rampValue(1000, 1e-4f) * 1.9953f).epsilon(0.01));
}

TEST_CASE("Original / Prepared can be switched while a side plays", "[audio][player][preparation]")
{
    TapeSide side;
    side.tracks = {makeTrack(1, 0.0)};
    side.tracks[0].preparation = PreparationSettings{.gainDb = 6.0};
    SidePlayer player(side, sources(sine(440.0, 1.0, 48000.0, 0.1f)), 48000.0, ReaderMode::Manual);
    player.setPreparation(0, PreparationSettings{.gainDb = 6.0}, matchFromEvidence(-20.0, PreparationSettings{.gainDb = 6.0}));
    player.selectPath(AuditionPath::Original);
    std::vector<float> l(24000), r(24000);
    float* ptrs[2] = {l.data(), r.data()};
    player.fill();
    player.render(ptrs, 2, 24000);
    CHECK(peakOfRange(l, 12000, 24000) == Catch::Approx(0.1).margin(0.0005)); // original
    player.selectPath(AuditionPath::Prepared);
    player.fill();
    player.render(ptrs, 2, 24000);
    // prepared and compensated by -6 dB: the same level as the original, so the switch cannot win on loudness
    CHECK(peakOfRange(l, 12000, 24000) == Catch::Approx(0.1).margin(0.002));
}
