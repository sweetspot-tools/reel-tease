#include <atomic>
#include <cmath>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "LoudnessMatchedAudition.h"
#include "LoudnessMeter.h"

namespace reeltease_test
{
extern std::atomic<bool> countAllocations;
extern std::atomic<long> allocations;
} // namespace reeltease_test

using namespace reeltease;
using namespace reeltease::audio;
using Catch::Approx;

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kRate = 48000.0;

std::vector<float> sine(double hz, double dbfs, double seconds)
{
    const auto n = static_cast<std::size_t>(seconds * kRate);
    const double amp = std::pow(10.0, dbfs / 20.0);
    std::vector<float> v(n);
    for (std::size_t i = 0; i < n; ++i)
        v[i] = static_cast<float>(amp * std::sin(2.0 * kPi * hz * static_cast<double>(i) / kRate));
    return v;
}

double lufsOf(const std::vector<float>& l, const std::vector<float>& r, std::size_t from = 0)
{
    analysis::LoudnessMeter m;
    m.prepare(kRate);
    m.process(l.data() + from, r.data() + from, static_cast<int>(l.size() - from));
    return m.integratedLufs();
}

void play(LoudnessMatchedAudition& a, std::vector<float>& l, std::vector<float>& r, int block = 480)
{
    for (std::size_t at = 0; at < l.size(); at += static_cast<std::size_t>(block))
    {
        const auto n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(block), l.size() - at));
        a.process(l.data() + at, r.data() + at, n);
    }
}

PreparationSettings louder(double db)
{
    PreparationSettings s;
    s.gainDb = db;
    return s;
}
} // namespace

TEST_CASE("matching by rendering equalises loudness within 0.1 dB", "[audition]")
{
    const auto x = sine(1000.0, -18.0, 6.0);
    for (double gain : {6.0, -4.0, 0.0})
    {
        const auto s = louder(gain);
        const auto match = matchByRendering(x, x, kRate, s);
        REQUIRE(match.quality == MatchQuality::Measured);
        CHECK(match.compensationDb == Approx(-gain).margin(0.05));
        CHECK(match.preparedLufs + match.compensationDb == Approx(match.originalLufs).margin(0.1));
    }
}

TEST_CASE("the match includes what the glue and peak stages do, not only the gain", "[audition]")
{
    const auto x = sine(1000.0, -6.0, 6.0);
    PreparationSettings s;
    s.glueAmount = 1.0; // a gain of 0 dB, but the glue pulls the level down
    const auto measured = matchByRendering(x, x, kRate, s);
    const auto approx = matchFromEvidence(measured.originalLufs, s);
    REQUIRE(measured.quality == MatchQuality::Measured);
    REQUIRE(approx.quality == MatchQuality::Approximate);
    CHECK(measured.compensationDb > 2.0);          // measurement sees the reduction
    CHECK(approx.compensationDb == Approx(0.0));   // the estimate cannot
    CHECK(approx.label.find("Approximate") != std::string::npos);
    CHECK(measured.label.find("measurement") != std::string::npos);
}

TEST_CASE("without usable loudness the comparison is refused, and says why", "[audition]")
{
    const std::vector<float> silent(48000 * 3, 0.0f);
    const auto a = matchByRendering(silent, silent, kRate, louder(3.0));
    CHECK(a.quality == MatchQuality::Unavailable);
    CHECK_FALSE(a.canCompare());
    CHECK(a.label.find("silent") != std::string::npos);
    CHECK(matchFromEvidence(-std::numeric_limits<double>::infinity(), louder(3.0)).quality == MatchQuality::Unavailable);
    CHECK(matchByRendering({}, {}, kRate, louder(3.0)).quality == MatchQuality::Unavailable);
    PreparationSettings bad;
    bad.peakControlDb = 9.0;
    CHECK(matchFromEvidence(-14.0, bad).quality == MatchQuality::Unavailable);

    LoudnessMatchedAudition audition;
    audition.prepare(kRate);
    REQUIRE(audition.configure(louder(3.0), unavailableMatch("not analysed")));
    audition.select(AuditionPath::Prepared);
    CHECK(audition.selected() == AuditionPath::Original); // refused, not shown at unequal levels
}

