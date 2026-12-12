#include "TrackMeasurement.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "LoudnessMeter.h"

namespace reeltease::audio
{
std::optional<TrackMeasurement> measureTrack(TrackId id, TrackSource& source, const std::atomic<bool>* cancel)
{
    constexpr std::int64_t kBlock = 16384;
    const auto info = source.info();

    TrackMeasurement m;
    m.id = id;
    const double ninf = -std::numeric_limits<double>::infinity();
    if (info.frames <= 0 || !(info.sampleRate > 0.0))
    {
        m.valid = false;
        m.samplePeakDb = m.rmsDb = m.lufs = ninf;
        return m;
    }

    analysis::LoudnessMeter loudness;
    loudness.prepare(info.sampleRate);
    std::vector<float> l(kBlock), r(kBlock);
    float peak = 0.0f;
    double sumSquares = 0.0;
    bool complete = true;

    for (std::int64_t at = 0; at < info.frames; at += kBlock)
    {
        if (cancel && cancel->load(std::memory_order_relaxed))
            return std::nullopt;
        const auto want = std::min(kBlock, info.frames - at);
        const auto got = source.read(l.data(), r.data(), at, want);
        if (got < want)
            complete = false;
        for (std::int64_t i = 0; i < got; ++i)
        {
            const auto a = std::abs(l[static_cast<std::size_t>(i)]);
            const auto b = std::abs(r[static_cast<std::size_t>(i)]);
            peak = std::max({peak, a, b});
            sumSquares += static_cast<double>(a) * a + static_cast<double>(b) * b;
        }
        loudness.process(l.data(), r.data(), static_cast<int>(got));
        if (got < want)
            break;
    }

    m.valid = complete;
    m.samplePeakDb = peak > 0.0f ? 20.0 * std::log10(static_cast<double>(peak)) : ninf;
    const double meanSquare = sumSquares / (2.0 * static_cast<double>(info.frames));
    m.rmsDb = meanSquare > 0.0 ? 10.0 * std::log10(meanSquare) : ninf;
    m.lufs = loudness.integratedLufs();
    return m;
}
} // namespace reeltease::audio
