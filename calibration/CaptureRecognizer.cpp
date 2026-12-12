#include "CaptureRecognizer.h"

#include <algorithm>
#include <cmath>

#include "SignalAligner.h"

namespace reeltease::calibration
{
namespace
{
double markerSpacing(const SequenceOptions& o)
{
    const auto seq = buildSequence(o);
    std::int64_t first = -1, last = -1;
    for (const auto& seg : seq.segments)
        if (seg.kind == SegmentKind::Marker)
        {
            if (first < 0) first = seg.start;
            last = seg.start;
        }
    return first >= 0 && last > first ? static_cast<double>(last - first) : 0.0;
}
} // namespace

Recognition recognise(const SequenceOptions& base, const std::vector<float>& capL, const std::vector<float>& capR)
{
    Recognition r;
    const auto& cap = [&]() -> const std::vector<float>& {
        // the louder input carries the marker if one channel is missing
        double el = 0.0, er = 0.0;
        for (float v : capL) el += static_cast<double>(v) * v;
        for (float v : capR) er += static_cast<double>(v) * v;
        return el >= er ? capL : capR;
    }();
    if (cap.empty())
    {
        r.message = "There is no capture to analyse.";
        return r;
    }

    std::vector<std::vector<float>> references;
    for (int variant = 0; variant < 8; ++variant)
    {
        auto o = base;
        o.markerVariant = variant;
        references.push_back(markerSamples(o));
    }
    const auto correlations = normalisedCorrelationMany(references, cap);
    double bestConfidence = 0.0, secondConfidence = 0.0;
    int bestVariant = -1;
    for (int variant = 0; variant < 8; ++variant)
    {
        double confidence = 0.0;
        for (double v : correlations[static_cast<std::size_t>(variant)])
            confidence = std::max(confidence, std::abs(v));
        if (confidence > bestConfidence)
        {
            secondConfidence = bestConfidence;
            bestConfidence = confidence;
            bestVariant = variant;
        }
        else
            secondConfidence = std::max(secondConfidence, confidence);
    }
    if (bestVariant < 0 || bestConfidence < kMinAlignConfidence)
    {
        r.message = "No calibration sequence was found in the capture.";
        return r;
    }
    if (secondConfidence > 0.7 * bestConfidence)
    {
        r.message = "The capture matches more than one calibration sequence; it cannot be told which.";
        return r;
    }

    auto o = base;
    o.markerVariant = bestVariant;
    const auto& reference = references[static_cast<std::size_t>(bestVariant)];
    const auto lags = peakLags(correlations[static_cast<std::size_t>(bestVariant)], 0.6, reference.size() / 2);
    r.markerVariant = bestVariant;
    r.confidence = bestConfidence;
    r.recognised = !lags.empty();
    if (!r.recognised)
    {
        r.message = "No calibration sequence was found in the capture.";
        return r;
    }
    r.start = lags.front();
    const double expected = markerSpacing(o);
    r.complete = false;
    for (std::size_t k = 1; k < lags.size() && expected > 0.0; ++k)
    {
        const double measured = static_cast<double>(lags[k] - r.start);
        const double ratio = expected / measured; // a fast tape plays the same sequence in less time
        if (std::abs(ratio - 1.0) * 100.0 <= 2.0 * kMaxSpeedErrorPercent) // accept a wider window to report an excess
        {
            r.complete = true;
            r.speedRatio = ratio;
            break;
        }
    }
    r.message = r.complete ? "The sequence was recognised." : "The capture ends before the end marker: the tape or the capture stopped early.";
    return r;
}

std::vector<float> correctSpeed(const std::vector<float>& x, std::int64_t start, double ratio)
{
    if (x.empty() || !(ratio > 0.5 && ratio < 2.0) || start < 0)
        return x;
    // sequence time t after the start marker sits at start + t / ratio in the capture (a fast tape squeezes it)
    const auto outLength = static_cast<std::size_t>(static_cast<double>(x.size() - static_cast<std::size_t>(std::min<std::int64_t>(start, static_cast<std::int64_t>(x.size())))) * ratio) + static_cast<std::size_t>(start);
    std::vector<float> out(outLength, 0.0f);
    const auto at = [&](std::int64_t i) { return (i >= 0 && static_cast<std::size_t>(i) < x.size()) ? static_cast<double>(x[static_cast<std::size_t>(i)]) : 0.0; };
    for (std::size_t k = 0; k < out.size(); ++k)
    {
        if (static_cast<std::int64_t>(k) <= start)
        {
            out[k] = k < x.size() ? x[k] : 0.0f;
            continue;
        }
        const double pos = static_cast<double>(start) + static_cast<double>(static_cast<std::int64_t>(k) - start) / ratio;
        const auto i = static_cast<std::int64_t>(std::floor(pos));
        const double f = pos - static_cast<double>(i);
        const double p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
        out[k] = static_cast<float>(p1 + 0.5 * f * (p2 - p0 + f * (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3 + f * (3.0 * (p1 - p2) + p3 - p0))));
    }
    return out;
}
} // namespace reeltease::calibration
