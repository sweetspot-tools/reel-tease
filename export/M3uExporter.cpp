#include "M3uExporter.h"

#include <cmath>

namespace reeltease
{
namespace
{
juce::String safeBaseName(std::string_view name)
{
    auto s = juce::String::fromUTF8(name.data(), static_cast<int>(name.size()));
    juce::String out;
    for (auto c : s)
        out += (c < 32 || juce::String("/\\:*?\"<>|").containsChar(c)) ? juce::juce_wchar('_') : c;
    // Leading dots would hide the file or climb out of the folder.
    out = out.trim().trimCharactersAtStart(".").trim();
    out = out.replace("__", "_");
    return out.isEmpty() ? juce::String("cassette") : out;
}

juce::String trackPath(const Track& t, const juce::File& directory)
{
    const juce::File file(juce::String::fromUTF8(t.path.c_str()));
    if (file.isAChildOf(directory))
        return file.getRelativePathFrom(directory).replaceCharacter('\\', '/');
    return file.getFullPathName().replaceCharacter('\\', '/');
}

juce::String playlist(const TapeSide& side, const juce::File& directory, std::vector<std::string>& warnings,
                      const char* sideName, const std::vector<std::string>* counters)
{
    juce::String text = "#EXTM3U\n";
    const bool withCounters = counters != nullptr && counters->size() == side.tracks.size();
    std::size_t index = 0;
    for (const auto& t : side.tracks)
    {
        if (withCounters && !(*counters)[index].empty())
            text << "# tape counter " << juce::String::fromUTF8((*counters)[index].c_str()) << "\n";
        ++index;
        const auto title = juce::String::fromUTF8(t.title.c_str());
        const auto artist = juce::String::fromUTF8(t.artist.c_str());
        const auto seconds = static_cast<long long>(std::llround(t.duration.seconds()));
        text << "#EXTINF:" << juce::String(seconds) << "," << (artist.isEmpty() ? title : artist + " - " + title) << "\n";
        text << trackPath(t, directory) << "\n";
        if (!juce::File(juce::String::fromUTF8(t.path.c_str())).existsAsFile())
            warnings.push_back(std::string("Side ") + sideName + ": file not found: " +
                               juce::File(juce::String::fromUTF8(t.path.c_str())).getFileName().toStdString());
    }
    return text;
}
} // namespace

ExportResult exportM3u8(const CassetteProject& project, const juce::File& directory, std::string_view baseName,
                        const ExportCounters* counters)
{
    ExportResult r;
    if (!directory.isDirectory())
    {
        r.error = "The destination folder does not exist.";
        return r;
    }
    if (project.sideA.tracks.empty() && project.sideB.tracks.empty())
    {
        r.error = "There are no tracks on side A or side B to export.";
        return r;
    }

    const auto base = safeBaseName(baseName);
    bool counterNoted = false;
    struct Item { const TapeSide* side; const char* name; };
    for (const auto& item : { Item { &project.sideA, "A" }, Item { &project.sideB, "B" } })
    {
        if (item.side->tracks.empty())
        {
            r.warnings.push_back(std::string("Side ") + item.name + " is empty: no playlist written for it.");
            continue;
        }
        const auto file = directory.getChildFile(base + " - side " + item.name + ".m3u8");
        const auto* sideCounters = counters == nullptr ? nullptr : (item.side == &project.sideA ? &counters->sideA : &counters->sideB);
        const auto text = playlist(*item.side, directory, r.warnings, item.name, sideCounters);
        if (sideCounters != nullptr && sideCounters->size() == item.side->tracks.size() && !counterNoted)
        {
            for (const auto& c : *sideCounters)
                if (!c.empty()) { counterNoted = true; break; }
        }
        if (!file.replaceWithData(text.toRawUTF8(), text.getNumBytesAsUTF8()))
        {
            r.error = "Could not write " + file.getFileName().toStdString();
            return r;
        }
        r.written.push_back(file);
    }
    if (counterNoted)
        r.warnings.push_back("The tape counter values are estimates from the deck's calibration, written as comments.");
    r.warnings.push_back("M3U8 keeps the order only: it cannot carry per-track gain or the custom silence between tracks.");
    r.ok = true;
    return r;
}
} // namespace reeltease
