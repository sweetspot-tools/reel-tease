#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <future>

#include "AnalysisCache.h"
#include "AudioFileInspector.h"

using namespace reeltease;

namespace
{
// Scratch folder removed when the test ends.
struct TempDir
{
    juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                         .getChildFile("reel-tease-test-" + juce::Uuid().toString());
    TempDir() { dir.createDirectory(); }
    ~TempDir() { dir.deleteRecursively(); }
    juce::File sub(const juce::String& name) const
    {
        auto d = dir.getChildFile(name);
        d.createDirectory();
        return d;
    }
};

// A sine of `frames` frames, written through JUCE so the tests need no binary fixtures.
juce::File writeTone(const juce::File& file, juce::AudioFormat& format, int frames, double sampleRate = 44100.0,
                     int channels = 2, const juce::StringPairArray& tags = {})
{
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> out(file.createOutputStream());
    REQUIRE(out != nullptr);
    std::unique_ptr<juce::AudioFormatWriter> writer(
        format.createWriterFor(out.get(), sampleRate, static_cast<unsigned>(channels), 16, tags, 0));
    REQUIRE(writer != nullptr);
    out.release(); // owned by the writer now
    juce::AudioBuffer<float> buffer(channels, frames);
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < frames; ++i)
            buffer.setSample(c, i, 0.25f * std::sin(0.05f * static_cast<float>(i)));
    REQUIRE(writer->writeFromAudioSampleBuffer(buffer, 0, frames));
    writer.reset();
    return file;
}

juce::File writeWav(const juce::File& file, int frames, double sampleRate = 44100.0, int channels = 2)
{
    juce::WavAudioFormat wav;
    return writeTone(file, wav, frames, sampleRate, channels);
}
} // namespace

TEST_CASE("inspection reads duration, format and falls back to the file name for the title", "[files]")
{
    TempDir tmp;
    const auto file = writeWav(tmp.dir.getChildFile("Golden Brown.wav"), 11025); // 0.25 s at 44.1 kHz
    const auto result = inspectAudioFiles({ file }, StopToken());
    REQUIRE(result.files.size() == 1);
    const auto& f = result.files[0];
    REQUIRE(f.status == InspectionStatus::Ok);
    REQUIRE(f.info.has_value());
    CHECK(f.info->duration == Duration::fromMicros(250000));
    CHECK(f.info->sampleRate == 44100.0);
    CHECK(f.info->channels == 2);
    CHECK(f.info->title == "Golden Brown");
    CHECK(f.warning.empty());
}

TEST_CASE("fractional durations are exact to the microsecond", "[files]")
{
    TempDir tmp;
    // 22051 frames at 44.1 kHz = 0.500022675... s, rounded to the nearest microsecond.
    const auto file = writeWav(tmp.dir.getChildFile("odd.wav"), 22051);
    const auto result = inspectAudioFiles({ file }, StopToken());
    REQUIRE(result.files[0].status == InspectionStatus::Ok);
    CHECK(result.files[0].info->duration == Duration::fromMicros(500023));
}

TEST_CASE("tags in the file win over the file name", "[files]")
{
    TempDir tmp;
    juce::StringPairArray tags;
    tags.set(juce::OggVorbisAudioFormat::id3title, "Atmosphere");
    tags.set(juce::OggVorbisAudioFormat::id3artist, "Joy Division");
    tags.set(juce::OggVorbisAudioFormat::id3album, "Closer");
    juce::OggVorbisAudioFormat ogg;
    const auto file = writeTone(tmp.dir.getChildFile("track04.ogg"), ogg, 44100, 44100.0, 2, tags);
    const auto result = inspectAudioFiles({ file }, StopToken());
    REQUIRE(result.files[0].status == InspectionStatus::Ok);
    CHECK(result.files[0].info->title == "Atmosphere");
    CHECK(result.files[0].info->artist == "Joy Division");
    CHECK(result.files[0].info->album == "Closer");
}

TEST_CASE("the same file name in different folders stays distinct", "[files]")
{
    TempDir tmp;
    const auto a = writeWav(tmp.sub("a").getChildFile("intro.wav"), 44100);
    const auto b = writeWav(tmp.sub("b").getChildFile("intro.wav"), 22050);
    const auto result = inspectAudioFiles({ a, b }, StopToken());
    REQUIRE(result.files.size() == 2);
    CHECK(result.files[0].status == InspectionStatus::Ok);
    CHECK(result.files[1].status == InspectionStatus::Ok);
    CHECK(result.files[0].info->key.canonicalPath != result.files[1].info->key.canonicalPath);
    CHECK(result.files[0].info->duration == Duration::fromSeconds(1.0));
    CHECK(result.files[1].info->duration == Duration::fromSeconds(0.5));
}

TEST_CASE("the same file listed twice is reported once", "[files]")
{
    TempDir tmp;
    const auto a = writeWav(tmp.dir.getChildFile("a.wav"), 4410);
    const auto result = inspectAudioFiles({ a, a }, StopToken());
    REQUIRE(result.files.size() == 2);
    CHECK(result.files[0].status == InspectionStatus::Ok);
    CHECK(result.files[1].status == InspectionStatus::Duplicate);
    CHECK_FALSE(result.files[1].warning.empty());
}

