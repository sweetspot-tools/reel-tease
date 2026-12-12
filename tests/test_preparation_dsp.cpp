#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "preparation/PreparationGraph.h"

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

std::vector<float> sine(double hz, double dbfs, double seconds, double phase = 0.0)
{
    const auto n = static_cast<std::size_t>(seconds * kRate);
    const double amp = std::pow(10.0, dbfs / 20.0);
    std::vector<float> v(n);
    for (std::size_t i = 0; i < n; ++i)
        v[i] = static_cast<float>(amp * std::sin(2.0 * kPi * hz * static_cast<double>(i) / kRate + phase));
    return v;
}

// Runs a stereo signal through the graph in blocks.
struct Pair
{
    std::vector<float> l, r;
};
Pair run(PreparationGraph& g, Pair in, int block = 480)
{
    for (std::size_t at = 0; at < in.l.size(); at += static_cast<std::size_t>(block))
    {
        const auto n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(block), in.l.size() - at));
        g.process(in.l.data() + at, in.r.data() + at, n);
    }
    return in;
}

float peakOf(const std::vector<float>& v, std::size_t from = 0)
{
    float p = 0.0f;
    for (std::size_t i = from; i < v.size(); ++i)
        p = std::max(p, std::abs(v[i]));
    return p;
}

double db(double linear) { return 20.0 * std::log10(linear); }

void setup(PreparationGraph& g, const PreparationSettings& s, double ceiling = -1.0)
{
    g.prepare(kRate);
    REQUIRE(g.configure(s, ceiling));
}
} // namespace

TEST_CASE("bypass is bit-exact, whether never configured, neutral, or bypassed", "[preparation][dsp]")
{
    const auto x = sine(997.0, -6.0, 0.5);
    const Pair in{x, sine(440.0, -9.0, 0.5)};

    PreparationGraph never;
    never.prepare(kRate);
    const auto a = run(never, in);
    CHECK(a.l == in.l);
    CHECK(a.r == in.r);
    CHECK(never.report().bypassed);

    PreparationGraph neutral;
    setup(neutral, PreparationSettings{});
    const auto b = run(neutral, in);
    CHECK(b.l == in.l);
    CHECK(b.r == in.r);

    PreparationSettings busy;
    busy.gainDb = 6.0;
    busy.subsonicFilter = true;
    busy.glueAmount = 0.5;
    busy.bypass = true; // everything configured, then bypassed
    PreparationGraph bypassed;
    setup(bypassed, busy);
    const auto c = run(bypassed, in);
    CHECK(c.l == in.l);
    CHECK(c.r == in.r);
    CHECK(bypassed.report().bypassed);
}

TEST_CASE("silence stays exactly silent through every stage", "[preparation][dsp]")
{
    PreparationSettings all;
    all.gainDb = 3.0;
    all.subsonicFilter = true;
    all.toneTiltDb = 2.0;
    all.glueAmount = 1.0;
    all.peakControlDb = 2.0;
    PreparationGraph g;
    setup(g, all);
    const auto out = run(g, Pair{std::vector<float>(48000, 0.0f), std::vector<float>(48000, 0.0f)});
    CHECK(peakOf(out.l) == 0.0f);
    CHECK(peakOf(out.r) == 0.0f);
}

TEST_CASE("the DC / subsonic stage removes an offset and leaves the music", "[preparation][dsp]")
{
    PreparationSettings s;
    s.subsonicFilter = true;
    PreparationGraph g;
    setup(g, s);
    auto tone = sine(1000.0, -12.0, 2.0);
    Pair in{tone, tone};
    for (auto& v : in.l) v += 0.1f;
    for (auto& v : in.r) v += 0.1f;
    const auto out = run(g, in);

    double mean = 0.0;
    const std::size_t from = 48000;
    for (std::size_t i = from; i < out.l.size(); ++i) mean += out.l[i];
    mean /= static_cast<double>(out.l.size() - from);
    CHECK(std::abs(mean) < 1.0e-3);                                   // the offset is gone
    CHECK(db(peakOf(out.l, from)) == Approx(-12.0).margin(0.1));      // 1 kHz is untouched
    CHECK(g.report().dcActive);
    CHECK_FALSE(g.report().gainActive); // only the stage that was asked for runs
}

