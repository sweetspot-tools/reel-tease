#include "JuceTrackSource.h"

#include <algorithm>

namespace reeltease::audio
{
JuceTrackSource::JuceTrackSource(std::unique_ptr<juce::AudioFormatReader> r) : reader(std::move(r)) {}

TrackSourceInfo JuceTrackSource::info() const
{
    return {static_cast<std::int64_t>(reader->lengthInSamples), reader->sampleRate};
}

std::int64_t JuceTrackSource::read(float* left, float* right, std::int64_t start, std::int64_t count)
{
    const auto available = std::max<std::int64_t>(0, static_cast<std::int64_t>(reader->lengthInSamples) - start);
    const auto n = std::min(count, available);
    if (n <= 0)
        return 0;

    float* channels[2] = {left, right};
    const int wanted = reader->numChannels >= 2 ? 2 : 1;
    if (!reader->read(channels, wanted, start, static_cast<int>(n)))
        return 0;
    if (wanted == 1)
        std::copy(left, left + n, right); // mono is played on both channels
    return n;
}

std::unique_ptr<TrackSource> JuceTrackSourceFactory::open(const Track& track, std::string& error)
{
    const juce::File file(juce::String::fromUTF8(track.path.c_str()));
    if (!file.existsAsFile())
    {
        error = "file not found";
        return nullptr;
    }
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (!reader)
    {
        error = "file cannot be decoded";
        return nullptr;
    }
    return std::make_unique<JuceTrackSource>(std::move(reader));
}
} // namespace reeltease::audio
