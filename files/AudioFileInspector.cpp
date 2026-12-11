#include "AudioFileInspector.h"

#include <cmath>
#include <filesystem>
#include <initializer_list>
#include <set>

#include "AnalysisCache.h"

namespace reeltease
{
namespace
{
std::string canonicalPathOf(const juce::File& file)
{
    namespace fs = std::filesystem;
    const auto full = file.getFullPathName().toStdString();
    std::error_code ec;
    const std::u8string utf8(full.begin(), full.end());
    const auto canonical = fs::weakly_canonical(fs::path(utf8), ec);
    if (ec)
        return full;
    const auto text = canonical.u8string();
    return std::string(text.begin(), text.end());
}

// Tag lookup that ignores case and tries each name in turn: JUCE's readers call the same tag "title", "id3title" or
// (WAV INFO chunks) "INAM", depending on the container.
std::string tag(const juce::StringPairArray& values, std::initializer_list<const char*> names)
{
    for (const auto* name : names)
        for (const auto& key : values.getAllKeys())
            if (key.equalsIgnoreCase(name) && values[key].trim().isNotEmpty())
                return values[key].trim().toStdString();
    return {};
}

FileInspection failure(const juce::File& file, InspectionStatus status, std::string warning)
{
    FileInspection r;
    r.file = file;
    r.status = status;
    r.warning = std::move(warning);
    return r;
}
} // namespace

FileKey FileKey::of(const juce::File& file)
{
    FileKey k;
    k.canonicalPath = canonicalPathOf(file);
    k.sizeBytes = file.getSize();
    k.modifiedMillis = file.getLastModificationTime().toMilliseconds();
    return k;
}

FileInspection inspectAudioFile(const juce::File& file)
{
    const auto name = file.getFileName().toStdString();
    if (!file.existsAsFile())
        return failure(file, InspectionStatus::Missing, "File not found: " + name);

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    if (formats.findFormatForFileExtension(file.getFileExtension()) == nullptr)
        return failure(file, InspectionStatus::Unsupported, "Not a supported audio file: " + name);

    const std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
        return failure(file, InspectionStatus::Unreadable, "Damaged or empty audio file: " + name);

    AudioFileInfo info;
    info.key = FileKey::of(file);
    info.file = file;
    info.duration = Duration::fromMicros(static_cast<std::int64_t>(
        std::llround(static_cast<long double>(reader->lengthInSamples) * 1.0e6L / reader->sampleRate)));
    info.sampleRate = reader->sampleRate;
    info.channels = reader->numChannels;
    info.bitsPerSample = reader->bitsPerSample;
    info.format = reader->getFormatName().toStdString();
    info.title = tag(reader->metadataValues, { "title", "id3title", "INAM" });
    if (info.title.empty())
        info.title = file.getFileNameWithoutExtension().toStdString();
    info.artist = tag(reader->metadataValues, { "artist", "id3artist", "IART" });
    info.album = tag(reader->metadataValues, { "album", "id3album", "IPRD" });

    FileInspection r;
    r.file = file;
    r.status = InspectionStatus::Ok;
    r.info = std::move(info);
    return r;
}

InspectionResult inspectAudioFiles(const std::vector<juce::File>& files, StopToken stop, InspectionProgress progress,
                                   AnalysisCache* cache)
{
    InspectionResult result;
    std::set<std::string> seen;
    for (std::size_t i = 0; i < files.size(); ++i)
    {
        if (stop.stopRequested())
        {
            result.cancelled = true;
            break;
        }
        const auto& file = files[i];
        if (file.existsAsFile() && !seen.insert(canonicalPathOf(file)).second)
        {
            result.files.push_back(
                failure(file, InspectionStatus::Duplicate, "Already in the list: " + file.getFileName().toStdString()));
        }
        else if (const auto cached = cache ? cache->find(file) : std::nullopt)
        {
            FileInspection r;
            r.file = file;
            r.info = *cached;
            result.files.push_back(std::move(r));
        }
        else
        {
            auto r = inspectAudioFile(file);
            if (cache && r.info)
                cache->store(*r.info);
            result.files.push_back(std::move(r));
        }
        if (progress)
            progress(i + 1, files.size());
    }
    return result;
}

AudioInspectionJob::~AudioInspectionJob()
{
    cancel();
}

void AudioInspectionJob::join()
{
    if (worker.joinable())
        worker.join();
}

void AudioInspectionJob::cancel()
{
    stop.requestStop();
    join();
}

void AudioInspectionJob::start(std::vector<juce::File> files, Done done, AnalysisCache* cache)
{
    cancel();
    stop = StopSource();
    worker = std::thread([files = std::move(files), done = std::move(done), cache, token = stop.token()] {
        auto result = inspectAudioFiles(files, token, {}, cache);
        if (done)
            done(std::move(result));
    });
}
} // namespace reeltease
