#include "TapeCounter.h"

#include <algorithm>
#include <cmath>

namespace reeltease::calibration
{
namespace
{
// counter(t) - c0 = A * s(t, b), with s the stable form of sqrt(t + b) - sqrt(b)
double s(double t, double b) { return t / (std::sqrt(t + b) + std::sqrt(b)); }

struct HubFit
{
    double a = 0.0, b = 0.0, error = 0.0; // error: largest distance from a reading
    bool ok = false;
};

double sumSquares(const std::vector<CounterPoint>& pts, double c0, double b, double& aOut)
{
    double num = 0.0, den = 0.0;
    for (const auto& p : pts)
    {
        const double si = s(p.seconds, b);
        num += si * (p.counter - c0);
        den += si * si;
    }
    const double a = den > 0.0 ? num / den : 0.0;
    aOut = a;
    double e = 0.0;
    for (const auto& p : pts)
    {
        const double d = a * s(p.seconds, b) - (p.counter - c0);
        e += d * d;
    }
    return e;
}

HubFit fitHub(const std::vector<CounterPoint>& pts, double c0)
{
    // b spans from a hub that is nearly empty to a tape so thin the counter is practically linear
    const double lo = std::log(1.0e-3), hi = std::log(1.0e8);
    constexpr int steps = 160;
    double bestX = lo, bestE = 1.0e300, unused = 0.0;
    for (int i = 0; i <= steps; ++i)
    {
        const double x = lo + (hi - lo) * i / steps;
        const double e = sumSquares(pts, c0, std::exp(x), unused);
        if (e < bestE) { bestE = e; bestX = x; }
    }
    double left = std::max(lo, bestX - (hi - lo) / steps), right = std::min(hi, bestX + (hi - lo) / steps);
    constexpr double phi = 0.6180339887498949;
    for (int i = 0; i < 80; ++i)
    {
        const double m1 = right - phi * (right - left), m2 = left + phi * (right - left);
        if (sumSquares(pts, c0, std::exp(m1), unused) < sumSquares(pts, c0, std::exp(m2), unused)) right = m2; else left = m1;
    }
    HubFit f;
    f.b = std::exp((left + right) / 2.0);
    sumSquares(pts, c0, f.b, f.a);
    for (const auto& p : pts)
        f.error = std::max(f.error, std::abs(f.a * s(p.seconds, f.b) - (p.counter - c0)));
    f.ok = f.a > 0.0 && std::isfinite(f.a) && std::isfinite(f.b);
    return f;
}
} // namespace

TapeCounterFit TapeCounterModel::fit(std::vector<CounterPoint> points)
{
    for (const auto& p : points)
    {
        if (!std::isfinite(p.seconds) || !std::isfinite(p.counter))
            return {std::nullopt, "A reading is not a number."};
        if (p.seconds < 0.0 || p.counter < 0.0)
            return {std::nullopt, "A reading is negative."};
    }
    std::sort(points.begin(), points.end(), [](const CounterPoint& x, const CounterPoint& y) { return x.seconds < y.seconds; });
    for (std::size_t i = 1; i < points.size(); ++i)
        if (!(points[i].seconds > points[i - 1].seconds)) // sorted, so not greater means the same time
            return {std::nullopt, "Two readings are for the same time."};

    TapeCounterModel m;
    if (!points.empty() && !(points.front().seconds > 0.0))
    {
        m.c0_ = points.front().counter;
        points.erase(points.begin());
    }
    if (points.size() < 2)
        return {std::nullopt, "At least two readings after the start of the tape are needed."};

    double previous = m.c0_;
    for (const auto& p : points)
    {
        if (p.counter <= previous)
            return {std::nullopt, "The counter must rise with time: a later reading is not higher."};
        previous = p.counter;
    }

    m.knots_.push_back({0.0, m.c0_});
    for (const auto& p : points) m.knots_.push_back(p);
    m.last_ = points.back();

    const auto hub = fitHub(points, m.c0_);
    if (hub.ok && hub.error <= kHubFitToleranceUnits)
    {
        m.hub_ = true;
        m.a_ = hub.a;
        m.b_ = hub.b;
        m.maxError_ = hub.error;
    }
    return {std::move(m), {}};
}

CounterReading TapeCounterModel::counterAt(double seconds) const
{
    if (!(seconds > 0.0))
        return {c0_, seconds < 0.0};
    const bool out = seconds > last_.seconds;
    if (hub_)
        return {c0_ + a_ * s(seconds, b_), out};
    std::size_t i = 1;
    while (i + 1 < knots_.size() && seconds > knots_[i].seconds) ++i;
    const auto& p = knots_[i - 1];
    const auto& q = knots_[i];
    const double slope = (q.counter - p.counter) / (q.seconds - p.seconds);
    return {p.counter + slope * (seconds - p.seconds), out};
}

TimeReading TapeCounterModel::secondsAt(double counter) const
{
    if (!(counter > c0_))
        return {0.0, counter < c0_};
    double t;
    if (hub_)
    {
        const double u = (counter - c0_) / a_; // u = sqrt(t + b) - sqrt(b)
        t = u * u + 2.0 * u * std::sqrt(b_);
    }
    else
    {
        std::size_t i = 1;
        while (i + 1 < knots_.size() && counter > knots_[i].counter) ++i;
        const auto& p = knots_[i - 1];
        const auto& q = knots_[i];
        t = p.seconds + (counter - p.counter) * (q.seconds - p.seconds) / (q.counter - p.counter);
    }
    return {t, t > last_.seconds};
}
} // namespace reeltease::calibration