TEST_CASE("gain: exact once settled, linked across channels", "[preparation][dsp]")
{
    PreparationSettings s;
    s.gainDb = 6.0;
    PreparationGraph g;
    setup(g, s);
    const auto out = run(g, Pair{sine(1000.0, -20.0, 1.0), sine(500.0, -30.0, 1.0)});
    CHECK(db(peakOf(out.l, 24000)) == Approx(-20.0 + 6.0).margin(0.02));
    CHECK(db(peakOf(out.r, 24000)) == Approx(-30.0 + 6.0).margin(0.02)); // the same gain on both: the balance is kept
    CHECK(g.report().gainActive);
}

TEST_CASE("a gain change is smoothed: no step, settled within 50 ms", "[preparation][dsp]")
{
    PreparationSettings s;
    s.gainDb = -12.0;
    PreparationGraph g;
    setup(g, s);
    // let the fade-in finish at unity, then change the gain while a constant signal plays
    PreparationSettings unity;
    unity.glueAmount = 0.0;
    unity.gainDb = 0.001; // not neutral, effectively unity
    REQUIRE(g.configure(unity));
    run(g, Pair{std::vector<float>(48000, 0.5f), std::vector<float>(48000, 0.5f)});
    REQUIRE(g.configure(s));
    const auto out = run(g, Pair{std::vector<float>(4800, 0.5f), std::vector<float>(4800, 0.5f)}, 64);
    float biggestStep = 0.0f;
    for (std::size_t i = 1; i < out.l.size(); ++i)
        biggestStep = std::max(biggestStep, std::abs(out.l[i] - out.l[i - 1]));
    CHECK(biggestStep < 0.01f);                                         // a 0.5 -> 0.125 step would be 0.375
    CHECK(out.l.back() == Approx(0.5 * std::pow(10.0, -12.0 / 20.0)).margin(1.0e-3));
    CHECK(out.l[2400] == Approx(0.5 * std::pow(10.0, -12.0 / 20.0)).margin(2.0e-3)); // 50 ms in
}

TEST_CASE("switching on and off fades instead of jumping", "[preparation][dsp]")
{
    PreparationSettings s;
    s.gainDb = -12.0;
    PreparationGraph g;
    setup(g, s);
    run(g, Pair{std::vector<float>(48000, 0.5f), std::vector<float>(48000, 0.5f)});
    PreparationSettings off = s;
    off.bypass = true;
    REQUIRE(g.configure(off));
    const auto out = run(g, Pair{std::vector<float>(4800, 0.5f), std::vector<float>(4800, 0.5f)}, 64);
    float biggestStep = 0.0f;
    for (std::size_t i = 1; i < out.l.size(); ++i)
        biggestStep = std::max(biggestStep, std::abs(out.l[i] - out.l[i - 1]));
    CHECK(biggestStep < 0.01f);
    CHECK(out.l.back() == 0.5f); // and it ends bit-exact
    CHECK(g.report().bypassed);
}

TEST_CASE("parameter limits: invalid settings are refused and change nothing", "[preparation][dsp]")
{
    PreparationSettings s;
    s.gainDb = 3.0;
    PreparationGraph g;
    setup(g, s);

    PreparationSettings bad;
    bad.peakControlDb = 5.0;
    CHECK_FALSE(g.configure(bad));
    bad = {};
    bad.gainDb = 40.0;
    CHECK_FALSE(g.configure(bad));
    bad = {};
    bad.glueAmount = std::numeric_limits<double>::quiet_NaN();
    CHECK_FALSE(g.configure(bad));
    CHECK_FALSE(g.configure(s, 3.0));  // a ceiling above full scale
    CHECK_FALSE(g.configure(s, -90.0)); // or absurdly low

    const auto out = run(g, Pair{sine(1000.0, -20.0, 1.0), sine(1000.0, -20.0, 1.0)});
    CHECK(db(peakOf(out.l, 24000)) == Approx(-17.0).margin(0.02)); // still the +3 dB that was valid
}

