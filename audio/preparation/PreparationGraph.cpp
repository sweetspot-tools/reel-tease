#include "PreparationGraph.h"

#include <algorithm>
#include <cmath>

namespace reeltease::audio
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kToneCrossoverHz = 650.0;
constexpr double kSubsonicHz = 20.0;
constexpr double kBypassFadeSeconds = 0.02;

double dbToLinear(double db) noexcept { return std::pow(10.0, db / 20.0); }
double smoothingCoef(double seconds, double rate) noexcept { return std::exp(-1.0 / (seconds * rate)); }
} // namespace

PreparationGraph::PreparationGraph() noexcept
{
    prepare(48000.0);
}

void PreparationGraph::prepare(double sampleRate) noexcept
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    gainCoef_ = smoothingCoef(0.005, sampleRate_);
    glueAttack_ = smoothingCoef(0.030, sampleRate_);
    glueRelease_ = smoothingCoef(0.300, sampleRate_);
    peakRelease_ = smoothingCoef(0.060, sampleRate_);
    wetStep_ = 1.0 / (kBypassFadeSeconds * sampleRate_);
    reset();
    // Re-derive the active configuration's coefficients for the new rate is the caller's job: configure() again.
    for (auto& c : slots_)
        c = Config{};
    published_.store(0, std::memory_order_release);
    active_ = 0;
    cfg_ = Config{};
    wet_ = 0.0;
}

void PreparationGraph::reset() noexcept
{
    ch_[0] = Channel{};
    ch_[1] = Channel{};
    gainSmoothed_ = cfg_.gainLinear;
    glueEnv_ = 0.0;
    peakReduction_ = 0.0;
    reportMaxPeak_dB_.store(0.0, std::memory_order_relaxed);
    reportGlue_dB_.store(0.0, std::memory_order_relaxed);
    reportPeak_dB_.store(0.0, std::memory_order_relaxed);
}

bool PreparationGraph::configure(const PreparationSettings& s, double peakCeilingDb) noexcept
{
    if (!s.valid() || !std::isfinite(peakCeilingDb) || peakCeilingDb > 0.0 || peakCeilingDb < -40.0)
        return false;

    Config c;
    c.dc = s.subsonicFilter;
    c.gainLinear = dbToLinear(s.gainDb);
    c.tone = std::abs(s.toneTiltDb) > 1.0e-9;
    c.glue = s.glueAmount > 1.0e-9;
    c.peak = s.peakControlDb > 1.0e-9;
    c.enabled = !s.neutral();
    if (!c.enabled)
        c = Config{};
    else
    {
        if (c.dc)
        {
            // RBJ high-pass, Butterworth Q
            const double w0 = 2.0 * kPi * kSubsonicHz / sampleRate_;
            const double alpha = std::sin(w0) / (2.0 * 0.70710678118654752);
            const double cw = std::cos(w0);
            const double a0 = 1.0 + alpha;
            c.b0 = (1.0 + cw) / 2.0 / a0;
            c.b1 = -(1.0 + cw) / a0;
            c.b2 = (1.0 + cw) / 2.0 / a0;
            c.a1 = -2.0 * cw / a0;
            c.a2 = (1.0 - alpha) / a0;
        }
        if (c.tone)
        {
            c.toneCoef = std::exp(-2.0 * kPi * kToneCrossoverHz / sampleRate_);
            c.toneLow = dbToLinear(-s.toneTiltDb * 0.5);
            c.toneHigh = dbToLinear(s.toneTiltDb * 0.5);
        }
        if (c.glue)
            c.glueSlope = 1.0 - 1.0 / (1.0 + s.glueAmount); // ratio 1:1 .. 2:1
        if (c.peak)
        {
            c.peakCeilingLinear = dbToLinear(peakCeilingDb);
            c.peakMaxReductionDb = s.peakControlDb;
        }
    }
    slots_[static_cast<std::size_t>(writeSlot_)] = c;
    published_.store(writeSlot_, std::memory_order_release);
    writeSlot_ = (writeSlot_ + 1) % static_cast<int>(slots_.size());
    return true;
}

void PreparationGraph::applyPending() noexcept
{
    const int p = published_.load(std::memory_order_acquire);
    if (p == active_)
        return;
    active_ = p;
    const bool hadGain = cfg_.enabled;
    cfg_ = slots_[static_cast<std::size_t>(p)];
    if (!hadGain)
        gainSmoothed_ = cfg_.gainLinear; // coming from bypass the fade does the work, not a gain glide
}