TEST_CASE("Original passes bit-exact; Prepared is level-matched", "[audition]")
{
    const auto x = sine(1000.0, -18.0, 4.0);
    const auto s = louder(6.0);
    const auto match = matchByRendering(x, x, kRate, s);

    LoudnessMatchedAudition audition;
    audition.prepare(kRate);
    REQUIRE(audition.configure(s, match));

    auto l = x, r = x;
    play(audition, l, r);
    CHECK(l == x); // Original: untouched
    CHECK(r == x);

    audition.select(AuditionPath::Prepared);
    l = x;
    r = x;
    play(audition, l, r);
    // after the 20 ms crossfade the programme is at the original's loudness
    CHECK(lufsOf(l, r, 24000) == Approx(lufsOf(x, x, 24000)).margin(0.1));
}

TEST_CASE("switching crossfades: no step, however often it is toggled", "[audition]")
{
    // a signal on which the two paths differ a lot: constant 0.25 original, +6 dB gain with a loudness match
    const auto s = louder(6.0);
    const auto match = matchFromEvidence(-20.0, s); // approximate match is enough here: -6 dB on the prepared path
    LoudnessMatchedAudition audition;
    audition.prepare(kRate);
    REQUIRE(audition.configure(s, match));
    std::vector<float> l(48000, 0.25f), r(48000, 0.25f);

    // first let the graph's own fade-in finish
    audition.select(AuditionPath::Prepared);
    play(audition, l, r);

    // toggle every 7 ms (shorter than the 20 ms fade) for a second
    std::vector<float> outL(96000), outR(96000);
    for (std::size_t at = 0, k = 0; at < outL.size(); at += 336, ++k)
    {
        audition.select(k % 2 == 0 ? AuditionPath::Original : AuditionPath::Prepared);
        const auto n = static_cast<int>(std::min<std::size_t>(336, outL.size() - at));
        std::fill(outL.begin() + static_cast<long>(at), outL.begin() + static_cast<long>(at) + n, 0.25f);
        std::fill(outR.begin() + static_cast<long>(at), outR.begin() + static_cast<long>(at) + n, 0.25f);
        audition.process(outL.data() + at, outR.data() + at, n);
    }
    float biggest = 0.0f;
    for (std::size_t i = 1; i < outL.size(); ++i)
    {
        REQUIRE(std::isfinite(outL[i]));
        biggest = std::max(biggest, std::abs(outL[i] - outL[i - 1]));
    }
    CHECK(biggest < 0.002f); // the paths themselves differ by 0 here (matched), so any step would be a switching click
}

TEST_CASE("a click-free toggle between genuinely different paths", "[audition]")
{
    PreparationSettings s;
    s.toneTiltDb = 6.0; // the two paths differ in tone, not in level
    const auto x = sine(100.0, -12.0, 2.0);
    const auto match = matchByRendering(x, x, kRate, s);
    REQUIRE(match.canCompare());
    LoudnessMatchedAudition audition;
    audition.prepare(kRate);
    REQUIRE(audition.configure(s, match));
    auto l = sine(100.0, -12.0, 4.0), r = l;
    float biggest = 0.0f, last = 0.0f;
    for (std::size_t at = 0, k = 0; at < l.size(); at += 480, ++k)
    {
        audition.select(k % 5 < 2 ? AuditionPath::Original : AuditionPath::Prepared);
        audition.process(l.data() + at, r.data() + at, 480);
        for (std::size_t i = at; i < at + 480; ++i)
        {
            if (i > 0)
                biggest = std::max(biggest, std::abs(l[i] - last));
            last = l[i];
        }
    }
    // a 100 Hz sine at -12 dBFS moves at most about 0.0033 per sample; a click would be far more
    CHECK(biggest < 0.01f);
}

