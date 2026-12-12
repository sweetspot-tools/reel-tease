#include "SignalAligner.h"

#include <algorithm>
#include <cmath>

#include "Fft.h"

namespace reeltease::calibration
{
namespace
{
// Normalised cross-correlation at every lag: corr / (|reference| * |window|).
std::vector<double> normalised(const std::vector<float>& reference, const std::vector<float>& capture)
{
    auto corr = crossCorrelate(reference, capture);
    if (corr.empty())
        return corr;
    double refEnergy = 0.0;
    for (float v : reference)
        refEnergy += static_cast<double>(v) * v;
    std::vector<double> prefix(capture.size() + 1, 0.0);
    for (std::size_t i = 0; i < capture.size(); ++i)
        prefix[i + 1] = prefix[i] + static_cast<double>(capture[i]) * capture[i];
    for (std::size_t k = 0; k < corr.size(); ++k)
    {
        const double window = prefix[k + reference.size()] - prefix[k];
        const double denom = std::sqrt(refEnergy * window);
        corr[k] = denom > 1.0e-18 ? corr[k] / denom : 0.0;
    }
    return corr;
}
} // namespace

AlignResult alignSignal(const std::vector<float>& reference, const std::vector<float>& capture)
{
    AlignResult r;
    const auto corr = normalised(reference, capture);
    if (corr.empty())
        return r;
    std::size_t best = 0;
    for (std::size_t k = 1; k < corr.size(); ++k)
        if (std::abs(corr[k]) > std::abs(corr[best]))
            best = k;
    r.confidence = std::min(1.0, std::abs(corr[best]));
    r.offset = static_cast<std::int64_t>(best);
    r.inverted = corr[best] < 0.0;
    r.found = r.confidence >= kMinAlignConfidence;

    // The strongest peak away from the main lobe (a quarter of the reference length either side).
    const auto guard = static_cast<std::size_t>(reference.size() / 4);
    double other = 0.0;
    for (std::size_t k = 0; k < corr.size(); ++k)
    {
        if (k + guard >= best && k <= best + guard)
            continue;
        other = std::max(other, std::abs(corr[k]));
    }
    r.secondPeakRatio = r.confidence > 0.0 ? other / std::abs(corr[best]) : 0.0;
    return r;
}

std::vector<std::vector<double>> normalisedCorrelationMany(const std::vector<std::vector<float>>& refs, const std::vector<float>& capture)
{
    auto all = crossCorrelateMany(refs, capture);
    std::vector<double> prefix(capture.size() + 1, 0.0);
    for (std::size_t i = 0; i < capture.size(); ++i)
        prefix[i + 1] = prefix[i] + static_cast<double>(capture[i]) * capture[i];
    for (std::size_t r = 0; r < refs.size(); ++r)
    {
        double refEnergy = 0.0;
        for (float v : refs[r])
            refEnergy += static_cast<double>(v) * v;
        auto& corr = all[r];
        for (std::size_t k = 0; k < corr.size(); ++k)
        {
            const double window = prefix[k + refs[r].size()] - prefix[k];
            const double denom = std::sqrt(refEnergy * window);
            corr[k] = denom > 1.0e-18 ? corr[k] / denom : 0.0;
        }
    }
    return all;
}

std::vector<double> normalisedCorrelation(const std::vector<float>& reference, const std::vector<float>& capture)
{
    return normalised(reference, capture);
}

std::vector<std::int64_t> peakLags(const std::vector<double>& corr, double fraction, std::size_t guard)
{
    std::vector<std::int64_t> out;
    double best = 0.0;
    for (double v : corr)
        best = std::max(best, std::abs(v));
    if (best <= 0.0)
        return out;
    const double floor = best * fraction;
    for (std::size_t k = 0; k < corr.size(); ++k)
    {
        if (std::abs(corr[k]) < floor)
            continue;
        // the highest point of this peak, then skip past its lobe
        std::size_t top = k;
        for (std::size_t j = k; j < corr.size() && j <= k + guard; ++j)
            if (std::abs(corr[j]) > std::abs(corr[top]))
                top = j;
        out.push_back(static_cast<std::int64_t>(top));
        k = top + guard;
    }
    return out;
}

double correlationAt(const std::vector<float>& reference, const std::vector<float>& capture, std::int64_t offset)
{
    const auto corr = normalised(reference, capture);
    if (offset < 0 || static_cast<std::size_t>(offset) >= corr.size())
        return 0.0;
    return corr[static_cast<std::size_t>(offset)];
}
} // namespace reeltease::calibration
