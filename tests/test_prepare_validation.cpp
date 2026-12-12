// Automatable parts of docs/prepare-for-tape-validation.md: the checks that need no cassette deck and no ears.
#include <cmath>
#include <memory>
#include <thread>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include "AudioEngine.h"
#include "FakeAudioDeviceBackend.h"
#include "JuceTrackSource.h"
#include "PrepareController.h"
#include "TrackMeasurement.h"
#include "preparation/PreparationGraph.h"

using namespace reeltease;
using Catch::Approx;

namespace
{
constexpr double kPi = 3.14159265358979323846;

juce::File writeTone(const juce::File& dir, const juce::String& name, double hz, double dbfs, double seconds)
{
    auto file = dir.getChildFile(name);
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(new juce::FileOutputStream(file), 48000.0, 2, 24, {}, 0));
    REQUIRE(writer != nullptr);
    const int frames = static_cast<int>(seconds * 48000.0);
    juce::AudioBuffer<float> buffer(2, frames);
    const double amp = std::pow(10.0, dbfs / 20.0);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < frames; ++i)
            buffer.setSample(c, i, static_cast<float>(amp * std::sin(2.0 * kPi * hz * i / 48000.0)));
    REQUIRE(writer->writeFromAudioSampleBuffer(buffer, 0, frames));
    return file;
}

juce::String hashOf(const juce::File& f)
{
    juce::MemoryBlock bytes;
    REQUIRE(f.loadFileAsData(bytes));
    std::uint64_t h = 1469598103934665603ULL; // FNV-1a, enough to notice any change
    for (std::size_t i = 0; i < bytes.getSize(); ++i)
        h = (h ^ static_cast<std::uint8_t>(bytes[i])) * 1099511628211ULL;
    return juce::String(static_cast<juce::int64>(h)) + ":" + juce::String(static_cast<juce::int64>(bytes.getSize()));
}

double db(double linear) { return 20.0 * std::log10(linear); }

float peakOf(const std::vector<float>& v, std::size_t from)
{
    float p = 0.0f;
    for (std::size_t i = from; i < v.size(); ++i)
        p = std::max(p, std::abs(v[i]));
    return p;
}
} // namespace

TEST_CASE("validation: source files are never modified by analysis, preparation or playback", "[validation]")
{
    const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("reel-tease-validation");
    dir.deleteRecursively();
    dir.createDirectory();
    const auto one = writeTone(dir, "one.wav", 440.0, -14.0, 2.0);
    const auto two = writeTone(dir, "two.wav", 660.0, -8.0, 2.0);
    const auto before = std::pair{hashOf(one), hashOf(two)};
    const auto stamp = one.getLastModificationTime();

    CassetteProject p;
    for (const auto& f : {one, two})
    {
        Track t;
        t.id = p.allocateTrackId();
        t.path = f.getFullPathName().toStdString();
        t.duration = Duration::fromSeconds(2.0);
        t.fileSizeBytes = f.getSize();
        t.fileModifiedMillis = f.getLastModificationTime().toMilliseconds();
        p.sideA.tracks.push_back(t);
    }
    ProjectController project(p);
    preparation::PrepareController prepare(project);
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    audio::JuceTrackSourceFactory factory(formats);

    const int token = prepare.beginAnalysis();
    for (const auto& t : project.project().sideA.tracks)
    {
        std::string error;
        auto source = factory.open(t, error);
        REQUIRE(source != nullptr);
        const auto m = audio::measureTrack(t.id, *source, nullptr);
        REQUIRE(m.has_value());
        prepare.deliver(token, preparation::makeEvidence(*m, t));
    }
    prepare.finishAnalysis(token);
    prepare.prepareAll();
    prepare.applyAll();
    REQUIRE(project.project().sideA.tracks[1].preparation.has_value());

    auto snapshot = std::make_shared<audio::PlaybackSnapshot>();
    snapshot->sideA = project.project().sideA;
    audio::FakeAudioDeviceBackend backend(48000.0, 2);
    audio::AudioEngine engine(backend);
    engine.setSourceFactory(std::shared_ptr<audio::TrackSourceFactory>(&factory, [](audio::TrackSourceFactory*) {}));
    engine.setPeakProvider([&](const Track& t) -> std::optional<double> {
        const auto e = prepare.evidenceFor(t.id);
        return e ? std::optional<double>(e->samplePeakDb) : std::nullopt;
    });
    REQUIRE(engine.prepare(snapshot) == audio::EngineResult::Ok);
    REQUIRE(engine.startSide(audio::SideId::A) == audio::EngineResult::Ok);
    for (int guard = 0; guard < 100000 && engine.transport().state == audio::EngineState::Playing; ++guard)
    {
        backend.driveBlock(480);
        std::this_thread::sleep_for(std::chrono::microseconds(300));
    }
    CHECK(engine.transport().state == audio::EngineState::Finished);
    CHECK(engine.transport().trusted);
    engine.stop();

    CHECK(hashOf(one) == before.first);
    CHECK(hashOf(two) == before.second);
    CHECK(one.getLastModificationTime() == stamp);
    dir.deleteRecursively();
}

