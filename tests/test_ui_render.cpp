#include <set>
#include <catch2/catch_test_macros.hpp>

#include <cstdlib>

#include <juce_gui_basics/juce_gui_basics.h>

#include <catch2/catch_approx.hpp>

#include "MainComponent.h"

using namespace reeltease;

namespace
{
CassetteProject sample()
{
    CassetteProject p;
    const char* titles[] = { "Midnight Run", "Glass Rain", "Neon Pier", "Slow Tide", "Paper Moon", "Afterglow", "Low Orbit" };
    int i = 0;
    for (auto* t : titles)
    {
        Track tr;
        tr.id = p.allocateTrackId();
        tr.title = t;
        tr.artist = "Artist";
        tr.duration = Duration::fromSeconds(240 + 37 * i);
        (i < 3 ? p.sideA.tracks : i < 6 ? p.sideB.tracks : p.unplaced).push_back(tr);
        ++i;
    }
    return p;
}

int distinctColours(const juce::Image& img)
{
    std::set<juce::uint32> seen;
    for (int y = 0; y < img.getHeight(); y += 3)
        for (int x = 0; x < img.getWidth(); x += 3)
            seen.insert(img.getPixelAt(x, y).getARGB());
    return static_cast<int>(seen.size());
}

void renderAt(int w, int h, const char* name)
{
    juce::ScopedJuceInitialiser_GUI gui;
    ui::MainComponent main(sample());
    main.setSize(w, h);
    auto image = main.createComponentSnapshot(main.getLocalBounds(), false, 1.0f);
    CHECK(image.getWidth() == w);
    CHECK(distinctColours(image) > 20); // not a blank panel
    if (const char* dir = std::getenv("REEL_TEASE_RENDER_DIR"))
    {
        juce::File out = juce::File(dir).getChildFile(name);
        juce::FileOutputStream stream(out);
        stream.setPosition(0);
        stream.truncate();
        juce::PNGImageFormat().writeImageToStream(image, stream);
    }
}
} // namespace

TEST_CASE("the arrange view renders at normal and narrow sizes", "[ui]")
{
    renderAt(1000, 628, "arrange-normal.png");
    renderAt(720, 480, "arrange-narrow.png");
}

TEST_CASE("controller edits show up in the lists", "[ui]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    ui::MainComponent main(sample());
    main.setSize(1000, 628);
    main.getController().moveTrack(TrackId { 1 }, { ListId::SideB, 0 });
    CHECK(main.getController().project().sideB.tracks.front().id.value == 1);
    main.getState().select(TrackId { 1 });
    CHECK(main.getState().selected->value == 1);
}

#include <juce_audio_formats/juce_audio_formats.h>

#include "M3uExporter.h"
#include "SideListComponent.h"

TEST_CASE("dropping a dragged row on a list moves the track where the gap is", "[ui][flow]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    ProjectController controller(sample());
    ui::UiState state;
    ui::SideListComponent sideB(controller, state, ListId::SideB, "SIDE B");
    sideB.setSize(480, 400);

    // Row of track 1 (side A, index 0) dropped above the first row of side B.
    juce::Array<juce::var> description;
    description.add(juce::var(static_cast<juce::int64>(1)));
    description.add(juce::var(static_cast<int>(ListId::SideA)));
    description.add(juce::var(0));
    juce::DragAndDropTarget::SourceDetails details(juce::var(description), nullptr, { 100, 40 });
    REQUIRE(sideB.isInterestedInDragSource(details));
    sideB.itemDragEnter(details);
    sideB.itemDropped(details);

    REQUIRE(controller.project().sideB.tracks.size() == 4);
    CHECK(controller.project().sideB.tracks.front().id.value == 1);
    CHECK(state.selected->value == 1);
    REQUIRE(controller.undo());
    CHECK(controller.project().sideB.tracks.size() == 3);
}

TEST_CASE("importing real files adds them to the unplaced list and the playlists export", "[ui][flow]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("rt-flow", "", false);
    dir.createDirectory();
    std::vector<juce::File> files;
    for (int i = 0; i < 2; ++i)
    {
        const auto f = dir.getChildFile("song" + juce::String(i) + ".wav");
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::FileOutputStream> out(f.createOutputStream());
        std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(out.get(), 44100.0, 1, 16, {}, 0));
        REQUIRE(w != nullptr);
        out.release();
        juce::AudioBuffer<float> silence(1, 44100 * (i + 1));
        silence.clear();
        w->writeFromAudioSampleBuffer(silence, 0, silence.getNumSamples());
        w.reset();
        files.push_back(f);
    }

    ui::MainComponent main(CassetteProject {});
    main.setSize(1000, 628);
    main.importFiles(files);
    for (int i = 0; i < 200 && main.getController().project().unplaced.size() < 2; ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil(15);
    REQUIRE(main.getController().project().unplaced.size() == 2);
    CHECK(main.getController().project().unplaced[1].duration == Duration::fromSeconds(2));

    auto& c = main.getController();
    c.moveTrack(c.project().unplaced[0].id, { ListId::SideA, 0 });
    c.moveTrack(c.project().unplaced[0].id, { ListId::SideB, 0 });
    const auto result = exportM3u8(c.project(), dir, "flow");
    CHECK(result.ok);
    CHECK(result.written.size() == 2);
    dir.deleteRecursively();
}

