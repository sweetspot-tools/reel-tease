#include <atomic>
#include <cmath>
#include <cstdlib>
#include <new>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "LevelMeter.h"
#include "LoudnessMeter.h"
#include "MeterBridge.h"

using namespace reeltease;
using namespace reeltease::analysis;
using Catch::Approx;

// Shared with other test files (declared extern there): counting is off unless a test switches it on.
namespace reeltease_test
{
std::atomic<bool> countAllocations{false};
std::atomic<long> allocations{0};
} // namespace reeltease_test
using reeltease_test::allocations;
using reeltease_test::countAllocations;

// Counts heap allocations only while a test asks for it: the meters must not allocate once they are running.
void* operator new(std::size_t size)
{
    if (countAllocations.load(std::memory_order_relaxed))
        allocations.fetch_add(1, std::memory_order_relaxed);
    if (void* p = std::malloc(size ? size : 1))
        return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

namespace
{
constexpr double kPi = 3.14159265358979323846;

std::vector<float> sine(double hz, double dbfs, double seconds, double rate, double phase = 0.0)
{
    const auto n = static_cast<std::size_t>(seconds * rate);
    const double amp = std::pow(10.0, dbfs / 20.0);
    std::vector<float> v(n);
    for (std::size_t i = 0; i < n; ++i)
        v[i] = static_cast<float>(amp * std::sin(2.0 * kPi * hz * static_cast<double>(i) / rate + phase));
    return v;
}

std::vector<float> silence(double seconds, double rate) { return std::vector<float>(static_cast<std::size_t>(seconds * rate), 0.0f); }

void feed(LoudnessMeter& m, const std::vector<float>& l, const std::vector<float>& r)
{
    // In odd-sized blocks, like a real device would deliver them.
    for (std::size_t i = 0; i < l.size(); i += 441)
    {
        const auto n = static_cast<int>(std::min<std::size_t>(441, l.size() - i));
        m.process(l.data() + i, r.data() + i, n);
    }
}

std::vector<float> join(std::vector<float> a, const std::vector<float>& b)
{
    a.insert(a.end(), b.begin(), b.end());
    return a;
}
} // namespace

// ---------------------------------------------------------------- level meter

TEST_CASE("level meter: silence reads nothing", "[meter][level]")
{
    LevelMeter m;
    m.prepare(48000.0);
    const auto s = silence(1.0, 48000.0);
    m.process(s.data(), s.data(), static_cast<int>(s.size()));
    for (int c = 0; c < 2; ++c)
    {
        CHECK(m.samplePeakDb(c) == kSilenceDb);
        CHECK(m.rmsDb(c) == kSilenceDb);
    }
}

TEST_CASE("level meter: a full-scale sine peaks at 0 dBFS with an RMS of -3 dB", "[meter][level]")
{
    LevelMeter m;
    m.prepare(48000.0);
    const auto s = sine(1000.0, 0.0, 1.0, 48000.0, kPi / 2.0); // starts at the crest, so a sample lands on it
    m.process(s.data(), s.data(), static_cast<int>(s.size()));
    CHECK(m.samplePeakDb(0) == Approx(0.0).margin(0.001));
    CHECK(m.rmsDb(0) == Approx(-3.0103).margin(0.02));
}

TEST_CASE("level meter: half amplitude reads about -6 dB, channels are independent", "[meter][level]")
{
    LevelMeter m;
    m.prepare(48000.0);
    const auto loud = sine(1000.0, -6.0206, 1.0, 48000.0, kPi / 2.0);
    const auto quiet = sine(1000.0, -20.0, 1.0, 48000.0, kPi / 2.0);
    m.process(loud.data(), quiet.data(), static_cast<int>(loud.size()));
    CHECK(m.samplePeakDb(0) == Approx(-6.0206).margin(0.01));
    CHECK(m.samplePeakDb(1) == Approx(-20.0).margin(0.01));
    CHECK(m.rmsDb(0) > m.rmsDb(1) + 13.0);
}

TEST_CASE("level meter: the peak holds until reset, the RMS follows the signal", "[meter][level]")
{
    LevelMeter m;
    m.prepare(48000.0);
    const auto loud = sine(1000.0, -3.0, 1.0, 48000.0, kPi / 2.0);
    const auto quiet = sine(1000.0, -40.0, 1.0, 48000.0, kPi / 2.0);
    m.process(loud.data(), loud.data(), static_cast<int>(loud.size()));
    m.process(quiet.data(), quiet.data(), static_cast<int>(quiet.size()));

    CHECK(m.samplePeakDb(0) == Approx(-3.0).margin(0.01)); // still the earlier peak
    CHECK(m.rmsDb(0) < -40.0);                            // 300 ms window now only holds the quiet part

    m.resetPeaks();
    CHECK(m.samplePeakDb(0) == kSilenceDb);
    m.process(quiet.data(), quiet.data(), 4800);
    CHECK(m.samplePeakDb(0) == Approx(-40.0).margin(0.05));
}

TEST_CASE("level meter: it reads the largest sample, not an interpolated peak", "[meter][level]")
{
    LevelMeter m;
    m.prepare(48000.0);
    // 12 kHz at 48 kHz has four samples per cycle; at 45 degrees none of them reaches the crest.
    const auto s = sine(12000.0, 0.0, 0.5, 48000.0, kPi / 4.0);
    m.process(s.data(), s.data(), static_cast<int>(s.size()));
    CHECK(m.samplePeakDb(0) < -2.9);
    CHECK(m.samplePeakDb(0) > -3.2);
}

// ------------------------------------------------------------- loudness meter

TEST_CASE("loudness: silence has no loudness", "[meter][loudness]")
{
    LoudnessMeter m;
    m.prepare(48000.0);
    const auto s = silence(5.0, 48000.0);
    feed(m, s, s);
    CHECK(m.momentaryLufs() == kSilenceDb);
    CHECK(m.shortTermLufs() == kSilenceDb);
    CHECK(m.integratedLufs() == kSilenceDb);
}

TEST_CASE("loudness: a stereo 997 Hz sine at -23 dBFS reads -23 LUFS", "[meter][loudness]")
{
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        LoudnessMeter m;
        m.prepare(rate);
        const auto s = sine(997.0, -23.0, 20.0, rate);
        feed(m, s, s);
        INFO("sample rate " << rate);
        CHECK(m.integratedLufs() == Approx(-23.0).margin(0.1));
        CHECK(m.shortTermLufs() == Approx(-23.0).margin(0.1));
        CHECK(m.momentaryLufs() == Approx(-23.0).margin(0.1));
    }
}