TEST_CASE("validation: reported peak-control reduction equals what the signal lost", "[validation]")
{
    for (double over : {0.4, 1.0, 1.8})
    {
        PreparationSettings s;
        s.peakControlDb = 2.0;
        audio::PreparationGraph g;
        g.prepare(48000.0);
        REQUIRE(g.configure(s, -3.0));
        const double peakDb = -3.0 + over;
        std::vector<float> l(96000), r;
        for (std::size_t i = 0; i < l.size(); ++i)
            l[i] = static_cast<float>(std::pow(10.0, peakDb / 20.0) * std::sin(2.0 * kPi * 1000.0 * static_cast<double>(i) / 48000.0));
        r = l;
        for (std::size_t at = 0; at < l.size(); at += 480)
            g.process(l.data() + at, r.data() + at, 480);
        const double lost = peakDb - db(peakOf(l, 48000));
        INFO("over " << over);
        CHECK(g.report().maxPeakReductionDb == Approx(lost).margin(0.1));
        CHECK(lost == Approx(over).margin(0.1)); // and the ceiling is met when the range allows
    }
}

TEST_CASE("validation: reported glue reduction equals what the signal lost", "[validation]")
{
    PreparationSettings s;
    s.glueAmount = 0.6;
    audio::PreparationGraph g;
    g.prepare(48000.0);
    REQUIRE(g.configure(s));
    std::vector<float> l(192000), r;
    for (std::size_t i = 0; i < l.size(); ++i)
        l[i] = static_cast<float>(std::pow(10.0, -4.0 / 20.0) * std::sin(2.0 * kPi * 1000.0 * static_cast<double>(i) / 48000.0));
    r = l;
    for (std::size_t at = 0; at < l.size(); at += 480)
        g.process(l.data() + at, r.data() + at, 480);
    CHECK(-4.0 - db(peakOf(l, 144000)) == Approx(g.report().glueReductionDb).margin(0.15));
}

TEST_CASE("validation: a changed calibration changes the recommendation, never the files", "[validation]")
{
    const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("reel-tease-validation-cal");
    dir.deleteRecursively();
    dir.createDirectory();
    const auto file = writeTone(dir, "a.wav", 440.0, -3.0, 1.0);
    const auto hash = hashOf(file);

    CassetteProject p;
    for (int i = 0; i < 2; ++i)
    {
        Track t;
        t.id = p.allocateTrackId();
        t.path = file.getFullPathName().toStdString();
        t.fileSizeBytes = file.getSize();
        t.fileModifiedMillis = file.getLastModificationTime().toMilliseconds();
        p.sideA.tracks.push_back(t);
    }
    ProjectController project(p);
    preparation::PrepareController prepare(project);
    const int token = prepare.beginAnalysis();
    for (const auto& t : project.project().sideA.tracks)
    {
        TrackMeasurement m;
        m.id = t.id;
        m.samplePeakDb = -3.0;
        m.rmsDb = -6.0;
        m.lufs = -5.0;
        prepare.deliver(token, preparation::makeEvidence(m, t));
    }
    prepare.finishAnalysis(token);

    prepare.prepareAll();
    const auto free = prepare.status(project.project().sideA.tracks[0].id).label;
    prepare.setCalibration(preparation::CalibrationInput{{"tight", -3.5}, false});
    prepare.prepareAll();
    const auto tight = prepare.status(project.project().sideA.tracks[0].id).label;
    CHECK(free == "READY");
    CHECK(tight == "FINISH");
    CHECK(hashOf(file) == hash);
    dir.deleteRecursively();
}
