#pragma once

#include <cmath>
#include <compare>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace reeltease
{
// Non-negative time span in whole microseconds: exact sums, no floating-point drift at capacity boundaries.
class Duration
{
public:
    constexpr Duration() noexcept = default;

    static constexpr Duration fromMicros(std::int64_t micros)
    {
        if (micros < 0)
            throw std::invalid_argument("negative duration");
        return Duration(micros);
    }

    // Rounds to the nearest microsecond.
    static Duration fromSeconds(double seconds)
    {
        if (!std::isfinite(seconds) || seconds < 0.0 || seconds > 9.0e12)
            throw std::invalid_argument("invalid duration in seconds");
        return Duration(static_cast<std::int64_t>(std::llround(seconds * 1.0e6)));
    }

    constexpr std::int64_t micros() const noexcept { return micros_; }
    double seconds() const noexcept { return static_cast<double>(micros_) / 1.0e6; }

    constexpr Duration operator+(Duration other) const noexcept { return Duration(micros_ + other.micros_); }
    constexpr Duration& operator+=(Duration other) noexcept
    {
        micros_ += other.micros_;
        return *this;
    }
    constexpr auto operator<=>(const Duration&) const noexcept = default;

private:
    explicit constexpr Duration(std::int64_t micros) noexcept : micros_(micros) {}
    std::int64_t micros_ = 0;
};
} // namespace reeltease