TEST_CASE("bad files get a warning and never stop the batch", "[files]")
{
    TempDir tmp;
    const auto good = writeWav(tmp.dir.getChildFile("good.wav"), 4410);
    const auto notAudio = tmp.dir.getChildFile("notes.txt");
    notAudio.replaceWithText("not audio");
    const auto corrupt = tmp.dir.getChildFile("corrupt.wav");
    corrupt.replaceWithText("RIFF this is not a wave file at all");
    const auto missing = tmp.dir.getChildFile("missing.wav");
    const auto good2 = writeWav(tmp.dir.getChildFile("good2.wav"), 4410);

    const auto result = inspectAudioFiles({ good, notAudio, corrupt, missing, good2 }, StopToken());
    REQUIRE(result.files.size() == 5);
    CHECK(result.files[0].status == InspectionStatus::Ok);
    CHECK(result.files[1].status == InspectionStatus::Unsupported);
    CHECK(result.files[2].status == InspectionStatus::Unreadable);
    CHECK(result.files[3].status == InspectionStatus::Missing);
    CHECK(result.files[4].status == InspectionStatus::Ok);
    for (int i : { 1, 2, 3 })
    {
        CHECK_FALSE(result.files[static_cast<size_t>(i)].warning.empty());
        CHECK_FALSE(result.files[static_cast<size_t>(i)].info.has_value());
    }
    CHECK_FALSE(result.cancelled);
}

TEST_CASE("cancellation stops the batch and says so", "[files]")
{
    TempDir tmp;
    std::vector<juce::File> files;
    for (int i = 0; i < 5; ++i)
        files.push_back(writeWav(tmp.dir.getChildFile("t" + juce::String(i) + ".wav"), 4410));

    SECTION("before it starts")
    {
        StopSource stop;
        stop.requestStop();
        const auto result = inspectAudioFiles(files, stop.token());
        CHECK(result.cancelled);
        CHECK(result.files.empty());
    }
    SECTION("between two files")
    {
        StopSource stop;
        const auto result = inspectAudioFiles(files, stop.token(), [&](std::size_t done, std::size_t total) {
            CHECK(total == 5);
            if (done == 2)
                stop.requestStop();
        });
        CHECK(result.cancelled);
        CHECK(result.files.size() == 2);
    }
}

TEST_CASE("the cache returns a hit only while path, size and modification time are unchanged", "[files]")
{
    TempDir tmp;
    const auto file = writeWav(tmp.dir.getChildFile("a.wav"), 44100);
    AnalysisCache cache;

    auto first = inspectAudioFiles({ file }, StopToken(), {}, &cache);
    REQUIRE(first.files[0].status == InspectionStatus::Ok);
    CHECK(cache.misses() == 1);
    CHECK(cache.hits() == 0);

    auto second = inspectAudioFiles({ file }, StopToken(), {}, &cache);
    CHECK(cache.hits() == 1);
    CHECK(second.files[0].info->duration == first.files[0].info->duration);

    // The file is replaced by a different one of the same name: size changes, the cache must not answer.
    writeWav(file, 22050);
    auto third = inspectAudioFiles({ file }, StopToken(), {}, &cache);
    CHECK(cache.misses() == 2);
    CHECK(third.files[0].info->duration == Duration::fromSeconds(0.5));

    // Same size, newer modification time: also a miss.
    const auto before = cache.misses();
    file.setLastModificationTime(file.getLastModificationTime() + juce::RelativeTime::seconds(30));
    inspectAudioFiles({ file }, StopToken(), {}, &cache);
    CHECK(cache.misses() == before + 1);

    cache.clear();
    CHECK(cache.size() == 0);
}

TEST_CASE("the inspection job runs off the calling thread and can be cancelled", "[files]")
{
    TempDir tmp;
    std::vector<juce::File> files;
    for (int i = 0; i < 3; ++i)
        files.push_back(writeWav(tmp.dir.getChildFile("t" + juce::String(i) + ".wav"), 4410));

    SECTION("completes")
    {
        std::promise<InspectionResult> done;
        auto future = done.get_future();
        AudioInspectionJob job;
        const auto caller = std::this_thread::get_id();
        std::thread::id worker;
        job.start(files, [&](InspectionResult r) {
            worker = std::this_thread::get_id();
            done.set_value(std::move(r));
        });
        REQUIRE(future.wait_for(std::chrono::seconds(10)) == std::future_status::ready);
        const auto result = future.get();
        CHECK(result.files.size() == 3);
        CHECK(worker != caller);
    }
    SECTION("cancel before it can finish")
    {
        std::promise<InspectionResult> done;
        auto future = done.get_future();
        AudioInspectionJob job;
        job.cancel();
        job.start(files, [&](InspectionResult r) { done.set_value(std::move(r)); });
        job.cancel();
        REQUIRE(future.wait_for(std::chrono::seconds(10)) == std::future_status::ready);
        // Either it was stopped in time or it had already finished; never a partial result marked as complete.
        const auto result = future.get();
        CHECK((result.cancelled || result.files.size() == 3));
    }
}
