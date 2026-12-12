#include <cmath>
#include <random>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "TwoHeadSession.h"

using namespace reeltease::calibration;
using Catch::Approx;

namespace
{
struct Stereo { std::vector<float> l, r; };

std::vector<float> resample(const std::vector<float>& x, double speed)
{
    std::vector<float> out(static_cast<std::size_t>(static_cast<double>(x.size()) / speed));
    for (std::size_t k = 0; k < out.size(); ++k)
    {
        const double p = static_cast<double>(k) * speed;
        const auto i = static_cast<std::size_t>(p);
        const double f = p - static_cast<double>(i);
        out[k] = i + 1 < x.size() ? static_cast<float>(x[i] * (1.0 - f) + x[i + 1] * f) : 0.0f;
    }
    return out;
}

// What a rewound tape plays back: leading silence, the sequence at some speed, a tail, tape hiss, a saturating level.
Stereo playback(const CalibrationSequence& s, double speed = 1.0, std::int64_t lead = 30000, double hissDbfs = -75.0,
                double satDbfs = 0.0, double gainDb = -3.0, double cutAtFraction = 1.0)
{
    std::vector<float> l(static_cast<std::size_t>(s.totalSamples)), r(l.size());
    render(s, 0, s.totalSamples, l.data(), r.data());
    const double g = std::pow(10.0, gainDb / 20.0);
    const double sat = satDbfs < 0.0 ? std::pow(10.0, satDbfs / 20.0) : 0.0;
    for (std::size_t i = 0; i < l.size(); ++i)
    {
        l[i] = static_cast<float>(sat > 0.0 ? sat * std::tanh(l[i] * g / sat) : l[i] * g);
        r[i] = static_cast<float>(sat > 0.0 ? sat * std::tanh(r[i] * g / sat) : r[i] * g);
    }
    if (speed != 1.0)
    {
        l = resample(l, speed);
        r = resample(r, speed);
    }
    const auto keep = static_cast<std::size_t>(static_cast<double>(l.size()) * cutAtFraction);
    Stereo o{std::vector<float>(static_cast<std::size_t>(lead) + keep + 30000), std::vector<float>(static_cast<std::size_t>(lead) + keep + 30000)};
    std::mt19937 rng(5);
    std::normal_distribution<double> noise(0.0, std::pow(10.0, hissDbfs / 20.0));
    for (std::size_t i = 0; i < keep; ++i)
    {
        o.l[static_cast<std::size_t>(lead) + i] = l[i];
        o.r[static_cast<std::size_t>(lead) + i] = r[i];
    }
    for (std::size_t i = 0; i < o.l.size(); ++i)
    {
        o.l[i] += static_cast<float>(noise(rng));
        o.r[i] += static_cast<float>(noise(rng));
    }
    return o;
}
} // namespace

TEST_CASE("a clean playback is recognised, aligned and analysed", "[calibration][two-head]")
{
    TwoHeadSession session;
    const auto cap = playback(session.sequence());
    const auto v = session.conclude(cap.l, cap.r);
    REQUIRE(v.quality == Quality::Ok);
    CHECK(v.recognition.recognised);
    CHECK(v.recognition.complete);
    CHECK(v.recognition.markerVariant == 0);
    CHECK(v.speedErrorPercent == Approx(0.0).margin(0.01));
    CHECK(v.analysis.loopback.left.gainDb == Approx(-3.0).margin(0.2));
    REQUIRE(v.marginDb.has_value());
    CHECK(*v.marginDb >= 30.0);
    CHECK_FALSE(v.saturated);
}

TEST_CASE("a small tape speed error is reported and corrected for", "[calibration][two-head]")
{
    TwoHeadSession session;
    for (double speed : {0.99, 1.012})
    {
        const auto cap = playback(session.sequence(), speed);
        const auto v = session.conclude(cap.l, cap.r);
        INFO("speed " << speed);
        REQUIRE(v.quality == Quality::Ok);
        CHECK(v.speedErrorPercent == Approx((speed - 1.0) * 100.0).margin(0.1));
        CHECK(v.analysis.loopback.left.gainDb == Approx(-3.0).margin(0.4)); // the tones still line up
    }
}

