#pragma once

#include <atomic>
#include <cstddef>
#include <map>
#include <mutex>
#include <optional>
#include <string>

#include "AudioFileInspector.h"

namespace reeltease
{
// Remembers what was learned about a file, valid only while the file's canonical path, size and modification time
// are the ones it was learned at. In memory; a result for a changed file is never returned.
class AnalysisCache
{
public:
    std::optional<AudioFileInfo> find(const juce::File& file);
    void store(const AudioFileInfo& info);
    void clear();
    std::size_t size() const;

    std::size_t hits() const noexcept { return hitCount; }
    std::size_t misses() const noexcept { return missCount; }

private:
    mutable std::mutex mutex;
    std::map<std::string, AudioFileInfo> entries; // by canonical path
    std::atomic<std::size_t> hitCount { 0 };
    std::atomic<std::size_t> missCount { 0 };
};
} // namespace reeltease
