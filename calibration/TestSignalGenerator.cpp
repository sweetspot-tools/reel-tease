#include "TestSignalGenerator.h"

#include <algorithm>
#include <cmath>

namespace reeltease::calibration
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kMarkerSeconds = 0.5;
constexpr double kMarkerLevelDbfs = -36.0;
constexpr double kToneSeconds = 1.0;
constexpr double kSweepSeconds = 4.0;
constexpr double kSweepLevelDbfs = -30.0;
constexpr double kGapSeconds = 0.25;

double lin(double db) { return std::pow(10.0, db / 20.0); }

std::int64_t samples(double seconds, double rate) { return static_cast<std::int64_t>(std::llround(seconds * rate)); }

struct Chirp
{
    double f0, f1;
};
// Eight distinguishable chirps in separate bands. Each is narrow (a low time-bandwidth product) so that it still
// correlates when a tape plays a few percent fast or slow: a wide chirp would stop matching at 1%.
Chirp chirpFor(int variant)
{
    const int v = std::clamp(variant, 0, 7);
    return {900.0 + 500.0 * v, 1200.0 + 500.0 * v};
}

double raisedCosine(double position, double rampLength)
{
    return position >= rampLength ? 1.0 : 0.5 - 0.5 * std::cos(kPi * position / rampLength);
}

// Envelope of a segment of `length` frames at frame `i`.
double envelope(std::int64_t i, std::int64_t length, double rate)
{
    const double ramp = std::min(kRampSeconds * rate, static_cast<double>(length) / 2.0);
    if (ramp <= 0.0)
        return 1.0;
    const double fromStart = static_cast<double>(i) + 0.5;
    const double fromEnd = static_cast<double>(length - i) - 0.5;
    return raisedCosine(fromStart, ramp) * raisedCosine(fromEnd, ramp);
}

double markerValue(std::int64_t i, std::int64_t length, double rate, int variant)
{
    const auto c = chirpFor(variant);
    const double t = static_cast<double>(i) / rate;
    const double duration = static_cast<double>(length) / rate;
    const double phase = 2.0 * kPi * (c.f0 * t + 0.5 * (c.f1 - c.f0) / duration * t * t);
    // A Hann window keeps the autocorrelation clean.
    const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * (static_cast<double>(i) + 0.5) / static_cast<double>(length));
    return std::sin(phase) * w;
}

double sweepValue(std::int64_t i, std::int64_t length, double rate, double f0, double f1)
{
    const double t = static_cast<double>(i) / rate;
    const double duration = static_cast<double>(length) / rate;
    const double k = std::log(f1 / f0);
    const double phase = 2.0 * kPi * f0 * duration / k * (std::exp(k * t / duration) - 1.0);
    return std::sin(phase);
}

std::uint64_t fingerprint(const SequenceOptions& o)
{
    std::uint64_t h = 1469598103934665603ULL;
    const auto mix = [&](double v) {
        const auto bits = static_cast<std::int64_t>(std::llround(v * 1000.0));
        for (int i = 0; i < 8; ++i)
            h = (h ^ static_cast<std::uint8_t>(bits >> (8 * i))) * 1099511628211ULL;
    };
    mix(o.sampleRate);
    mix(o.profile == Profile::Full ? 1.0 : 2.0);
    mix(o.startLevelDbfs);
    mix(o.maxLevelDbfs);
    mix(o.stepDb);
    mix(static_cast<double>(o.markerVariant));
    mix(8.0); // layout version: bump when the sequence layout changes
    return h;
}

void add(CalibrationSequence& s, Segment seg)
{
    seg.start = s.totalSamples;
    seg.needsConfirmation = seg.levelDbfs > kLowLevelCeilingDbfs && seg.kind != SegmentKind::Silence;
    s.totalSamples += seg.length;
    if (seg.kind != SegmentKind::Silence)
        s.peakLevelDbfs = std::max(s.peakLevelDbfs, seg.levelDbfs);
    s.segments.push_back(std::move(seg));
}
} // namespace

std::vector<float> markerSamples(const SequenceOptions& o)
{
    const auto length = samples(kMarkerSeconds, o.sampleRate);
    std::vector<float> v(static_cast<std::size_t>(length));
    const double amp = lin(kMarkerLevelDbfs);
    for (std::int64_t i = 0; i < length; ++i)
        v[static_cast<std::size_t>(i)] = static_cast<float>(amp * markerValue(i, length, o.sampleRate, o.markerVariant));
    return v;
}