TEST_CASE("loudness: a full-scale stereo sine reads 0 LUFS, one channel alone reads 3 LU lower", "[meter][loudness]")
{
    LoudnessMeter both, one;
    both.prepare(48000.0);
    one.prepare(48000.0);
    const auto s = sine(997.0, 0.0, 10.0, 48000.0);
    feed(both, s, s);
    feed(one, s, silence(10.0, 48000.0));
    CHECK(both.integratedLufs() == Approx(0.0).margin(0.1));
    CHECK(one.integratedLufs() == Approx(-3.01).margin(0.1));
}

TEST_CASE("loudness: momentary needs 400 ms, short-term needs 3 s", "[meter][loudness]")
{
    LoudnessMeter m;
    m.prepare(48000.0);
    const auto s = sine(997.0, -20.0, 4.0, 48000.0);

    m.process(s.data(), s.data(), 48000 * 3 / 10); // 300 ms
    CHECK(m.momentaryLufs() == kSilenceDb);
    m.process(s.data(), s.data(), 48000 / 5); // 500 ms in total
    CHECK(m.momentaryLufs() == Approx(-20.0).margin(0.2));
    CHECK(m.shortTermLufs() == kSilenceDb);
    m.process(s.data(), s.data(), 48000 * 3); // 3.5 s in total
    CHECK(m.shortTermLufs() == Approx(-20.0).margin(0.1));
}

TEST_CASE("loudness: stepped levels - momentary follows, short-term lags, integrated is gated", "[meter][loudness]")
{
    LoudnessMeter m;
    m.prepare(48000.0);
    const auto quiet = sine(997.0, -40.0, 20.0, 48000.0);
    const auto loud = sine(997.0, -23.0, 20.0, 48000.0);
    feed(m, quiet, quiet);
    CHECK(m.momentaryLufs() == Approx(-40.0).margin(0.2));
    feed(m, loud, loud);
    CHECK(m.momentaryLufs() == Approx(-23.0).margin(0.2));
    // The quiet half is more than 10 LU below the average, so the relative gate leaves it out.
    CHECK(m.integratedLufs() == Approx(-23.0).margin(0.15));
}

TEST_CASE("loudness: material below the absolute gate never counts", "[meter][loudness]")
{
    LoudnessMeter m;
    m.prepare(48000.0);
    const auto s = sine(997.0, -75.0, 10.0, 48000.0);
    feed(m, s, s);
    CHECK(m.integratedLufs() == kSilenceDb);
    CHECK(m.shortTermLufs() < -70.0);
}

TEST_CASE("loudness: reset forgets the programme but not the sample rate", "[meter][loudness]")
{
    LoudnessMeter m;
    m.prepare(44100.0);
    const auto s = sine(997.0, -23.0, 10.0, 44100.0);
    feed(m, s, s);
    REQUIRE(m.integratedLufs() == Approx(-23.0).margin(0.1));
    m.resetIntegrated();
    CHECK(m.integratedLufs() == kSilenceDb);
    const auto louder = sine(997.0, -14.0, 10.0, 44100.0);
    feed(m, louder, louder);
    CHECK(m.integratedLufs() == Approx(-14.0).margin(0.1));
}

