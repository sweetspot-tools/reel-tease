#pragma once

// The tape counter of a cassette deck counts turns of the take-up hub, not seconds. As tape winds onto the hub its
// radius grows, so the hub turns more slowly and the counter is not linear in time. With the tape speed constant the
// counter follows
//
//     counter(t) = c0 + A * (sqrt(t + b) - sqrt(b))
//
// where b depends on the hub and the tape (seconds) and A on the deck. Two readings are enough to fit A and b. When the
// data do not follow that curve (another kind of counter, a slipping belt) the model is the straight lines between the
// readings, which reproduce them exactly. Either way the result is an estimate from the user's own readings: there is
// no generic curve to fall back on, so with fewer than two readings there is no model at all.

#include <optional>
#include <string>
#include <vector>

namespace reeltease::calibration
{
struct CounterPoint
{
    double seconds = 0.0; // tape time from the start of the tape
    double counter = 0.0; // what the counter showed there
    bool operator==(const CounterPoint&) const noexcept = default;
};

struct CounterReading
{
    double value = 0.0;
    bool extrapolated = false; // outside the range the readings cover
};

struct TimeReading
{
    double seconds = 0.0;
    bool extrapolated = false;
};

// How far the hub curve may be from a reading, in counter units, before the straight-line model is used instead.
inline constexpr double kHubFitToleranceUnits = 1.0;

class TapeCounterModel;
struct TapeCounterFit;

class TapeCounterModel
{
public:
    // At least two readings with time above zero. A reading at time zero gives the counter's starting value (it is 0
    // otherwise). Times must be distinct and counters must rise with time.
    static TapeCounterFit fit(std::vector<CounterPoint> points);

    CounterReading counterAt(double seconds) const;
    TimeReading secondsAt(double counter) const;

    bool usesHubCurve() const noexcept { return hub_; }
    double coveredSeconds() const noexcept { return last_.seconds; } // the longest time a reading backs
    double startCounter() const noexcept { return c0_; }
    double maxErrorUnits() const noexcept { return maxError_; }     // largest distance from a reading (0 for lines)

private:
    bool hub_ = false;
    double c0_ = 0.0, a_ = 0.0, b_ = 0.0;
    std::vector<CounterPoint> knots_; // origin first, then the readings by time
    CounterPoint last_;
    double maxError_ = 0.0;
};
struct TapeCounterFit
{
    std::optional<TapeCounterModel> model;
    std::string reason; // why there is no model
};
} // namespace reeltease::calibration
