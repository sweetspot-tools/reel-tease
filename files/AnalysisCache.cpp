#include "AnalysisCache.h"

namespace reeltease
{
std::optional<AudioFileInfo> AnalysisCache::find(const juce::File& file)
{
    const auto key = FileKey::of(file);
    {
        std::lock_guard lock(mutex);
        const auto it = entries.find(key.canonicalPath);
        if (it != entries.end() && it->second.key == key)
        {
            ++hitCount;
            return it->second;
        }
    }
    ++missCount;
    return std::nullopt;
}

void AnalysisCache::store(const AudioFileInfo& info)
{
    std::lock_guard lock(mutex);
    entries[info.key.canonicalPath] = info;
}

void AnalysisCache::clear()
{
    std::lock_guard lock(mutex);
    entries.clear();
}

std::size_t AnalysisCache::size() const
{
    std::lock_guard lock(mutex);
    return entries.size();
}
} // namespace reeltease
