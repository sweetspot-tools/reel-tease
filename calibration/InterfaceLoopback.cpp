#include "InterfaceLoopback.h"

#include <algorithm>
#include <cmath>

#include "SignalAligner.h"

namespace reeltease::calibration
{
namespace
{
double rmsOf(const std::vector<float>& v, std::int64_t from, std::int64_t length)
{
    if (from < 0 || length <= 0 || static_cast<std::size_t>(from + length) > v.size())
        return 0.0;
    double e = 0.0;
    for (std::int64_t i = from; i < from + length; ++i)
        e += static_cast<double>(v[static_cast<std::size_t>(i)]) * v[static_cast<std::size_t>(i)];
    return std::sqrt(e / static_cast<double>(length));
}

double toDb(double x) { return 20.0 * std::log10(std::max(x, 1.0e-12)); }

const Segment* find(const CalibrationSequence& s, SegmentKind kind, ChannelMask ch, int step = 0)
{
    for (const auto& seg : s.segments)
        if (seg.kind == kind && seg.channels == ch && seg.step == step)
            return &seg;
    return nullptr;
}
} // namespace

LoopbackResult characterizeLoopback(const CalibrationSequence& s, const std::vector<float>& capL, const std::vector<float>& capR)
{
    LoopbackResult r;
    if (!s.valid() || capL.size() != capR.size() || capL.empty())
    {
        r.message = "There is no capture to analyse.";
        return r;
    }
    const auto* marker = find(s, SegmentKind::Marker, ChannelMask::Both);
    const auto* refL = find(s, SegmentKind::ReferenceTone, ChannelMask::Left);
    const auto* refR = find(s, SegmentKind::ReferenceTone, ChannelMask::Right);
    if (marker == nullptr || refL == nullptr || refR == nullptr)
    {
        r.message = "The sequence has no marker or reference tones.";
        return r;
    }

    // Find the start marker on the louder of the two inputs (one may be missing). The sequence ends with the same marker,
    // so the first of the two strong peaks is the start; any other peak is a repeat that cannot be told from it.
    const auto reference = markerSamples(s.options);
    const auto onL = alignSignal(reference, capL);
    const auto onR = alignSignal(reference, capR);
    const auto& louder = onL.confidence >= onR.confidence ? capL : capR;
    const auto& best = onL.confidence >= onR.confidence ? onL : onR;
    if (!best.found)
    {
        r.quality = Quality::NoSignal;
        r.message = "The test sequence was not found in the capture. Check the routing and the input level.";
        return r;
    }
    r.confidence = best.confidence;
    const Segment* endMarker = nullptr;
    for (const auto& seg : s.segments)
        if (seg.kind == SegmentKind::Marker && seg.start > marker->start)
            endMarker = &seg;
    const auto lags = peakLags(normalisedCorrelation(reference, louder), 0.6, reference.size() / 2);
    std::int64_t startLag = lags.empty() ? best.offset : lags.front();
    const auto tolerance = static_cast<std::int64_t>(reference.size() / 2);
    for (auto lag : lags)
    {
        const bool isStart = std::llabs(lag - startLag) <= tolerance;
        const bool isEnd = endMarker != nullptr && std::llabs(lag - (startLag + endMarker->start - marker->start)) <= tolerance;
        if (!isStart && !isEnd)
        {
            r.quality = Quality::Inconclusive;
            r.message = "The capture contains the marker more than once; it cannot be aligned reliably.";
            return r;
        }
    }
    const std::int64_t shift = startLag - marker->start; // where the sequence's sample 0 sits in the capture
    r.latencySamples = shift;
    if (shift < 0)
    {
        r.quality = Quality::Inconclusive;
        r.message = "The capture starts after the beginning of the sequence.";
        return r;
    }

    const double sentRms = std::pow(10.0, refL->levelDbfs / 20.0) / std::sqrt(2.0);
    const auto measure = [&](const Segment& seg, const std::vector<float>& cap) {
        // the middle of the tone: past the ramps and the settling
        const auto margin = static_cast<std::int64_t>(0.1 * s.options.sampleRate);
        return rmsOf(cap, shift + seg.start + margin, seg.length - 2 * margin);
    };
    const double leftOnLeft = measure(*refL, capL), leftOnRight = measure(*refL, capR);
    const double rightOnRight = measure(*refR, capR), rightOnLeft = measure(*refR, capL);

    // Noise: the silent stretch before the marker, where the sequence itself sends nothing.
    const auto quietLength = std::min<std::int64_t>(shift, static_cast<std::int64_t>(0.4 * s.options.sampleRate));
    const auto noiseWindow = std::max<std::int64_t>(0, shift - quietLength);
    r.left.noiseDbfs = toDb(rmsOf(capL, noiseWindow, quietLength));
    r.right.noiseDbfs = toDb(rmsOf(capR, noiseWindow, quietLength));

    const double floorLinear = sentRms * 0.01; // 40 dB under the tone counts as nothing
    const bool leftDirect = leftOnLeft > floorLinear && leftOnLeft >= leftOnRight;
    const bool rightDirect = rightOnRight > floorLinear && rightOnRight >= rightOnLeft;
    const bool leftCrossed = leftOnRight > floorLinear && leftOnRight > leftOnLeft;
    const bool rightCrossed = rightOnLeft > floorLinear && rightOnLeft > rightOnRight;

    if (leftCrossed && rightCrossed)
        r.swapped = true;
    r.left.present = leftDirect || rightCrossed;
    r.right.present = rightDirect || leftCrossed;
    if (!r.left.present || !r.right.present)
    {
        r.quality = Quality::Inconclusive;
        r.message = std::string("No signal on the ") + (!r.left.present && !r.right.present ? "left or right" : !r.left.present ? "left" : "right") +
                    " channel.";
        return r;
    }

    // Level and polarity of each channel, from the input that actually carried it.
    const double leftLevel = r.swapped ? leftOnRight : leftOnLeft;
    const double rightLevel = r.swapped ? rightOnLeft : rightOnRight;
    r.left.gainDb = toDb(leftLevel / sentRms);
    r.right.gainDb = toDb(rightLevel / sentRms);
    r.imbalanceDb = r.right.gainDb - r.left.gainDb;

    // Polarity: the marker on each channel's own input (the other way round if swapped).
    const auto& leftCapture = r.swapped ? capR : capL;
    const auto& rightCapture = r.swapped ? capL : capR;
    const auto window = [&](const std::vector<float>& cap) {
        const auto from = static_cast<std::size_t>(startLag);
        const auto to = std::min(cap.size(), from + reference.size());
        return std::vector<float>(cap.begin() + static_cast<std::ptrdiff_t>(from), cap.begin() + static_cast<std::ptrdiff_t>(to));
    };
    const auto flipped = [&](const std::vector<float>& cap) {
        const auto w = window(cap);
        double dot = 0.0;
        for (std::size_t i = 0; i < w.size() && i < reference.size(); ++i)
            dot += static_cast<double>(w[i]) * reference[i];
        return dot < 0.0;
    };
    r.left.inverted = flipped(leftCapture);
    r.right.inverted = flipped(rightCapture);

    r.quality = Quality::Ok;
    r.message = r.swapped ? "Left and right are swapped between the output and the input." : "The loopback was measured.";
    return r;
}
} // namespace reeltease::calibration
