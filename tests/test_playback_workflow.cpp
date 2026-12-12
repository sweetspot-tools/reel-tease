#include <cmath>
#include <memory>
#include <thread>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "AudioEngine.h"
#include "DeviceRouting.h"
#include "FakeAudioDeviceBackend.h"
#include "JuceAudioDeviceBackend.h"
#include "JuceTrackSource.h"
#include "ProjectController.h"
#include "ProjectDocument.h"
#include "TrackMeasurement.h"
#include "TransitionPreview.h"

using namespace reeltease;
using Catch::Approx;

namespace
{
constexpr double kPi = 3.14159265358979323846;

juce::File writeTone(const juce::File& dir, const juce::String& name, double rate, int channels, double seconds, double hz, double dbfs)
{
    auto file = dir.getChildFile(name);
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(new juce::FileOutputStream(file), rate, static_cast<unsigned>(channels), 32, {}, 0));
    REQUIRE(writer != nullptr);
    const int frames = static_cast<int>(seconds * rate);
    juce::AudioBuffer<float> buffer(channels, frames);
    const double amp = std::pow(10.0, dbfs / 20.0);
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < frames; ++i)
            buffer.setSample(c, i, static_cast<float>(amp * std::sin(2.0 * kPi * hz * i / rate)));
    REQUIRE(writer->writeFromAudioSampleBuffer(buffer, 0, frames));
    return file;
}

Track trackFor(CassetteProject& p, const juce::File& file, double seconds, double pauseSeconds)
{
    Track t;
    t.id = p.allocateTrackId();
    t.path = file.getFullPathName().toStdString();
    t.title = file.getFileNameWithoutExtension().toStdString();
    t.duration = Duration::fromSeconds(seconds);
    t.transition.pause = Duration::fromSeconds(pauseSeconds);
    return t;
}

// Plays until the engine says it is done (or a time limit), pulling blocks like a device would.
std::vector<std::vector<float>> playOut(audio::AudioEngine& engine, audio::FakeAudioDeviceBackend& backend, int block = 480)
{
    std::vector<std::vector<float>> heard(2);
    for (int guard = 0; guard < 100000 && engine.transport().state == audio::EngineState::Playing; ++guard)
    {
        const auto out = backend.driveBlock(block);
        for (std::size_t c = 0; c < 2; ++c)
            heard[c].insert(heard[c].end(), out[c].begin(), out[c].end());
        std::this_thread::sleep_for(std::chrono::microseconds(500)); // ~20x real time: a reader that keeps up never underruns
    }
    return heard;
}
} // namespace

