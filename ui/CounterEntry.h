#pragma once

// How counter readings are typed and shown in the deck editor: one reading per line, "tape time" then "counter".
// The tape time is minutes ("45") or minutes and seconds ("12:30"). Example:
//
//     10:00 120
//     30:00 330
//     45     420

#include <cctype>
#include <cmath>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "TapeCounter.h"

namespace reeltease::ui
{
struct CounterEntry
{
    std::vector<calibration::CounterPoint> points;
    std::string error; // set when the text could not be read; names the line
    bool ok() const noexcept { return error.empty(); }
};

namespace detail
{
inline std::optional<double> number(const std::string& s)
{
    if (s.empty() || s.size() > 9)
        return std::nullopt;
    bool dot = false;
    for (char c : s)
    {
        if (c == '.' && !dot) dot = true;
        else if (!std::isdigit(static_cast<unsigned char>(c))) return std::nullopt;
    }
    return s == "." ? std::nullopt : std::optional<double>(std::stod(s));
}

inline std::optional<double> tapeSeconds(const std::string& s)
{
    const auto colon = s.find(':');
    if (colon == std::string::npos)
    {
        const auto m = number(s);
        return m ? std::optional<double>(*m * 60.0) : std::nullopt;
    }
    const auto m = number(s.substr(0, colon));
    const auto sec = number(s.substr(colon + 1));
    if (!m || !sec || *sec >= 60.0 || s.find(':', colon + 1) != std::string::npos)
        return std::nullopt;
    return *m * 60.0 + *sec;
}
} // namespace detail

inline CounterEntry parseCounterEntry(const std::string& text)
{
    CounterEntry out;
    std::istringstream lines(text);
    std::string line;
    int n = 0;
    while (std::getline(lines, line))
    {
        ++n;
        std::istringstream words(line);
        std::string time, counter, extra;
        if (!(words >> time))
            continue; // a blank line
        if (!(words >> counter) || (words >> extra))
        {
            out.error = "Line " + std::to_string(n) + ": write the tape time and the counter, like 10:00 120.";
            return out;
        }
        const auto seconds = detail::tapeSeconds(time);
        const auto value = detail::number(counter);
        if (!seconds || !value)
        {
            out.error = "Line " + std::to_string(n) + ": the time is minutes or minutes:seconds, the counter a number.";
            return out;
        }
        out.points.push_back({*seconds, *value});
    }
    return out;
}

inline std::string formatCounterEntry(const std::vector<calibration::CounterPoint>& points)
{
    std::string text;
    for (const auto& p : points)
    {
        const auto total = static_cast<long>(std::lround(p.seconds));
        const auto seconds = total % 60;
        text += std::to_string(total / 60) + ":" + (seconds < 10 ? "0" : "") + std::to_string(seconds) + " " +
                std::to_string(static_cast<long>(std::lround(p.counter))) + "\n";
    }
    return text;
}
} // namespace reeltease::ui
