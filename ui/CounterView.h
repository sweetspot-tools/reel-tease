#pragma once

// What the tape counter shows in the planner: an estimate for the start of each track and for the playback position,
// from the deck's own calibration. With no calibration, or one made for a different cassette length, it shows no number.

#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "DeckPreset.h"
#include "Duration.h"
#include "TapeSide.h"

namespace reeltease::ui
{
// Tape time at which each track of a side starts: the pre-roll, then every track and the pause after it.
inline std::vector<Duration> trackStartTimes(const TapeSide& side)
{
    std::vector<Duration> starts;
    auto at = side.preRoll;
    for (const auto& t : side.tracks)
    {
        starts.push_back(at);
        at = Duration::fromMicros(at.micros() + t.duration.micros() + t.transition.pause.micros());
    }
    return starts;
}

class CounterView
{
public:
    enum class State
    {
        Uncalibrated,   // the deck has no counter readings: nothing is shown
        LengthMismatch, // calibrated on another cassette length: nothing is shown, and it says why
        Ready
    };

    CounterView() = default;

    // `sideCapacity` is the length of one side of the cassette in use (a C90 has 45 minutes a side).
    static CounterView make(const std::optional<presets::DeckPreset>& deck, Duration sideCapacity)
    {
        CounterView v;
        if (!deck || !deck->counter)
            return v;
        const auto fit = calibration::TapeCounterModel::fit(deck->counter->points);
        if (!fit.model)
            return v;
        v.calibratedMinutes_ = deck->counter->cassetteMinutes;
        v.tapeMinutes_ = static_cast<int>(std::lround(2.0 * sideCapacity.seconds() / 60.0));
        v.model_ = fit.model;
        v.state_ = std::abs(v.calibratedMinutes_ - v.tapeMinutes_) > 1 ? State::LengthMismatch : State::Ready;
        return v;
    }

    State state() const noexcept { return state_; }

    // "~142", or "(~842)" when the time is beyond what the readings cover. Empty unless Ready.
    std::string text(Duration tapeTime) const
    {
        if (state_ != State::Ready)
            return {};
        const auto reading = model_->counterAt(tapeTime.seconds());
        const auto value = static_cast<long>(std::lround(reading.value));
        std::string digits = std::to_string(value);
        while (digits.size() < 3)
            digits.insert(digits.begin(), '0');
        return reading.extrapolated ? "(~" + digits + ")" : "~" + digits;
    }

    // Why there is no number, when that is the reason.
    std::string note() const
    {
        if (state_ != State::LengthMismatch)
            return {};
        return "COUNTER IS FOR C" + std::to_string(calibratedMinutes_) + ", THIS TAPE IS C" + std::to_string(tapeMinutes_);
    }

private:
    State state_ = State::Uncalibrated;
    std::optional<calibration::TapeCounterModel> model_;
    int calibratedMinutes_ = 0, tapeMinutes_ = 0;
};
} // namespace reeltease::ui
