#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>

#include "Duration.h"

namespace reeltease
{
class AnalysisCache;

// Cooperative cancellation (own types: std::stop_token is not available on every supported standard library).
class StopToken
{
public:
    StopToken() = default;
    bool stopRequested() const noexcept { return flag && flag->load(std::memory_order_relaxed); }

private:
    friend class StopSource;
    std::shared_ptr<std::atomic<bool>> flag;
};

class StopSource
{
public:
    StopSource() : flag(std::make_shared<std::atomic<bool>>(false)) {}
    StopToken token() const
    {
        StopToken t;
        t.flag = flag;
        return t;
    }
    void requestStop() noexcept { flag->store(true, std::memory_order_relaxed); }

private:
    std::shared_ptr<std::atomic<bool>> flag;
};

// Identity of a file on disk for caching: when any part changes, earlier results no longer apply.
struct FileKey
{
    std::string canonicalPath;
    std::int64_t sizeBytes = 0;
    std::int64_t modifiedMillis = 0;

    static FileKey of(const juce::File& file);
    bool operator==(const FileKey&) const = default;
};

struct AudioFileInfo
{
    FileKey key;
    juce::File file;
    Duration duration;
    double sampleRate = 0.0;
    unsigned channels = 0;
    unsigned bitsPerSample = 0;
    std::string format; // e.g. "WAV file"
    std::string title;  // from the tags, else the file name without its extension
    std::string artist;
    std::string album;
};

enum class InspectionStatus
{
    Ok,
    Missing,     // the file does not exist
    Unsupported, // no decoder for this kind of file
    Unreadable,  // a decoder exists but the file is damaged or empty
    Duplicate    // the same file (same canonical path) already appears earlier in the batch
};

struct FileInspection
{
    juce::File file;
    InspectionStatus status = InspectionStatus::Ok;
    std::optional<AudioFileInfo> info; // set when status is Ok
    std::string warning;               // set when it is not
};

struct InspectionResult
{
    std::vector<FileInspection> files; // one per file looked at, in input order
    bool cancelled = false;            // stopped early: the files after the last entry were not looked at
};

using InspectionProgress = std::function<void(std::size_t done, std::size_t total)>;

// Inspects one file. Never throws on a bad file: the status says what is wrong.
FileInspection inspectAudioFile(const juce::File& file);

// Inspects the batch in order, stopping at the next file once `stop` is requested. A bad file gets a warning and the
// batch goes on. With a cache, files whose path, size and modification time are unchanged are answered from it.
InspectionResult inspectAudioFiles(const std::vector<juce::File>& files, StopToken stop,
                                   InspectionProgress progress = {}, AnalysisCache* cache = nullptr);

// Runs a batch on a worker thread. The callback is called on that thread, once, when the batch ends (finished or
// cancelled); marshal to the UI thread there. Destroying the job cancels it and waits.
class AudioInspectionJob
{
public:
    using Done = std::function<void(InspectionResult)>;

    AudioInspectionJob() = default;
    AudioInspectionJob(const AudioInspectionJob&) = delete;
    AudioInspectionJob& operator=(const AudioInspectionJob&) = delete;
    ~AudioInspectionJob();

    // Cancels a batch still running, then starts this one.
    void start(std::vector<juce::File> files, Done done, AnalysisCache* cache = nullptr);
    void cancel();

private:
    void join();

    StopSource stop;
    std::thread worker;
};
} // namespace reeltease
