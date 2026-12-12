#include "LoudnessMatchedAudition.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "LoudnessMeter.h"

namespace reeltease::audio
{
namespace
{
double measureLufs(const std::vector<float>& l, const std::vector<float>& r, double rate)
{
    analysis::LoudnessMeter meter;
    meter.prepare(rate);
    constexpr std::size_t block = 480;
    for (std::size_t at = 0; at < l.size(); at += block)
        meter.process(l.data() + at, r.data() + at, static_cast<int>(std::min(block, l.size() - at)));
    return meter.integratedLufs();
}

std::string describeMatch(const char* how, double comp)
{
    char buf[120];
    std::snprintf(buf, sizeof buf, "%s: Prepared offset %+.1f dB to equal loudness", how, comp);
    return buf;
}
} // namespace

LoudnessMatch unavailableMatch(const std::string& why)
{
    LoudnessMatch m;
    m.quality = MatchQuality::Unavailable;
    m.label = "Loudness match unavailable: " + why;
    return m;
}

LoudnessMatch recordingMatch()
{
    LoudnessMatch m;
    m.quality = MatchQuality::Measured;
    m.compensationDb = 0.0;
    m.label = "Recording: the prepared signal as it is, no level compensation";
    return m;
}

LoudnessMatch matchByRendering(const std::vector<float>& left, const std::vector<float>& right, double rate,
                               const PreparationSettings& settings, double ceiling)
{
    if (left.size() != right.size() || left.empty() || rate <= 0.0)
        return unavailableMatch("no signal to measure");
    const double original = measureLufs(left, right, rate);
    if (!std::isfinite(original))
        return unavailableMatch("the track is silent or too short to measure");

    PreparationGraph graph;
    graph.prepare(rate);
    if (!graph.configure(settings, ceiling))
        return unavailableMatch("the settings are not valid");
    auto l = left;
    auto r = right;
    // Warm the graph past its bypass fade first so the fade does not enter the measurement.
    std::vector<float> warmL(static_cast<std::size_t>(rate / 10.0), 0.0f), warmR = warmL;
    graph.process(warmL.data(), warmR.data(), static_cast<int>(warmL.size()));
    constexpr std::size_t block = 480;
    for (std::size_t at = 0; at < l.size(); at += block)
        graph.process(l.data() + at, r.data() + at, static_cast<int>(std::min(block, l.size() - at)));
    const double prepared = measureLufs(l, r, rate);
    if (!std::isfinite(prepared))
        return unavailableMatch("the prepared signal is silent");

    LoudnessMatch m;
    m.quality = MatchQuality::Measured;
    m.originalLufs = original;
    m.preparedLufs = prepared;
    m.compensationDb = std::clamp(original - prepared, -kMaxCompensationDb, kMaxCompensationDb);
    m.label = describeMatch("Matched by measurement", m.compensationDb);
    return m;
}

LoudnessMatch matchFromEvidence(double originalLufs, const PreparationSettings& settings)
{
    if (!std::isfinite(originalLufs))
        return unavailableMatch("the track has not been analysed");
    if (!settings.valid())
        return unavailableMatch("the settings are not valid");
    LoudnessMatch m;
    m.quality = MatchQuality::Approximate;
    m.originalLufs = originalLufs;
    m.preparedLufs = settings.neutral() ? originalLufs : originalLufs + settings.gainDb;
    m.compensationDb = std::clamp(originalLufs - m.preparedLufs, -kMaxCompensationDb, kMaxCompensationDb);
    m.label = describeMatch("Approximate match (gain only; glue and peak control not included)", m.compensationDb);
    return m;
}

LoudnessMatchedAudition::LoudnessMatchedAudition()
{
    delayL_.assign(static_cast<std::size_t>(kMaxLatency) + 1, 0.0f);
    delayR_.assign(static_cast<std::size_t>(kMaxLatency) + 1, 0.0f);
    prepare(48000.0);
}

void LoudnessMatchedAudition::prepare(double rate)
{
    graph_.prepare(rate);
    mixStep_ = 1.0 / (0.020 * rate);
    compCoef_ = std::exp(-1.0 / (0.005 * rate));
    mix_ = 0.0;
    compensation_.store(1.0);
    compensationSmoothed_ = 1.0;
    std::fill(delayL_.begin(), delayL_.end(), 0.0f);
    std::fill(delayR_.begin(), delayR_.end(), 0.0f);
    delayPos_ = 0;
    target_.store(false);
    allowed_.store(false);
    match_ = unavailableMatch("not configured");
}

bool LoudnessMatchedAudition::configure(const PreparationSettings& settings, const LoudnessMatch& match, double ceiling)
{
    if (!graph_.configure(settings, ceiling))
        return false;
    match_ = match;
    compensation_.store(std::pow(10.0, match.compensationDb / 20.0));
    allowed_.store(match.canCompare());
    if (!match.canCompare())
        target_.store(false); // never leave a comparison running without a level match
    return true;
}

void LoudnessMatchedAudition::select(AuditionPath path) noexcept
{
    target_.store(path == AuditionPath::Prepared && allowed_.load());
}

void LoudnessMatchedAudition::snap(AuditionPath path) noexcept
{
    select(path);
    mix_ = target_.load() ? 1.0 : 0.0;
    compensationSmoothed_ = compensation_.load();
}

bool LoudnessMatchedAudition::setPreparedLatency(int samples) noexcept
{
    if (samples < 0 || samples > kMaxLatency)
        return false;
    latency_ = samples;
    return true;
}

void LoudnessMatchedAudition::process(float* left, float* right, int numSamples) noexcept
{
    const bool prepared = target_.load(std::memory_order_relaxed) && allowed_.load(std::memory_order_relaxed);
    const double mixTarget = prepared ? 1.0 : 0.0;
    const bool settledOriginal = !prepared && mix_ <= 0.0 && latency_ == 0;

    // Fully on the original with no latency to compensate: untouched, bit for bit (the graph is kept warm anyway).
    int done = 0;
    while (done < numSamples)
    {
        const int n = std::min(numSamples - done, kMaxBlock);
        float* l = left + done;
        float* r = right + done;

        std::copy(l, l + n, scratchL_.begin());
        std::copy(r, r + n, scratchR_.begin());
        graph_.process(scratchL_.data(), scratchR_.data(), n);

        if (!settledOriginal)
        {
            const auto size = static_cast<int>(delayL_.size());
            for (int i = 0; i < n; ++i)
            {
                // original path, delayed by the prepared path's latency
                float oL = l[i], oR = r[i];
                if (latency_ > 0)
                {
                    delayL_[static_cast<std::size_t>(delayPos_)] = oL;
                    delayR_[static_cast<std::size_t>(delayPos_)] = oR;
                    const int read = (delayPos_ - latency_ + size) % size;
                    oL = delayL_[static_cast<std::size_t>(read)];
                    oR = delayR_[static_cast<std::size_t>(read)];
                    delayPos_ = (delayPos_ + 1) % size;
                }
                if (mix_ < mixTarget)
                    mix_ = std::min(mixTarget, mix_ + mixStep_);
                else if (mix_ > mixTarget)
                    mix_ = std::max(mixTarget, mix_ - mixStep_);
                const double comp = compensation_.load(std::memory_order_relaxed);
                compensationSmoothed_ = comp + (compensationSmoothed_ - comp) * compCoef_;
                const double pL = static_cast<double>(scratchL_[static_cast<std::size_t>(i)]) * compensationSmoothed_;
                const double pR = static_cast<double>(scratchR_[static_cast<std::size_t>(i)]) * compensationSmoothed_;
                l[i] = static_cast<float>(oL + (pL - static_cast<double>(oL)) * mix_);
                r[i] = static_cast<float>(oR + (pR - static_cast<double>(oR)) * mix_);
            }
        }
        done += n;
    }
}
} // namespace reeltease::audio
