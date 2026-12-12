#include "SequenceContext.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace reeltease::preparation
{
bool usable(const EngineInput& i) noexcept
{
    return i.evidence.valid && !i.stale && i.evidence.confidence >= 0.2 && std::isfinite(i.evidence.lufs);
}

SequenceContext makeSequenceContext(const std::vector<EngineInput>& inputs)
{
    std::vector<double> loudness;
    for (const auto& i : inputs)
        if (usable(i))
            loudness.push_back(i.evidence.lufs);

    SequenceContext c;
    c.analysed = static_cast<int>(loudness.size());
    if (loudness.empty())
        return c;
    std::sort(loudness.begin(), loudness.end());
    c.spreadDb = loudness.back() - loudness.front();
    const auto n = loudness.size();
    c.referenceLufs = n % 2 == 1 ? loudness[n / 2] : 0.5 * (loudness[n / 2 - 1] + loudness[n / 2]);
    c.hasReference = n >= 2;
    return c;
}

std::string describe(const SequenceContext& c)
{
    char buf[160];
    if (c.analysed == 0)
        return "No track could be analysed: nothing to compare.";
    if (!c.hasReference)
        return "Only one track is analysed: loudness cannot be judged relative to the others.";
    std::snprintf(buf, sizeof buf, "Reference %.1f LUFS (median of %d tracks); the tracks span %.1f dB.", c.referenceLufs, c.analysed,
                  c.spreadDb);
    return buf;
}
} // namespace reeltease::preparation