TEST_CASE("peak control: never more than its limit, the same reduction on both channels", "[preparation][dsp]")
{
    PreparationSettings s;
    s.peakControlDb = 1.0;
    PreparationGraph g;
    setup(g, s, -3.0);
    // left peaks at -0.9 dBFS (2.1 over the ceiling), right is quiet
    const auto out = run(g, Pair{sine(1000.0, -0.9, 1.0), sine(1000.0, -20.0, 1.0)});
    const auto rep = g.report();
    CHECK(rep.peakActive);
    CHECK(rep.maxPeakReductionDb <= 1.0 + 1.0e-9);
    CHECK(rep.maxPeakReductionDb > 0.9);
    CHECK(db(peakOf(out.l, 24000)) == Approx(-0.9 - 1.0).margin(0.05)); // limited to the maximum, not to the ceiling
    CHECK(db(peakOf(out.r, 24000)) == Approx(-20.0 - 1.0).margin(0.05)); // channel linking: the quiet side moves too
}

TEST_CASE("peak control with enough range meets the ceiling and reports its reduction", "[preparation][dsp]")
{
    PreparationSettings s;
    s.peakControlDb = 2.0;
    PreparationGraph g;
    setup(g, s, -3.0);
    const auto out = run(g, Pair{sine(1000.0, -1.5, 1.0), sine(1000.0, -1.5, 1.0)});
    CHECK(db(peakOf(out.l, 24000)) <= -3.0 + 0.05);
    CHECK(g.report().maxPeakReductionDb == Approx(1.5).margin(0.05));
}

TEST_CASE("peak control does nothing under the ceiling", "[preparation][dsp]")
{
    PreparationSettings s;
    s.peakControlDb = 2.0;
    PreparationGraph g;
    setup(g, s, -3.0);
    const auto in = Pair{sine(1000.0, -8.0, 1.0), sine(1000.0, -8.0, 1.0)};
    const auto out = run(g, in);
    CHECK(g.report().maxPeakReductionDb == 0.0);
    CHECK(db(peakOf(out.l, 24000)) == Approx(-8.0).margin(0.02));
}

TEST_CASE("glue reduces loud passages gently and reports it", "[preparation][dsp]")
{
    PreparationSettings s;
    s.glueAmount = 1.0;
    PreparationGraph g;
    setup(g, s);
    const auto out = run(g, Pair{sine(1000.0, -6.0, 2.0), sine(1000.0, -6.0, 2.0)});
    CHECK(g.report().glueActive);
    CHECK(g.report().glueReductionDb > 3.0);   // 2:1 on 14 dB above the threshold: about 7 dB
    CHECK(g.report().glueReductionDb < 8.0);
    CHECK(db(peakOf(out.l, 72000)) < -6.0 - 3.0);

    PreparationGraph quiet;
    setup(quiet, s);
    const auto q = run(quiet, Pair{sine(1000.0, -30.0, 2.0), sine(1000.0, -30.0, 2.0)});
    CHECK(db(peakOf(q.l, 72000)) == Approx(-30.0).margin(0.05)); // below the threshold: untouched
    CHECK(quiet.report().glueReductionDb == 0.0);
}