TEST_CASE("the original path is delayed by the prepared latency, so the paths line up", "[audition]")
{
    PreparationSettings neutral;
    const auto match = matchFromEvidence(-14.0, neutral);
    LoudnessMatchedAudition audition;
    audition.prepare(kRate);
    REQUIRE(audition.configure(neutral, match));
    CHECK(audition.latencySamples() == 0); // every stage is zero-latency today
    CHECK(audition.setPreparedLatency(120));
    CHECK_FALSE(audition.setPreparedLatency(-1));
    CHECK_FALSE(audition.setPreparedLatency(LoudnessMatchedAudition::kMaxLatency + 1));

    std::vector<float> l(2000, 0.0f), r(2000, 0.0f);
    l[500] = r[500] = 1.0f; // an impulse on the original
    play(audition, l, r, 100);
    std::size_t at = 0;
    for (std::size_t i = 0; i < l.size(); ++i)
        if (l[i] > 0.5f)
            at = i;
    CHECK(at == 620); // delayed by exactly 120 samples
}

TEST_CASE("with zero latency the impulse of both paths sits in the same place", "[audition]")
{
    PreparationSettings s;
    s.subsonicFilter = true; // an IIR with no look-ahead: the main peak stays on the impulse
    const auto match = matchFromEvidence(-14.0, s);
    LoudnessMatchedAudition audition;
    audition.prepare(kRate);
    REQUIRE(audition.configure(s, match));
    for (auto path : {AuditionPath::Original, AuditionPath::Prepared})
    {
        audition.select(path);
        std::vector<float> l(48000, 0.0f), r(48000, 0.0f);
        play(audition, l, r); // settle the fade
        l.assign(2000, 0.0f);
        r.assign(2000, 0.0f);
        l[700] = r[700] = 1.0f;
        play(audition, l, r, 100);
        std::size_t at = 0;
        float best = 0.0f;
        for (std::size_t i = 0; i < l.size(); ++i)
            if (std::abs(l[i]) > best)
            {
                best = std::abs(l[i]);
                at = i;
            }
        CHECK(at == 700);
    }
}

TEST_CASE("repeated toggles and reconfigurations stay finite and bounded", "[audition]")
{
    LoudnessMatchedAudition audition;
    audition.prepare(kRate);
    auto l = sine(440.0, -6.0, 3.0), r = l;
    for (std::size_t at = 0, k = 0; at < l.size(); at += 64, ++k)
    {
        PreparationSettings s;
        s.gainDb = static_cast<double>(static_cast<int>(k % 13) - 6);
        s.glueAmount = (k % 3) * 0.3;
        REQUIRE(audition.configure(s, matchFromEvidence(-14.0, s)));
        audition.select(k % 2 == 0 ? AuditionPath::Original : AuditionPath::Prepared);
        audition.process(l.data() + at, r.data() + at, static_cast<int>(std::min<std::size_t>(64, l.size() - at)));
    }
    for (std::size_t i = 0; i < l.size(); ++i)
    {
        REQUIRE(std::isfinite(l[i]));
        REQUIRE(std::abs(l[i]) < 4.0f);
    }
}

TEST_CASE("large blocks are handled in pieces", "[audition]")
{
    LoudnessMatchedAudition audition;
    audition.prepare(kRate);
    REQUIRE(audition.configure(PreparationSettings{}, matchFromEvidence(-14.0, PreparationSettings{})));
    auto l = sine(440.0, -6.0, 1.0), r = l;
    const auto before = l;
    audition.process(l.data(), r.data(), static_cast<int>(l.size())); // 48000 frames in one call
    CHECK(l == before);
}

TEST_CASE("audition processing does not allocate", "[audition][realtime]")
{
    PreparationSettings s;
    s.gainDb = 3.0;
    s.glueAmount = 0.5;
    LoudnessMatchedAudition audition;
    audition.prepare(kRate);
    REQUIRE(audition.configure(s, matchFromEvidence(-14.0, s)));
    audition.setPreparedLatency(32);
    auto l = sine(440.0, -6.0, 0.5), r = l;

    reeltease_test::allocations = 0;
    reeltease_test::countAllocations = true;
    for (int i = 0; i < 40; ++i)
    {
        audition.select(i % 2 == 0 ? AuditionPath::Prepared : AuditionPath::Original);
        audition.process(l.data(), r.data(), 480);
    }
    reeltease_test::countAllocations = false;
    CHECK(reeltease_test::allocations.load() == 0);
}
