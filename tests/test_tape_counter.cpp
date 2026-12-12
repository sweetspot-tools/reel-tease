#include <cmath>

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "TapeCounter.h"

using namespace reeltease::calibration;
using Catch::Approx;

namespace
{
// A deck whose counter follows the hub model: counter = 20 * (sqrt(t + 300) - sqrt(300))
double hub(double t) { return 20.0 * (std::sqrt(t + 300.0) - std::sqrt(300.0)); }

std::vector<CounterPoint> hubPoints(std::initializer_list<double> times)
{
    std::vector<CounterPoint> p;
    for (double t : times) p.push_back({t, hub(t)});
    return p;
}

TapeCounterModel must(std::vector<CounterPoint> p)
{
    auto f = TapeCounterModel::fit(std::move(p));
    REQUIRE(f.model.has_value());
    return *f.model;
}
} // namespace

TEST_CASE("a counter that follows the hub model is recovered from two readings", "[counter]")
{
    const auto m = must(hubPoints({600.0, 2400.0}));
    CHECK(m.usesHubCurve());
    for (double t : {60.0, 300.0, 900.0, 1500.0, 2100.0})
        CHECK(std::abs(m.counterAt(t).value - hub(t)) < 1.0);
}

TEST_CASE("three readings agree with the same curve", "[counter]")
{
    const auto m = must(hubPoints({600.0, 1800.0, 2700.0}));
    CHECK(m.usesHubCurve());
    CHECK(m.maxErrorUnits() < 0.01);
    for (double t : {120.0, 1200.0, 2400.0})
        CHECK(std::abs(m.counterAt(t).value - hub(t)) < 1.0);
}

TEST_CASE("readings rounded to whole counter units still give a counter within a unit", "[counter]")
{
    std::vector<CounterPoint> p;
    for (double t : {600.0, 1500.0, 2700.0}) p.push_back({t, std::round(hub(t))});
    const auto m = must(p);
    for (double t : {300.0, 1000.0, 2000.0, 2500.0})
        CHECK(std::abs(m.counterAt(t).value - hub(t)) < 1.5);
}

TEST_CASE("the counter is not linear: it runs faster at the start of the tape", "[counter]")
{
    const auto m = must(hubPoints({600.0, 2400.0}));
    const double first = m.counterAt(600.0).value - m.counterAt(0.0).value;
    const double last = m.counterAt(2400.0).value - m.counterAt(1800.0).value;
    CHECK(first > last);
}

TEST_CASE("each reading is reproduced within the tolerance, exactly when straight lines are used", "[counter]")
{
    const auto hubModel = must(hubPoints({600.0, 1800.0, 2700.0}));
    for (const auto& p : hubPoints({600.0, 1800.0, 2700.0}))
        CHECK(std::abs(hubModel.counterAt(p.seconds).value - p.counter) <= kHubFitToleranceUnits);

    // a counter that speeds up (not what a hub does): the lines through the readings
    const std::vector<CounterPoint> odd{{600.0, 100.0}, {1200.0, 300.0}, {1800.0, 700.0}};
    const auto lines = must(odd);
    CHECK_FALSE(lines.usesHubCurve());
    for (const auto& p : odd)
        CHECK(lines.counterAt(p.seconds).value == Approx(p.counter).margin(1.0e-9));
    CHECK(lines.counterAt(900.0).value == Approx(200.0));
}

TEST_CASE("the counter rises with time and time with the counter", "[counter]")
{
    for (const auto& model : {must(hubPoints({600.0, 2400.0})), must({{600.0, 100.0}, {1200.0, 300.0}, {1800.0, 700.0}})})
    {
        double previous = -1.0;
        for (double t = 0.0; t <= 4000.0; t += 25.0)
        {
            const auto c = model.counterAt(t).value;
            CHECK(c > previous);
            previous = c;
        }
    }
}

TEST_CASE("time and counter convert back and forth", "[counter]")
{
    for (const auto& model : {must(hubPoints({600.0, 2400.0})), must({{600.0, 100.0}, {1200.0, 300.0}, {1800.0, 700.0}})})
        for (double t : {10.0, 450.0, 1000.0, 1700.0, 2300.0, 3000.0})
            CHECK(model.secondsAt(model.counterAt(t).value).seconds == Approx(t).margin(1.0e-6));
}

TEST_CASE("a starting counter value is kept", "[counter]")
{
    auto p = hubPoints({600.0, 2400.0});
    for (auto& x : p) x.counter += 50.0;
    p.insert(p.begin(), {0.0, 50.0}); // the counter was not reset: it read 050 at the start
    const auto m = must(p);
    CHECK(m.startCounter() == Approx(50.0));
    CHECK(m.counterAt(0.0).value == Approx(50.0));
    CHECK(std::abs(m.counterAt(1500.0).value - (hub(1500.0) + 50.0)) < 1.0);
    CHECK(m.secondsAt(50.0).seconds == Approx(0.0));
}

TEST_CASE("beyond the readings, the value is flagged as extrapolated", "[counter]")
{
    const auto m = must(hubPoints({600.0, 1800.0}));
    CHECK_FALSE(m.counterAt(1800.0).extrapolated);
    CHECK_FALSE(m.counterAt(900.0).extrapolated);
    CHECK(m.counterAt(1801.0).extrapolated);
    CHECK(m.counterAt(2700.0).extrapolated);
    CHECK(m.secondsAt(m.counterAt(2400.0).value).extrapolated);
    CHECK_FALSE(m.secondsAt(m.counterAt(1000.0).value).extrapolated);
    CHECK(m.counterAt(-5.0).extrapolated); // before the tape
    CHECK(m.counterAt(-5.0).value == Approx(0.0));
    CHECK(m.coveredSeconds() == Approx(1800.0));
}

TEST_CASE("data that cannot describe a counter is refused with a reason", "[counter]")
{
    const auto refused = [](std::vector<CounterPoint> p) {
        const auto f = TapeCounterModel::fit(std::move(p));
        CHECK_FALSE(f.model.has_value());
        CHECK_FALSE(f.reason.empty());
    };
    refused({});
    refused({{600.0, 100.0}});                                  // one reading
    refused({{0.0, 0.0}, {600.0, 100.0}});                      // the start is not a reading
    refused({{600.0, 100.0}, {600.0, 120.0}});                  // same time twice
    refused({{600.0, 100.0}, {1200.0, 90.0}});                  // the counter went backwards
    refused({{600.0, 100.0}, {1200.0, 100.0}});                 // and stood still
    refused({{600.0, 100.0}, {1200.0, std::nan("")}});
    refused({{600.0, 100.0}, {1200.0, INFINITY}});
    refused({{-1.0, 10.0}, {1200.0, 100.0}});
    refused({{600.0, -4.0}, {1200.0, 100.0}});
    refused({{0.0, 200.0}, {600.0, 100.0}, {1200.0, 300.0}});   // below the starting value
}

TEST_CASE("order of the readings does not matter", "[counter]")
{
    const auto a = must({{2400.0, hub(2400.0)}, {600.0, hub(600.0)}});
    const auto b = must(hubPoints({600.0, 2400.0}));
    CHECK(a.counterAt(1300.0).value == Approx(b.counterAt(1300.0).value));
}