CalibrationSequence buildSequence(const SequenceOptions& o)
{
    CalibrationSequence s;
    if (!(o.sampleRate >= 8000.0 && o.sampleRate <= 384000.0) || !(o.startLevelDbfs >= -80.0 && o.startLevelDbfs <= -20.0) ||
        !(o.maxLevelDbfs >= o.startLevelDbfs && o.maxLevelDbfs <= -3.0) || !(o.stepDb >= 1.0 && o.stepDb <= 12.0) ||
        o.markerVariant < 0 || o.markerVariant > 7)
        return s;
    s.options = o;
    s.id = fingerprint(o);
    const double rate = o.sampleRate;
    const auto gap = samples(kGapSeconds, rate);

    const auto silence = [&](double seconds, const char* label) {
        add(s, {SegmentKind::Silence, ChannelMask::Both, 0, samples(seconds, rate), -200.0, 0.0, 0.0, false, 0, label});
    };
    const auto marker = [&](const char* label) {
        add(s, {SegmentKind::Marker, ChannelMask::Both, 0, samples(kMarkerSeconds, rate), kMarkerLevelDbfs, 0.0, 0.0, false, 0, label});
    };
    const auto tone = [&](ChannelMask ch, double level, SegmentKind kind, int step, const char* label) {
        add(s, {kind, ch, 0, samples(kToneSeconds, rate), level, kReferenceHz, kReferenceHz, false, step, label});
    };
    const auto gapOf = [&] { add(s, {SegmentKind::Silence, ChannelMask::Both, 0, gap, -200.0, 0.0, 0.0, false, 0, "gap"}); };

    silence(o.profile == Profile::Full ? 1.5 : 0.5, "noise floor");
    marker("start marker");
    gapOf();
    // The reference tone at the starting level, one channel at a time: level, balance and any channel swap.
    tone(ChannelMask::Left, o.startLevelDbfs, SegmentKind::ReferenceTone, 0, "reference left");
    gapOf();
    tone(ChannelMask::Right, o.startLevelDbfs, SegmentKind::ReferenceTone, 0, "reference right");
    gapOf();

    if (o.profile == Profile::Full)
    {
        for (auto ch : {ChannelMask::Left, ChannelMask::Right})
        {
            int step = 0;
            for (double level = o.startLevelDbfs + o.stepDb; level <= o.maxLevelDbfs + 1.0e-9; level += o.stepDb)
            {
                tone(ch, level, SegmentKind::SteppedTone, ++step, ch == ChannelMask::Left ? "stepped left" : "stepped right");
                gapOf();
            }
        }
        for (auto ch : {ChannelMask::Left, ChannelMask::Right})
        {
            add(s, {SegmentKind::Sweep, ch, 0, samples(kSweepSeconds, rate), kSweepLevelDbfs, 20.0, std::min(20000.0, 0.45 * rate), false, 0,
                    ch == ChannelMask::Left ? "sweep left" : "sweep right"});
            gapOf();
        }
        silence(2.0, "noise floor, after");
    }
    marker("end marker");
    silence(0.5, "tail");
    return s;
}

void render(const CalibrationSequence& s, std::int64_t start, std::int64_t count, float* left, float* right)
{
    std::fill(left, left + count, 0.0f);
    std::fill(right, right + count, 0.0f);
    const double rate = s.options.sampleRate;
    for (const auto& seg : s.segments)
    {
        if (seg.kind == SegmentKind::Silence)
            continue;
        const auto from = std::max(start, seg.start);
        const auto to = std::min(start + count, seg.start + seg.length);
        if (from >= to)
            continue;
        const double amp = lin(seg.levelDbfs);
        for (auto f = from; f < to; ++f)
        {
            const auto i = f - seg.start;
            double v = 0.0;
            switch (seg.kind)
            {
                case SegmentKind::Marker: v = markerValue(i, seg.length, rate, s.options.markerVariant); break;
                case SegmentKind::ReferenceTone:
                case SegmentKind::SteppedTone:
                    v = std::sin(2.0 * kPi * seg.startHz * static_cast<double>(i) / rate) * envelope(i, seg.length, rate);
                    break;
                case SegmentKind::Sweep:
                    v = sweepValue(i, seg.length, rate, seg.startHz, seg.endHz) * envelope(i, seg.length, rate);
                    break;
                case SegmentKind::Silence: break;
            }
            const auto out = static_cast<float>(amp * v);
            const auto k = static_cast<std::size_t>(f - start);
            if (seg.channels != ChannelMask::Right)
                left[k] = out;
            if (seg.channels != ChannelMask::Left)
                right[k] = out;
        }
    }
}
} // namespace reeltease::calibration
