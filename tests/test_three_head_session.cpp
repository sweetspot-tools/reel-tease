#include <cmath>
#include <random>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ThreeHeadSession.h"

using namespace reeltease::calibration;
using Catch::Approx;

namespace
{
// A tape-like path: delay, gain, soft saturation above a threshold, a one-pole low-pass, and noise.
struct Tape
{
    std::int64_t delay = 3000;
    double gainDb = -2.0;
    double satThresholdDbfs = 0.0; // >=0: no saturation
    double lowpassHz = 0.0;        // 0: none
    double noiseDbfs = -200.0;
    bool swap = false;
    bool invertRight = false;
    double rightGainDb = 0.0;
};

struct Stereo { std::vector<float> l, r; };

Stereo play(const CalibrationSequence& s, const Tape& t)
{
    std::vector<float> l(static_cast<std::size_t>(s.totalSamples)), r(l.size());
    render(s, 0, s.totalSamples, l.data(), r.data());
    const auto n = l.size() + static_cast<std::size_t>(t.delay) + 20000;
    Stereo o{std::vector<float>(n), std::vector<float>(n)};
    std::mt19937 rng(11);
    std::normal_distribution<double> noise(0.0, std::pow(10.0, t.noiseDbfs / 20.0));
    const double g = std::pow(10.0, t.gainDb / 20.0);
    const double sat = t.satThresholdDbfs < 0.0 ? std::pow(10.0, t.satThresholdDbfs / 20.0) : 0.0;
    const double a = t.lowpassHz > 0.0 ? std::exp(-2.0 * 3.14159265358979 * t.lowpassHz / s.options.sampleRate) : 0.0;
    double zl = 0.0, zr = 0.0;
    const auto shape = [&](double x) { return sat > 0.0 ? sat * std::tanh(x / sat) : x; };
    for (std::size_t i = 0; i < l.size(); ++i)
    {
        double x = shape(l[i] * g), y = shape(r[i] * g * std::pow(10.0, t.rightGainDb / 20.0)) * (t.invertRight ? -1.0 : 1.0);
        if (t.lowpassHz > 0.0)
        {
            zl = (1.0 - a) * x + a * zl;
            zr = (1.0 - a) * y + a * zr;
            x = zl;
            y = zr;
        }
        const auto k = i + static_cast<std::size_t>(t.delay);
        (t.swap ? o.r : o.l)[k] = static_cast<float>(x);
        (t.swap ? o.l : o.r)[k] = static_cast<float>(y);
    }
    if (t.noiseDbfs > -150.0)
        for (std::size_t i = 0; i < n; ++i)
        {
            o.l[i] += static_cast<float>(noise(rng));
            o.r[i] += static_cast<float>(noise(rng));
        }
    return o;
}
} // namespace

TEST_CASE("THD of a clean sine is near zero and of a clipped one is large", "[calibration][three-head]")
{
    std::vector<float> clean(48000), clipped(48000);
    for (std::size_t i = 0; i < clean.size(); ++i)
    {
        const double x = 0.5 * std::sin(2.0 * 3.14159265358979 * 1000.0 * static_cast<double>(i) / 48000.0);
        clean[i] = static_cast<float>(x);
        clipped[i] = static_cast<float>(std::clamp(x * 3.0, -0.5, 0.5));
    }
    CHECK(thdPercent(clean, 0, 48000, 1000.0, 48000.0) < 0.1);
    CHECK(thdPercent(clipped, 0, 48000, 1000.0, 48000.0) > 10.0);
    CHECK(thdPercent(clean, -5, 100, 1000.0, 48000.0) == Approx(0.0));
}