TEST_CASE("loudness: long runs use no memory beyond the meter itself", "[meter][loudness]")
{
    LoudnessMeter m;
    m.prepare(48000.0);
    const auto block = sine(997.0, -18.0, 1.0, 48000.0);

    allocations = 0;
    countAllocations = true;
    for (int minute = 0; minute < 3; ++minute)
        for (int second = 0; second < 60; ++second)
            m.process(block.data(), block.data(), static_cast<int>(block.size()));
    countAllocations = false;

    CHECK(allocations.load() == 0);
    CHECK(m.integratedLufs() == Approx(-18.0).margin(0.1));
    CHECK(sizeof(LoudnessMeter) < 32 * 1024); // histogram and rings are fixed-size members
}

TEST_CASE("level meter does not allocate while running", "[meter][level]")
{
    LevelMeter m;
    m.prepare(48000.0);
    const auto block = sine(440.0, -12.0, 1.0, 48000.0);
    allocations = 0;
    countAllocations = true;
    for (int i = 0; i < 30; ++i)
        m.process(block.data(), block.data(), static_cast<int>(block.size()));
    countAllocations = false;
    CHECK(allocations.load() == 0);
}

// ---------------------------------------------------------------- the bridge

TEST_CASE("the meter bridge publishes every reading and resets on request", "[meter][bridge]")
{
    audio::MeterBridge bridge;
    bridge.prepare(48000.0);
    CHECK(bridge.snapshot().integratedLufs == kSilenceDb);

    const auto s = sine(997.0, -23.0, 5.0, 48000.0, kPi / 2.0);
    bridge.process(s.data(), s.data(), static_cast<int>(s.size()));
    auto snap = bridge.snapshot();
    CHECK(snap.samplePeakDb[0] == Approx(-23.0).margin(0.05));
    CHECK(snap.rmsDb[1] == Approx(-26.0).margin(0.1));
    CHECK(snap.momentaryLufs == Approx(-23.0).margin(0.1));
    CHECK(snap.shortTermLufs == Approx(-23.0).margin(0.1));
    CHECK(snap.integratedLufs == Approx(-23.0).margin(0.1));

    bridge.requestReset();
    const auto quiet = silence(0.01, 48000.0);
    bridge.process(quiet.data(), quiet.data(), static_cast<int>(quiet.size()));
    snap = bridge.snapshot();
    CHECK(snap.samplePeakDb[0] == kSilenceDb);
    CHECK(snap.integratedLufs == kSilenceDb);
}

#include "AudioEngine.h"
#include "FakeAudioDeviceBackend.h"
#include "MemoryTrackSource.h"

TEST_CASE("the engine meters what it plays and starts each side from a clean reading", "[meter][engine]")
{
    using namespace reeltease::audio;
    auto snapshot = std::make_shared<PlaybackSnapshot>();
    Track t;
    t.id = TrackId{1};
    t.path = "/music/1.wav";
    t.duration = Duration::fromSeconds(4.0);
    snapshot->sideA.tracks = {t};

    const auto tone = sine(997.0, -23.0, 4.0, 48000.0, kPi / 2.0);
    auto factory = std::make_shared<MemoryTrackSourceFactory>();
    factory->add(TrackId{1}, [&] { return std::make_unique<MemoryTrackSource>(tone, tone, 48000.0); });

    FakeAudioDeviceBackend backend(48000.0, 2);
    AudioEngine engine(backend);
    engine.setSourceFactory(factory);
    REQUIRE(engine.prepare(snapshot) == EngineResult::Ok);
    REQUIRE(engine.startSide(SideId::A) == EngineResult::Ok);
    CHECK(engine.meters().momentaryLufs == kSilenceDb);

    for (int i = 0; i < 40 && engine.transport().state == EngineState::Playing; ++i)
    {
        backend.driveBlock(4800);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    auto m = engine.meters();
    CHECK(m.samplePeakDb[0] == Approx(-23.0).margin(0.05));
    CHECK(m.momentaryLufs == Approx(-23.0).margin(0.2));
    CHECK(m.shortTermLufs == Approx(-23.0).margin(0.2));
    CHECK(m.integratedLufs == Approx(-23.0).margin(0.2));

    REQUIRE(engine.stop() == EngineResult::Ok);
    REQUIRE(engine.startSide(SideId::A) == EngineResult::Ok);
    m = engine.meters();
    CHECK(m.samplePeakDb[0] == kSilenceDb); // a new side does not inherit the last reading
    CHECK(m.integratedLufs == kSilenceDb);
    engine.stop();
}
