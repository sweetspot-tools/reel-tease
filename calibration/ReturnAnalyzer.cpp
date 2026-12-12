#include "ReturnAnalyzer.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace reeltease::calibration
{
namespace
{
constexpr double kPi = 3.14159265358979323846;

double goertzelAmplitude(const std::vector<float>& x, std::int64_t from, std::int64_t n, double hz, double rate)
{
    const double w = 2.0 * kPi * hz / rate;
    std::complex<double> acc(0.0, 0.0);
    for (std::int64_t i = 0; i < n; ++i)
    {
        const double window = 0.5 - 0.5 * std::cos(2.0 * kPi * (static_cast<double>(i) + 0.5) / static_cast<double>(n));
        acc += static_cast<double>(x[static_cast<std::size_t>(from + i)]) * window * std::polar(1.0, -w * static_cast<double>(i));
    }
    return 2.0 * std::abs(acc) / (0.5 * static_cast<double>(n)); // Hann window: coherent gain 0.5
}

double rmsOf(const std::vector<float>& x, std::int64_t from, std::int64_t n)
{
    double e = 0.0;
    for (std::int64_t i = 0; i < n; ++i)
        e += static_cast<double>(x[static_cast<std::size_t>(from + i)]) * x[static_cast<std::size_t>(from + i)];
    return std::sqrt(e / static_cast<double>(std::max<std::int64_t>(n, 1)));
}

double toDb(double v) { return 20.0 * std::log10(std::max(v, 1.0e-12)); }

bool inside(const std::vector<float>& x, std::int64_t from, std::int64_t n) { return from >= 0 && n > 0 && static_cast<std::size_t>(from + n) <= x.size(); }
} // namespace

double thdPercent(const std::vector<float>& x, std::int64_t from, std::int64_t length, double hz, double rate)
{
    if (!inside(x, from, length))
        return 0.0;
    const double fundamental = goertzelAmplitude(x, from, length, hz, rate);
    if (fundamental <= 1.0e-12)
        return 0.0;
    double sum = 0.0;
    for (int h = 2; h <= 5; ++h)
    {
        if (hz * h >= rate / 2.0)
            break;
        const double a = goertzelAmplitude(x, from, length, hz * h, rate);
        sum += a * a;
    }
    return 100.0 * std::sqrt(sum) / fundamental;
}

ReturnAnalysis analyzeReturn(const CalibrationSequence& s, const std::vector<float>& capL, const std::vector<float>& capR)
{
    ReturnAnalysis out;
    out.loopback = characterizeLoopback(s, capL, capR);
    out.quality = out.loopback.quality;
    out.message = out.loopback.message;
    if (out.loopback.quality != Quality::Ok)
        return out; // no numbers from a capture that could not be aligned

    const double rate = s.options.sampleRate;
    const auto shift = out.loopback.latencySamples;
    const bool swapped = out.loopback.swapped;
    const auto& leftIn = swapped ? capR : capL;
    const auto& rightIn = swapped ? capL : capR;

    const auto analyse = [&](ChannelMask ch, const std::vector<float>& cap, ChannelAnalysis& a, const ChannelResult& lb) {
        const auto margin = static_cast<std::int64_t>(0.1 * rate);
        // 1) signal over noise at the reference tone
        const Segment* ref = nullptr;
        for (const auto& seg : s.segments)
            if (seg.kind == SegmentKind::ReferenceTone && seg.channels == ch)
                ref = &seg;
        if (ref == nullptr)
            return;
        const double refRms = std::pow(10.0, ref->levelDbfs / 20.0) / std::sqrt(2.0) * std::pow(10.0, lb.gainDb / 20.0);
        a.snrDb = toDb(refRms) - lb.noiseDbfs;

        const auto toneWindow = [&](const Segment& seg) { return std::pair{shift + seg.start + margin, seg.length - 2 * margin}; };
        {
            const auto [from, n] = toneWindow(*ref);
            if (inside(cap, from, n))
                a.thdPercent = thdPercent(cap, from, n, kReferenceHz, rate);
        }

        // 2) saturation: the stepped tones against the gain at the reference level
        const double referenceGain = lb.gainDb;
        double lastLevel = ref->levelDbfs;
        for (const auto& seg : s.segments)
        {
            if (seg.kind != SegmentKind::SteppedTone || seg.channels != ch)
                continue;
            lastLevel = std::max(lastLevel, seg.levelDbfs);
            const auto [from, n] = toneWindow(seg);
            if (!inside(cap, from, n))
                continue;
            const double gain = toDb(goertzelAmplitude(cap, from, n, kReferenceHz, rate) / std::pow(10.0, seg.levelDbfs / 20.0));
            const double thd = thdPercent(cap, from, n, kReferenceHz, rate);
            if (!a.saturationLevelDbfs && (referenceGain - gain >= kSaturationDropDb || thd >= kSaturationThdPercent))
                a.saturationLevelDbfs = seg.levelDbfs;
        }
        if (a.saturationLevelDbfs)
            a.marginDb = std::max(0.0, *a.saturationLevelDbfs - ref->levelDbfs);
        else
            a.marginDb = std::max(0.0, lastLevel - ref->levelDbfs); // no saturation seen: at least this much

        // 3) response from the sweep: levels at octave points, against 1 kHz
        for (const auto& seg : s.segments)
        {
            if (seg.kind != SegmentKind::Sweep || seg.channels != ch)
                continue;
            const double duration = static_cast<double>(seg.length) / rate;
            const double k = std::log(seg.endHz / seg.startHz);
            const auto level = [&](double hz) {
                const double t = duration * std::log(hz / seg.startHz) / k;
                const auto window = static_cast<std::int64_t>(0.03 * rate);
                const auto from = shift + seg.start + static_cast<std::int64_t>(t * rate) - window / 2;
                return inside(cap, from, window) ? toDb(rmsOf(cap, from, window)) : -200.0;
            };
            const double base = level(kReferenceHz);
            for (double hz : {63.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 12500.0})
                if (hz > seg.startHz && hz < seg.endHz)
                    a.response.push_back({hz, level(hz) - base});
        }
    };
    analyse(ChannelMask::Left, leftIn, out.left, out.loopback.left);
    analyse(ChannelMask::Right, rightIn, out.right, out.loopback.right);

    if (out.left.snrDb < kMinSnrDb || out.right.snrDb < kMinSnrDb)
    {
        // too noisy to trust distortion or response figures; keep the loopback facts, drop the rest
        out.quality = Quality::Inconclusive;
        out.message = "The return is too noisy to measure distortion and response (signal over noise under 20 dB). Raise the record level or reduce noise sources.";
        out.left.thdPercent = out.right.thdPercent = 0.0;
        out.left.response.clear();
        out.right.response.clear();
        out.left.saturationLevelDbfs = out.right.saturationLevelDbfs = std::nullopt;
        out.left.marginDb = out.right.marginDb = std::nullopt;
    }
    return out;
}
} // namespace reeltease::calibration