TEST_CASE("workflow: load a project, route, preflight, play a side, preview transitions, read the meters", "[workflow][audio]")
{
    const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("reel-tease-workflow");
    dir.deleteRecursively();
    dir.createDirectory();

    // --- a project with three differently encoded files, saved and loaded back
    CassetteProject authored;
    authored.name = "workflow";
    authored.sideA.preRoll = Duration::fromSeconds(0.1);
    authored.sideA.postRoll = Duration::fromSeconds(0.2);
    authored.sideA.tracks = {trackFor(authored, writeTone(dir, "one.wav", 48000.0, 2, 2.0, 440.0, -20.0), 2.0, 0.5),
                             trackFor(authored, writeTone(dir, "two.wav", 44100.0, 1, 1.5, 660.0, -20.0), 1.5, 0.25),
                             trackFor(authored, writeTone(dir, "three.wav", 96000.0, 2, 1.0, 880.0, -20.0), 1.0, 3.0)};

    ProjectController controller(authored);
    REQUIRE(controller.detachTrim(authored.sideA.tracks[0].id));
    REQUIRE(controller.setTrackGain(authored.sideA.tracks[0].id, -3.0)); // the first track is 3 dB quieter than the rest

    const auto projectFile = dir.getChildFile("workflow.reeltease");
    REQUIRE(saveProjectAtomically(controller.project(), projectFile).ok);
    const auto loaded = loadProject(projectFile);
    REQUIRE(loaded.status == LoadStatus::Ok);
    REQUIRE(loaded.missingTracks.empty());
    const auto& project = *loaded.project;
    CHECK(project.sideA.tracks[0].gainDb == -3.0);
    CHECK_FALSE(project.sideA.tracks[0].trimLinked);

    // --- routing: a saved mapping is found again on the device by name and validated
    audio::DeviceProfile device;
    device.backend = "Fake";
    device.name = "Fake interface";
    device.outputChannelNames = {"Out 1", "Out 2", "Out 3", "Out 4"};
    device.inputChannelNames = {"In 1", "In 2"};
    device.sampleRates = {44100.0, 48000.0};
    device.available = true;
    const auto saved = audio::describeMapping(device, {2, 3});
    const auto pair = audio::resolveMapping(device, saved);
    REQUIRE(pair.has_value());
    audio::RoutingRequest request;
    request.output = *pair;
    request.sampleRate = 48000.0;
    REQUIRE(audio::validateRouting(device, request).ok());

    // --- levels: measure the files, so the engine knows their peaks
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    audio::JuceTrackSourceFactory factory(formats);
    std::map<std::uint64_t, double> peaks;
    for (const auto& t : project.sideA.tracks)
    {
        std::string error;
        auto source = factory.open(t, error);
        REQUIRE(source != nullptr);
        const auto m = audio::measureTrack(t.id, *source, nullptr);
        REQUIRE(m.has_value());
        REQUIRE(m->valid);
        CHECK(m->samplePeakDb == Approx(-20.0).margin(0.1));
        peaks[t.id.value] = m->samplePeakDb;
    }

    // --- the engine
    auto snapshot = std::make_shared<audio::PlaybackSnapshot>();
    snapshot->sideA = project.sideA;
    snapshot->sideB = project.sideB;
    audio::FakeAudioDeviceBackend backend(48000.0, 2);
    audio::AudioEngine engine(backend);
    engine.setSourceFactory(std::shared_ptr<audio::TrackSourceFactory>(&factory, [](audio::TrackSourceFactory*) {}));
    engine.setPeakProvider([&](const Track& t) -> std::optional<double> {
        const auto it = peaks.find(t.id.value);
        return it == peaks.end() ? std::nullopt : std::optional<double>(it->second);
    });
    REQUIRE(engine.prepare(snapshot) == audio::EngineResult::Ok);
    CHECK(engine.startSide(audio::SideId::B) == audio::EngineResult::EmptySide); // nothing on side B

    // --- play side A end to end
    REQUIRE(engine.startSide(audio::SideId::A) == audio::EngineResult::Ok);
    const std::int64_t expected = 4800 + 96000 + 24000 + 72000 + 12000 + 48000 + 9600; // pre, t1, pause, t2, pause, t3, post
    CHECK(engine.transport().totalSamples == expected);
    const auto heard = playOut(engine, backend);
    CHECK(engine.transport().state == audio::EngineState::Finished);
    CHECK(engine.transport().positionSamples == expected);
    CHECK(engine.transport().underruns == 0);
    CHECK(engine.transport().readErrors == 0);
    CHECK(engine.transport().clippedSamples == 0);
    CHECK(engine.transport().trusted);

    // The silences are exactly the configured ones and the tracks are where they should be.
    REQUIRE(heard[0].size() >= static_cast<std::size_t>(expected));
    const auto silent = [&](std::int64_t from, std::int64_t length) {
        for (std::int64_t i = from; i < from + length; ++i)
            if (heard[0][static_cast<std::size_t>(i)] != 0.0f)
                return false;
        return true;
    };
    const auto energetic = [&](std::int64_t from, std::int64_t length) {
        float peak = 0.0f;
        for (std::int64_t i = from; i < from + length; ++i)
            peak = std::max(peak, std::abs(heard[0][static_cast<std::size_t>(i)]));
        return peak;
    };
    CHECK(silent(0, 4800));                              // pre-roll 0.1 s
    CHECK(energetic(4800, 96000) > 0.05f);                // track 1
    CHECK(silent(4800 + 96000, 24000));                   // 0.5 s pause
    CHECK(energetic(4800 + 96000 + 24000, 72000) > 0.05f);  // track 2 (44.1 kHz mono, resampled)
    CHECK(silent(4800 + 96000 + 24000 + 72000, 12000));   // 0.25 s pause
    CHECK(energetic(4800 + 96000 + 24000 + 72000 + 12000, 48000) > 0.05f); // track 3 (96 kHz)
    CHECK(silent(expected - 9600, 9600));                 // post-roll 0.2 s; the 3 s pause after the last track is not played

    // Track 1 carries its -3 dB; the others are untouched.
    CHECK(energetic(4800, 96000) == Approx(std::pow(10.0, -23.0 / 20.0)).margin(0.002));
    CHECK(energetic(4800 + 96000 + 24000, 72000) == Approx(std::pow(10.0, -20.0 / 20.0)).margin(0.004));

    // Meters read the programme.
    const auto meters = engine.meters();
    CHECK(meters.samplePeakDb[0] == Approx(-20.0).margin(0.4));
    CHECK(meters.integratedLufs < -17.0);
    CHECK(meters.integratedLufs > -26.0);
    CHECK(std::isfinite(meters.shortTermLufs));

    REQUIRE(engine.stop() == audio::EngineResult::Ok);

    // --- preview the transition between tracks 2 and 3: tail, the real pause, intro
    REQUIRE(engine.startPreview(audio::SideId::A, 1, Duration::fromSeconds(0.5), Duration::fromSeconds(0.5)) == audio::EngineResult::Ok);
    CHECK(engine.transport().mode == audio::TransportMode::Preview);
    CHECK(engine.transport().totalSamples == 24000 + 12000 + 24000);
    const auto preview = playOut(engine, backend);
    CHECK(engine.transport().state == audio::EngineState::Finished);
    CHECK(engine.transport().underruns == 0);
    REQUIRE(preview[0].size() >= 60000);
    for (std::size_t i = 24000; i < 36000; ++i)
        REQUIRE(preview[0][i] == 0.0f);
    REQUIRE(engine.stop() == audio::EngineResult::Ok);

    // --- the project on disk and the side order are exactly as they were
    CHECK(project.sideA.tracks.size() == 3);
    CHECK(snapshot->sideA.tracks[1].id == project.sideA.tracks[1].id);

    dir.deleteRecursively();
}