TEST_CASE("a speed error beyond the limit is refused, not corrected", "[calibration][two-head]")
{
    TwoHeadSession session;
    const auto cap = playback(session.sequence(), 1.05);
    const auto v = session.conclude(cap.l, cap.r);
    CHECK(v.quality == Quality::Inconclusive);
    CHECK(v.message.find("speed") != std::string::npos);
    CHECK_FALSE(v.marginDb.has_value());
}

TEST_CASE("a capture cut before the end marker is inconclusive and says so", "[calibration][two-head]")
{
    TwoHeadSession session;
    const auto cap = playback(session.sequence(), 1.0, 30000, -75.0, 0.0, -3.0, 0.7);
    const auto v = session.conclude(cap.l, cap.r);
    CHECK(v.recognition.recognised);
    CHECK_FALSE(v.recognition.complete);
    CHECK(v.quality == Quality::Inconclusive);
    CHECK(v.message.find("end marker") != std::string::npos);
}

TEST_CASE("a capture of another session's sequence is not accepted", "[calibration][two-head]")
{
    SequenceOptions other;
    other.markerVariant = 4;
    TwoHeadSession mine; // variant 0
    TwoHeadSession theirs(other);
    const auto cap = playback(theirs.sequence());
    const auto v = mine.conclude(cap.l, cap.r);
    CHECK(v.recognition.markerVariant == 4);
    CHECK(v.quality == Quality::Inconclusive);
    CHECK(v.message.find("different") != std::string::npos);
    CHECK(theirs.conclude(cap.l, cap.r).quality == Quality::Ok);
}

TEST_CASE("noise or silence is not a sequence", "[calibration][two-head]")
{
    TwoHeadSession session;
    std::mt19937 rng(8);
    std::normal_distribution<float> n(0.0f, 0.02f);
    std::vector<float> a(500000), b(500000);
    for (auto& x : a) x = n(rng);
    for (auto& x : b) x = n(rng);
    CHECK(session.conclude(a, b).quality == Quality::NoSignal);
    CHECK(session.conclude({}, {}).quality == Quality::NoSignal);
    CHECK(session.conclude(std::vector<float>(100000), std::vector<float>(100000)).quality == Quality::NoSignal);
}

TEST_CASE("tape saturation on a two-head playback shows in the margin", "[calibration][two-head]")
{
    TwoHeadSession session;
    const auto cap = playback(session.sequence(), 1.0, 30000, -75.0, -18.0);
    const auto v = session.conclude(cap.l, cap.r);
    REQUIRE(v.quality == Quality::Ok);
    CHECK(v.saturated);
    REQUIRE(v.marginDb.has_value());
    CHECK(*v.marginDb < 30.0);
}

TEST_CASE("heavy hiss makes the playback inconclusive", "[calibration][two-head]")
{
    TwoHeadSession session;
    const auto cap = playback(session.sequence(), 1.0, 30000, -45.0, 0.0, -3.0);
    const auto v = session.conclude(cap.l, cap.r);
    CHECK(v.quality != Quality::Ok);
    CHECK_FALSE(v.marginDb.has_value());
}

TEST_CASE("speed correction keeps the length sensible and leaves unity alone", "[calibration][two-head]")
{
    std::vector<float> x(10000, 0.5f);
    CHECK(correctSpeed(x, 100, 1.0) == x);
    const auto y = correctSpeed(x, 100, 1.02);
    CHECK(y.size() > x.size()); // a fast tape squeezed the sequence: it is stretched back
    CHECK(y.size() < x.size() + 400);
    CHECK(correctSpeed(x, 100, 5.0) == x); // out of range: untouched
    CHECK(correctSpeed({}, 0, 1.0).empty());
}
