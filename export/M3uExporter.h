#pragma once

#include <string>
#include <string_view>
#include <vector>

#include <juce_core/juce_core.h>

#include "CassetteProject.h"

namespace reeltease
{
struct ExportResult
{
    bool ok = false;
    std::string error;                 // set when !ok
    std::vector<juce::File> written;   // one file per non-empty side
    std::vector<std::string> warnings; // always includes what M3U8 cannot carry
};

// Writes "<baseName> - side A.m3u8" and "<baseName> - side B.m3u8" into `directory`: UTF-8, paths relative to the
// directory when the track lies under it, otherwise absolute. Order is the side order. Missing audio files stay in
// the list and are reported. An empty side writes nothing.
//
// `counters`, when given, holds the estimated tape counter at the start of each track, one string per track of the side
// ("~119", empty for none). It is written as a comment line before the track, which players ignore; sizes that do not
// match the side are ignored.
struct ExportCounters
{
    std::vector<std::string> sideA, sideB;
};
ExportResult exportM3u8(const CassetteProject& project, const juce::File& directory, std::string_view baseName,
                        const ExportCounters* counters = nullptr);
} // namespace reeltease
