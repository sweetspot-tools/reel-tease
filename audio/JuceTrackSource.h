#pragma once

#include <memory>

#include <juce_audio_formats/juce_audio_formats.h>

#include "TrackSource.h"

namespace reeltease::audio
{
// A decoded file through JUCE's audio formats (WAV, AIFF, FLAC, Ogg, MP3...), delivered as stereo float.
class JuceTrackSource final : public TrackSource
{
public:
    explicit JuceTrackSource(std::unique_ptr<juce::AudioFormatReader> reader);

    TrackSourceInfo info() const override;
    std::int64_t read(float* left, float* right, std::int64_t start, std::int64_t count) override;

private:
    std::unique_ptr<juce::AudioFormatReader> reader;
};

class JuceTrackSourceFactory final : public TrackSourceFactory
{
public:
    explicit JuceTrackSourceFactory(juce::AudioFormatManager& manager) : formats(manager) {}
    std::unique_ptr<TrackSource> open(const Track& track, std::string& error) override;

private:
    juce::AudioFormatManager& formats;
};
} // namespace reeltease::audio