TEST_CASE("a clean return: no saturation in range, full margin, flat response", "[calibration][three-head]")
{
    ThreeHeadSession session;
    const auto cap = play(session.sequence(), Tape{});
    const auto v = session.conclude(cap.l, cap.r);
    REQUIRE(v.quality == Quality::Ok);
    CHECK_FALSE(v.saturated);
    REQUIRE(v.marginDb.has_value());
    CHECK(*v.marginDb >= 30.0); // from the -40 dBFS start up to the -7 dBFS last step
    CHECK(v.analysis.left.thdPercent < 0.5);
    CHECK(v.balanceOk);
    CHECK(v.notes.empty());
    REQUIRE(v.analysis.left.response.size() >= 8);
    for (const auto& p : v.analysis.left.response)
        CHECK(std::abs(p.dbRelative) < 1.0);
}

TEST_CASE("saturation is found at the first step that compresses, and the margin follows", "[calibration][three-head]")
{
    ThreeHeadSession session;
    Tape t;
    t.satThresholdDbfs = -16.0; // tanh knee at -16 dBFS
    const auto cap = play(session.sequence(), t);
    const auto v = session.conclude(cap.l, cap.r);
    REQUIRE(v.quality == Quality::Ok);
    CHECK(v.saturated);
    REQUIRE(v.analysis.left.saturationLevelDbfs.has_value());
    CHECK(*v.analysis.left.saturationLevelDbfs > -28.0);
    CHECK(*v.analysis.left.saturationLevelDbfs < -10.0);
    REQUIRE(v.marginDb.has_value());
    CHECK(*v.marginDb < 30.0);
    CHECK(*v.marginDb == Approx(*v.analysis.left.saturationLevelDbfs - (-40.0)).margin(0.01));
}

TEST_CASE("a rolled-off high end shows in the response", "[calibration][three-head]")
{
    ThreeHeadSession session;
    Tape t;
    t.lowpassHz = 6000.0;
    const auto cap = play(session.sequence(), t);
    const auto v = session.conclude(cap.l, cap.r);
    REQUIRE(v.quality == Quality::Ok);
    double at12k = 0.0, at500 = 0.0;
    for (const auto& p : v.analysis.left.response)
    {
        if (p.hz == 12500.0) at12k = p.dbRelative;
        if (p.hz == 500.0) at500 = p.dbRelative;
    }
    CHECK(at12k < -4.0);
    CHECK(std::abs(at500) < 1.0);
}

TEST_CASE("swap, inversion and imbalance are reported as notes", "[calibration][three-head]")
{
    ThreeHeadSession session;
    Tape t;
    t.swap = true;
    t.invertRight = true;
    t.rightGainDb = -4.0;
    const auto cap = play(session.sequence(), t);
    const auto v = session.conclude(cap.l, cap.r);
    REQUIRE(v.quality == Quality::Ok);
    CHECK_FALSE(v.balanceOk);
    CHECK(v.notes.size() == 3);
}

TEST_CASE("too much noise gives an inconclusive verdict with no figures", "[calibration][three-head]")
{
    ThreeHeadSession session;
    Tape t;
    t.noiseDbfs = -48.0; // the -40 dBFS reference tone is barely above it
    const auto cap = play(session.sequence(), t);
    const auto v = session.conclude(cap.l, cap.r);
    CHECK(v.quality == Quality::Inconclusive);
    CHECK(v.message.find("noisy") != std::string::npos);
    CHECK_FALSE(v.marginDb.has_value());
    CHECK(v.analysis.left.response.empty());
    CHECK_FALSE(v.analysis.left.saturationLevelDbfs.has_value());
}

TEST_CASE("a capture without the sequence is reported, with nothing measured", "[calibration][three-head]")
{
    ThreeHeadSession session;
    std::mt19937 rng(2);
    std::normal_distribution<float> n(0.0f, 0.01f);
    std::vector<float> a(300000), b(300000);
    for (auto& x : a) x = n(rng);
    for (auto& x : b) x = n(rng);
    const auto v = session.conclude(a, b);
    CHECK(v.quality == Quality::NoSignal);
    CHECK_FALSE(v.marginDb.has_value());
}