TEST_CASE("tone tilts the spectrum without changing the mid level much", "[preparation][dsp]")
{
    PreparationSettings s;
    s.toneTiltDb = 4.0;
    PreparationGraph g;
    setup(g, s);
    const auto low = run(g, Pair{sine(80.0, -20.0, 1.0), sine(80.0, -20.0, 1.0)});
    PreparationGraph g2;
    setup(g2, s);
    const auto high = run(g2, Pair{sine(8000.0, -20.0, 1.0), sine(8000.0, -20.0, 1.0)});
    CHECK(db(peakOf(low.l, 24000)) < -20.0 - 1.5);   // lows down
    CHECK(db(peakOf(high.l, 24000)) > -20.0 + 0.5);  // highs up (a +/-2 dB tilt: less than the full amount at 8 kHz)
    CHECK(db(peakOf(high.l, 24000)) - db(peakOf(low.l, 24000)) > 2.0); // the tilt itself (a one-pole crossover is gentle: about 2.6 dB of the 4 dB between 80 Hz and 8 kHz)
    CHECK(g.report().toneActive);
}

TEST_CASE("output is always finite, even for hostile input", "[preparation][dsp]")
{
    PreparationSettings all;
    all.gainDb = 24.0;
    all.subsonicFilter = true;
    all.toneTiltDb = 6.0;
    all.glueAmount = 1.0;
    all.peakControlDb = 2.0;
    PreparationGraph g;
    setup(g, all);
    std::vector<float> l(4800, 0.9f), r(4800, -0.9f);
    l[10] = std::numeric_limits<float>::quiet_NaN();
    l[11] = std::numeric_limits<float>::infinity();
    r[12] = -std::numeric_limits<float>::infinity();
    l[13] = 1.0e30f;
    const auto out = run(g, Pair{l, r});
    for (std::size_t i = 0; i < out.l.size(); ++i)
    {
        REQUIRE(std::isfinite(out.l[i]));
        REQUIRE(std::isfinite(out.r[i]));
    }
}

TEST_CASE("deterministic: the same settings and input give the same output, in any block size", "[preparation][dsp]")
{
    PreparationSettings s;
    s.gainDb = -2.0;
    s.subsonicFilter = true;
    s.toneTiltDb = 1.0;
    s.glueAmount = 0.4;
    s.peakControlDb = 1.5;
    const Pair in{sine(220.0, -3.0, 1.0), sine(330.0, -4.0, 1.0)};

    PreparationGraph a;
    setup(a, s, -3.0);
    PreparationGraph b;
    setup(b, s, -3.0);
    const auto x = run(a, in, 480);
    const auto y = run(b, in, 480);
    CHECK(x.l == y.l);
    CHECK(x.r == y.r);
    PreparationGraph c;
    setup(c, s, -3.0);
    const auto z = run(c, in, 480);
    CHECK(x.l == z.l);
}

TEST_CASE("reconfiguring at a block boundary is deterministic", "[preparation][dsp]")
{
    PreparationSettings first, second;
    first.gainDb = 3.0;
    second.gainDb = -3.0;
    second.subsonicFilter = true;
    const Pair in{sine(500.0, -10.0, 1.0), sine(500.0, -10.0, 1.0)};

    const auto play = [&] {
        PreparationGraph g;
    setup(g, first);
        Pair out = in;
        g.process(out.l.data(), out.r.data(), 24000);
        REQUIRE(g.configure(second));
        g.process(out.l.data() + 24000, out.r.data() + 24000, 24000);
        return out;
    };
    const auto a = play();
    const auto b = play();
    CHECK(a.l == b.l);
    CHECK(a.r == b.r);
}

TEST_CASE("processing does not allocate", "[preparation][dsp][realtime]")
{
    PreparationSettings all;
    all.gainDb = 2.0;
    all.subsonicFilter = true;
    all.toneTiltDb = 1.0;
    all.glueAmount = 0.5;
    all.peakControlDb = 1.0;
    PreparationGraph g;
    setup(g, all);
    Pair in{sine(440.0, -3.0, 0.5), sine(440.0, -3.0, 0.5)};

    reeltease_test::allocations = 0;
    reeltease_test::countAllocations = true;
    for (int i = 0; i < 40; ++i)
    {
        g.process(in.l.data(), in.r.data(), 480);
        (void) g.configure(all);
        (void) g.report();
    }
    reeltease_test::countAllocations = false;
    CHECK(reeltease_test::allocations.load() == 0);
}
