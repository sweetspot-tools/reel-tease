#include "GainStage.h"

#include <cmath>

namespace reeltease::audio
{
namespace
{
float linearFrom(double db) noexcept { return static_cast<float>(std::pow(10.0, db / 20.0)); }
bool same(float a, float b) noexcept { return !(a < b) && !(a > b); }
} // namespace

void GainStage::prepare(double sampleRate) noexcept
{
    constexpr double kSeconds = 0.005;
    coefficient = static_cast<float>(1.0 - std::exp(-1.0 / (kSeconds * sampleRate)));
}

void GainStage::snapToDb(double db) noexcept
{
    lastDb = db;
    current = target = linearFrom(db);
}

void GainStage::setTargetDb(double db) noexcept
{
    if (!(db < lastDb) && !(db > lastDb))
        return; // unchanged: skip the pow()
    lastDb = db;
    target = linearFrom(db);
}

void GainStage::process(float* left, float* right, int numSamples) noexcept
{
    if (same(current, target))
    {
        if (same(current, 1.0f))
            return;
        for (int i = 0; i < numSamples; ++i)
        {
            left[i] *= current;
            right[i] *= current;
        }
        return;
    }

    for (int i = 0; i < numSamples; ++i)
    {
        current += (target - current) * coefficient;
        // Close enough: settle on the target exactly, and never step past it.
        if (std::abs(target - current) < 1.0e-7f)
            current = target;
        left[i] *= current;
        right[i] *= current;
    }
}
} // namespace reeltease::audio
