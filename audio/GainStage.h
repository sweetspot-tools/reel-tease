#pragma once

namespace reeltease::audio
{
// A gain in dB applied to a stereo pair, smoothed so a change made while playing never clicks. 0 dB passes samples
// through untouched. There is no limiter: what comes out can be above full scale, and the caller counts it.
// Audio thread only.
class GainStage
{
public:
    void prepare(double sampleRate) noexcept;
    void snapToDb(double db) noexcept;      // jump there at once (start of a track)
    void setTargetDb(double db) noexcept;   // glide there
    void process(float* left, float* right, int numSamples) noexcept;
    float currentLinear() const noexcept { return current; }

private:
    float current = 1.0f;
    float target = 1.0f;
    double lastDb = 0.0;
    float coefficient = 0.0f; // one-pole smoothing, about 5 ms
};
} // namespace reeltease::audio