TEST_CASE("the audio settings render and never arm a routing without a usable device", "[ui][audio]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::AudioDeviceManager manager;
    audio::JuceAudioDeviceBackend backend(manager);
    ui::AudioSettingsComponent settings(backend, std::nullopt);

    int notifications = 0;
    bool lastValid = true;
    settings.onRoutingChanged = [&](const audio::StoredRouting&, bool valid) {
        ++notifications;
        lastValid = valid;
    };

    auto image = settings.createComponentSnapshot(settings.getLocalBounds(), false, 1.0f);
    CHECK(image.getWidth() == settings.getWidth());
    CHECK(distinctColours(image) > 3);
    if (const char* dir = std::getenv("REEL_TEASE_RENDER_DIR"))
    {
        juce::FileOutputStream stream(juce::File(dir).getChildFile("audio-settings.png"));
        stream.setPosition(0);
        stream.truncate();
        juce::PNGImageFormat().writeImageToStream(image, stream);
    }

    // Whatever this machine has, the displayed state and the validation must agree.
    if (backend.enumerateDevices().empty())
        CHECK_FALSE(settings.validation().ok());
    CHECK(settings.validation().ok() == (settings.validation().problems.empty()));
    (void) notifications;
    (void) lastValid;
}

TEST_CASE("levels: measurements give a proposal, Apply makes one undo step", "[ui][levels]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    ProjectController controller(sample());
    std::map<std::uint64_t, TrackMeasurement> measurements;
    const double lufs[] = { -16.0, -13.0, -20.0 };
    for (std::uint64_t id = 1; id <= 3; ++id)
    {
        TrackMeasurement m;
        m.id = TrackId { id };
        m.samplePeakDb = -6.0 + static_cast<double>(id);
        m.rmsDb = lufs[id - 1] - 4.0;
        m.lufs = lufs[id - 1];
        measurements[id] = m;
    }
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    audio::JuceTrackSourceFactory factory(formats);

    ui::LevelsComponent levels(controller, measurements, factory);
    CHECK(levels.numRows() == 7);
    REQUIRE(levels.currentProposal().has_value());
    CHECK(levels.canApply());
    // Tracks 1-3 are measured and linked, and the other four are not: the shared gain is set by the loudest (-13 LUFS).
    CHECK(levels.currentProposal()->linkedGainDb == Catch::Approx(-3.0));

    auto image = levels.createComponentSnapshot(levels.getLocalBounds(), false, 1.0f);
    CHECK(image.getWidth() == levels.getWidth());
    if (const char* dir = std::getenv("REEL_TEASE_RENDER_DIR"))
    {
        juce::FileOutputStream stream(juce::File(dir).getChildFile("levels.png"));
        stream.setPosition(0);
        stream.truncate();
        juce::PNGImageFormat().writeImageToStream(image, stream);
    }

    levels.apply();
    CHECK(controller.project().sideA.tracks[0].gainDb == Catch::Approx(-3.0));
    CHECK(controller.project().sideA.tracks[1].gainDb == Catch::Approx(-3.0));
    CHECK(controller.project().unplaced[0].gainDb == Catch::Approx(-3.0)); // linked, even if never measured
    levels.refresh();
    CHECK_FALSE(levels.canApply()); // nothing left to apply

    REQUIRE(controller.undo()); // a single step
    CHECK(controller.project().sideA.tracks[0].gainDb == 0.0);
    CHECK_FALSE(controller.canUndo());
}

TEST_CASE("prepare panel: states as text, Apply All, user edits kept", "[ui][prepare]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    ProjectController controller(sample());
    preparation::PrepareController prepare(controller);
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    audio::JuceTrackSourceFactory factory(formats);

    // the sample tracks carry no recorded file identity; record it as the importer would, so evidence is not stale
    {
        auto p = controller.project();
        for (auto* list : { &p.sideA.tracks, &p.sideB.tracks, &p.unplaced })
            for (auto& t : *list)
                t.fileSizeBytes = 1;
        controller.replaceProject(p);
    }
    // evidence for the sample project's seven tracks: one hot master, one clipped source, the rest alike
    const double lufs[] = { -14.0, -14.0, -8.0, -14.0, -14.0, -14.0, -14.0 };
    const double peak[] = { -3.0, -3.0, -3.0, -3.0, 0.0, -3.0, -3.0 };
    const int token = prepare.beginAnalysis();
    std::size_t n = 0;
    for (const auto* list : { &controller.project().sideA.tracks, &controller.project().sideB.tracks, &controller.project().unplaced })
        for (const auto& t : *list)
        {
            TrackMeasurement m;
            m.id = t.id;
            m.lufs = lufs[n];
            m.samplePeakDb = peak[n];
            m.rmsDb = lufs[n] - 1.5;
            auto e = preparation::makeEvidence(m, t);
            prepare.deliver(token, e);
            ++n;
        }
    prepare.finishAnalysis(token);
    prepare.prepareAll();

    ui::PreparePanel panel(prepare, controller, factory);
    panel.refresh();
    REQUIRE(panel.numRows() == 7);
    CHECK(panel.statuses()[2].label == "ADAPT");
    CHECK(panel.statuses()[4].label == "WARNING");
    CHECK(panel.statuses()[0].label == "READY");

    panel.selectRow(4);
    CHECK(panel.detailText().contains("WARNING"));
    CHECK(panel.detailText().contains("BLOCKS PLAYBACK"));

    auto image = panel.createComponentSnapshot(panel.getLocalBounds(), false, 1.0f);
    if (const char* dir = std::getenv("REEL_TEASE_RENDER_DIR"))
    {
        juce::FileOutputStream stream(juce::File(dir).getChildFile("prepare.png"));
        stream.setPosition(0);
        stream.truncate();
        juce::PNGImageFormat().writeImageToStream(image, stream);
    }

    panel.applyAll();
    CHECK(controller.project().sideA.tracks[2].preparation.has_value());
    CHECK_FALSE(controller.project().sideB.tracks[1].preparation.has_value()); // the clipped one: left alone
    REQUIRE(controller.undo());
    CHECK_FALSE(controller.project().sideA.tracks[2].preparation.has_value());
}
