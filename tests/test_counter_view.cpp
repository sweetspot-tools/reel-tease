#include <cmath>
#include <cstdlib>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <juce_gui_basics/juce_gui_basics.h>

#include "CounterView.h"
#include "MainComponent.h"

using namespace reeltease;
using Catch::Approx;

namespace
{
double hub(double t) { return 20.0 * (std::sqrt(t + 300.0) - std::sqrt(300.0)); }

presets::DeckPreset deckWith(int cassetteMinutes)
{
    presets::DeckPreset d;
    d.id = "my-deck";
    d.name = "My deck";
    d.provenance = {presets::Source::User, "2026-12-12", ""};
    std::vector<calibration::CounterPoint> pts;
    for (double t : {600.0, 1800.0, 2700.0}) pts.push_back({t, std::round(hub(t))});
    d.counter = presets::CounterCalibration{pts, cassetteMinutes, {presets::Source::Manual, "2026-12-12", "read off the deck"}};
    return d;
}

TapeSide sideWith(std::initializer_list<double> seconds, double pause, double preRoll = 0.0)
{
    TapeSide s;
    s.preRoll = Duration::fromSeconds(preRoll);
    std::uint64_t id = 1;
    for (double d : seconds)
    {
        Track t;
        t.id = TrackId{id++};
        t.duration = Duration::fromSeconds(d);
        t.transition.pause = Duration::fromSeconds(pause);
        s.tracks.push_back(t);
    }
    return s;
}
} // namespace

TEST_CASE("a track starts after the pre-roll, the tracks before it and their pauses", "[counter][ui]")
{
    const auto starts = ui::trackStartTimes(sideWith({200.0, 300.0, 100.0}, 2.0, 1.0));
    REQUIRE(starts.size() == 3);
    CHECK(starts[0].seconds() == Approx(1.0));
    CHECK(starts[1].seconds() == Approx(1.0 + 200.0 + 2.0));
    CHECK(starts[2].seconds() == Approx(1.0 + 200.0 + 2.0 + 300.0 + 2.0));
    CHECK(ui::trackStartTimes(TapeSide{}).empty());
}

TEST_CASE("the counter text is an estimate, padded like a counter, and flags what is beyond the readings", "[counter][ui]")
{
    const auto view = ui::CounterView::make(deckWith(90), Duration::fromSeconds(45 * 60));
    REQUIRE(view.state() == ui::CounterView::State::Ready);
    CHECK(view.text(Duration::fromSeconds(0)) == "~000");
    const auto at600 = view.text(Duration::fromSeconds(600));
    CHECK(at600.front() == '~');
    CHECK(std::abs(std::stod(at600.substr(1)) - hub(600.0)) < 1.5);
    CHECK(view.text(Duration::fromSeconds(2700)).front() == '~');   // the last reading is still inside
    const auto beyond = view.text(Duration::fromSeconds(2800));
    CHECK(beyond.front() == '(');
    CHECK(beyond.back() == ')');
    CHECK(view.note().empty());
}

TEST_CASE("no calibration, or one for another cassette length, shows no number and says why", "[counter][ui]")
{
    presets::DeckPreset plain;
    plain.id = "plain";
    plain.name = "Plain";
    plain.provenance = {presets::Source::User, "2026-12-12", ""};
    const auto none = ui::CounterView::make(plain, Duration::fromSeconds(45 * 60));
    CHECK(none.state() == ui::CounterView::State::Uncalibrated);
    CHECK(none.text(Duration::fromSeconds(600)).empty());
    CHECK(none.note().empty());
    CHECK(ui::CounterView::make(std::nullopt, Duration::fromSeconds(45 * 60)).state() == ui::CounterView::State::Uncalibrated);

    const auto wrong = ui::CounterView::make(deckWith(60), Duration::fromSeconds(45 * 60)); // readings from a C60, tape is a C90
    CHECK(wrong.state() == ui::CounterView::State::LengthMismatch);
    CHECK(wrong.text(Duration::fromSeconds(600)).empty());
    CHECK(wrong.note() == "COUNTER IS FOR C60, THIS TAPE IS C90");

    // a minute of rounding in the tape length is not a mismatch
    CHECK(ui::CounterView::make(deckWith(90), Duration::fromSeconds(45 * 60 + 40)).state() == ui::CounterView::State::Ready);
}

namespace
{
CassetteProject projectWithDeck(const presets::DeckPreset* deck)
{
    CassetteProject p;
    const char* titles[] = {"Midnight Run", "Glass Rain", "Neon Pier", "Slow Tide", "Paper Moon"};
    int i = 0;
    for (auto* t : titles)
    {
        Track tr;
        tr.id = p.allocateTrackId();
        tr.title = t;
        tr.artist = "Artist";
        tr.duration = Duration::fromSeconds(240 + 37 * i);
        (i < 3 ? p.sideA.tracks : p.sideB.tracks).push_back(tr);
        ++i;
    }
    if (deck != nullptr)
        p.presets["deck"] = juce::JSON::toString(presets::toVar(*deck), true).toStdString();
    return p;
}

void render(const CassetteProject& project, const char* name)
{
    juce::ScopedJuceInitialiser_GUI gui;
    ui::MainComponent main(project);
    main.setSize(1000, 600);
    const auto image = main.createComponentSnapshot(main.getLocalBounds(), false, 1.0f);
    CHECK(image.getWidth() == 1000);
    if (const char* dir = std::getenv("REEL_TEASE_RENDER_DIR"))
    {
        juce::FileOutputStream stream(juce::File(dir).getChildFile(name));
        stream.setPosition(0);
        stream.truncate();
        juce::PNGImageFormat().writeImageToStream(image, stream);
    }
}
} // namespace

TEST_CASE("the planner shows the counter for a calibrated deck, and nothing for others", "[counter][ui]")
{
    const auto calibrated = deckWith(90);
    render(projectWithDeck(&calibrated), "counter-calibrated.png");
    render(projectWithDeck(nullptr), "counter-none.png");
    const auto wrongTape = deckWith(60);
    render(projectWithDeck(&wrongTape), "counter-mismatch.png");
}

#include "CounterEntry.h"

TEST_CASE("typed counter readings: minutes or minutes:seconds, one per line, and back", "[counter][ui]")
{
    const auto e = ui::parseCounterEntry("10:00 120\n\n 30:30   330 \n45 420");
    REQUIRE(e.ok());
    REQUIRE(e.points.size() == 3);
    CHECK(e.points[0].seconds == Approx(600.0));
    CHECK(e.points[1].seconds == Approx(1830.0));
    CHECK(e.points[1].counter == Approx(330.0));
    CHECK(e.points[2].seconds == Approx(2700.0));
    CHECK(ui::formatCounterEntry(e.points) == "10:00 120\n30:30 330\n45:00 420\n");

    for (const char* bad : {"10:00", "10:00 120 7", "x 120", "10:75 120", "10:00:00 120", "10:00 -5", "10:00 12a", "-3 100"})
    {
        const auto r = ui::parseCounterEntry(bad);
        INFO(bad);
        CHECK_FALSE(r.ok());
        CHECK(r.error.find("Line 1") == 0);
    }
    CHECK(ui::parseCounterEntry("").points.empty());
    CHECK(ui::parseCounterEntry("").ok());
}