void PreparationGraph::process(float* left, float* right, int numSamples) noexcept
{
    applyPending();

    // Entirely bypassed and settled: the signal is untouched, bit for bit.
    if (!cfg_.enabled && wet_ <= 0.0)
    {
        reportBypassed_.store(true, std::memory_order_relaxed);
        reportDc_.store(false, std::memory_order_relaxed);
        reportGain_.store(false, std::memory_order_relaxed);
        reportTone_.store(false, std::memory_order_relaxed);
        reportGlue_.store(false, std::memory_order_relaxed);
        reportPeak_.store(false, std::memory_order_relaxed);
        reportGlue_dB_.store(0.0, std::memory_order_relaxed);
        reportPeak_dB_.store(0.0, std::memory_order_relaxed);
        return;
    }

    float* data[2] = {left, right};
    double blockGlue = 0.0, blockPeak = 0.0;
    const double targetGain = cfg_.gainLinear;

    for (int i = 0; i < numSamples; ++i)
    {
        if (cfg_.enabled)
            wet_ = std::min(1.0, wet_ + wetStep_);
        else
            wet_ = std::max(0.0, wet_ - wetStep_);

        double dry[2], x[2];
        for (int c = 0; c < 2; ++c)
        {
            const double in = static_cast<double>(data[c][i]);
            dry[c] = std::isfinite(in) ? in : 0.0;
            x[c] = dry[c];
        }

        // 1. DC / subsonic
        if (cfg_.dc)
            for (int c = 0; c < 2; ++c)
            {
                auto& s = ch_[c];
                const double y = cfg_.b0 * x[c] + cfg_.b1 * s.x1 + cfg_.b2 * s.x2 - cfg_.a1 * s.y1 - cfg_.a2 * s.y2;
                s.x2 = s.x1;
                s.x1 = x[c];
                s.y2 = s.y1;
                s.y1 = y;
                x[c] = y;
            }

        // 2. gain (smoothed)
        gainSmoothed_ = targetGain + (gainSmoothed_ - targetGain) * gainCoef_;
        for (int c = 0; c < 2; ++c)
            x[c] *= gainSmoothed_;

        // 3. tone: a tilt around the crossover
        if (cfg_.tone)
            for (int c = 0; c < 2; ++c)
            {
                auto& s = ch_[c];
                s.lowState = (1.0 - cfg_.toneCoef) * x[c] + cfg_.toneCoef * s.lowState;
                x[c] = cfg_.toneLow * s.lowState + cfg_.toneHigh * (x[c] - s.lowState);
            }

        // 4. glue: gentle density, one detector for both channels so the image does not move
        if (cfg_.glue)
        {
            const double level = std::max(std::abs(x[0]), std::abs(x[1]));
            const double levelDb = level > 1.0e-9 ? 20.0 * std::log10(level) : -180.0;
            const double over = std::max(0.0, levelDb - cfg_.glueThresholdDb);
            const double coef = over > glueEnv_ ? glueAttack_ : glueRelease_;
            glueEnv_ = over + (glueEnv_ - over) * coef;
            const double reduction = glueEnv_ * cfg_.glueSlope;
            blockGlue = std::max(blockGlue, reduction);
            const double g = dbToLinear(-reduction);
            x[0] *= g;
            x[1] *= g;
        }

        // 5. peak control: instant attack, smooth release, never more than the configured reduction, same on both channels
        if (cfg_.peak)
        {
            const double level = std::max(std::abs(x[0]), std::abs(x[1]));
            double needed = 0.0;
            if (level > cfg_.peakCeilingLinear)
                needed = std::min(20.0 * std::log10(level / cfg_.peakCeilingLinear), cfg_.peakMaxReductionDb);
            peakReduction_ = needed >= peakReduction_ ? needed : needed + (peakReduction_ - needed) * peakRelease_;
            blockPeak = std::max(blockPeak, peakReduction_);
            const double g = dbToLinear(-peakReduction_);
            x[0] *= g;
            x[1] *= g;
        }

        for (int c = 0; c < 2; ++c)
        {
            double out = dry[c] + (x[c] - dry[c]) * wet_;
            if (!std::isfinite(out))
                out = 0.0;
            data[c][i] = static_cast<float>(out);
        }
    }

    reportBypassed_.store(false, std::memory_order_relaxed);
    reportDc_.store(cfg_.dc, std::memory_order_relaxed);
    reportGain_.store(std::abs(cfg_.gainLinear - 1.0) > 1.0e-9, std::memory_order_relaxed);
    reportTone_.store(cfg_.tone, std::memory_order_relaxed);
    reportGlue_.store(cfg_.glue, std::memory_order_relaxed);
    reportPeak_.store(cfg_.peak, std::memory_order_relaxed);
    reportGlue_dB_.store(blockGlue, std::memory_order_relaxed);
    reportPeak_dB_.store(blockPeak, std::memory_order_relaxed);
    if (blockPeak > reportMaxPeak_dB_.load(std::memory_order_relaxed))
        reportMaxPeak_dB_.store(blockPeak, std::memory_order_relaxed);
}

PreparationReport PreparationGraph::report() const noexcept
{
    PreparationReport r;
    r.dcActive = reportDc_.load(std::memory_order_relaxed);
    r.gainActive = reportGain_.load(std::memory_order_relaxed);
    r.toneActive = reportTone_.load(std::memory_order_relaxed);
    r.glueActive = reportGlue_.load(std::memory_order_relaxed);
    r.peakActive = reportPeak_.load(std::memory_order_relaxed);
    r.glueReductionDb = reportGlue_dB_.load(std::memory_order_relaxed);
    r.peakReductionDb = reportPeak_dB_.load(std::memory_order_relaxed);
    r.maxPeakReductionDb = reportMaxPeak_dB_.load(std::memory_order_relaxed);
    r.bypassed = reportBypassed_.load(std::memory_order_relaxed);
    return r;
}
} // namespace reeltease::audio