TEST_CASE("workflow: a file removed after the project was loaded stops the side before anything plays", "[workflow][audio]")
{
    const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("reel-tease-workflow-missing");
    dir.deleteRecursively();
    dir.createDirectory();

    CassetteProject p;
    const auto first = writeTone(dir, "a.wav", 48000.0, 2, 1.0, 440.0, -20.0);
    const auto second = writeTone(dir, "b.wav", 48000.0, 2, 1.0, 440.0, -20.0);
    p.sideA.tracks = {trackFor(p, first, 1.0, 1.0), trackFor(p, second, 1.0, 1.0)};

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    audio::JuceTrackSourceFactory factory(formats);
    auto snapshot = std::make_shared<audio::PlaybackSnapshot>();
    snapshot->sideA = p.sideA;

    audio::FakeAudioDeviceBackend backend;
    audio::AudioEngine engine(backend);
    engine.setSourceFactory(std::shared_ptr<audio::TrackSourceFactory>(&factory, [](audio::TrackSourceFactory*) {}));
    REQUIRE(engine.prepare(snapshot) == audio::EngineResult::Ok);

    second.deleteFile();
    CHECK(engine.startSide(audio::SideId::A) == audio::EngineResult::PreflightFailed);
    CHECK_FALSE(backend.isRunning());
    REQUIRE(engine.preflightProblems().size() == 1);
    CHECK(engine.preflightProblems()[0].trackIndex == 1);
    CHECK(engine.preflightProblems()[0].message == "file not found");

    dir.deleteRecursively();
}

TEST_CASE("every backend this build offers is described completely", "[workflow][audio][backends]")
{
    juce::ScopedJuceInitialiser_GUI gui; // the device manager needs a message manager
    juce::AudioDeviceManager manager;
    audio::JuceAudioDeviceBackend backend(manager);
    const auto names = backend.backendNames();

    // Each platform must offer at least its system backend; the rest depends on installed drivers and build options.
#if JUCE_LINUX
    CHECK(std::find(names.begin(), names.end(), "ALSA") != names.end());
#elif JUCE_MAC
    CHECK(std::find(names.begin(), names.end(), "CoreAudio") != names.end());
#elif JUCE_WINDOWS
    CHECK(std::find(names.begin(), names.end(), "Windows Audio") != names.end());
#endif
    for (const auto& d : backend.enumerateDevices())
    {
        CHECK_FALSE(d.backend.empty());
        CHECK_FALSE(d.name.empty());
        if (d.available)
        {
            CHECK_FALSE(d.outputChannelNames.empty());
            CHECK_FALSE(d.sampleRates.empty());
            CHECK(audio::negotiateSampleRate(d, 48000.0).has_value());
        }
    }
}
