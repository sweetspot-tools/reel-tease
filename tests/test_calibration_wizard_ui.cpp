#include <cstdlib>

#include <juce_gui_basics/juce_gui_basics.h>

#include "CalibrationWizard.h"
#include "PresetEditor.h"
#include "calibration_rig.h"

using namespace reeltease;
using namespace calibration_rig;

namespace
{
void render(juce::Component& c, const char* file)
{
    auto image = c.createComponentSnapshot(c.getLocalBounds(), false, 1.0f);
    if (const char* dir = std::getenv("REEL_TEASE_RENDER_DIR"))
    {
        juce::FileOutputStream stream(juce::File(dir).getChildFile(file));
        stream.setPosition(0);
        stream.truncate();
        juce::PNGImageFormat().writeImageToStream(image, stream);
    }
}
} // namespace

TEST_CASE("wizard window: the first step asks for the equipment and walks forward", "[ui][wizard]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    TempFolder tmp;
    PresetStore presets{juce::File()};
    MeasurementStore store(tmp.dir);
    WizardOptions options;
    options.today = "2026-12-12";
    CalibrationWizardController controller(options);
    ui::CalibrationWizard w(controller, presets, store);

    CHECK(w.titleText() == "Your equipment");
    w.clickPrimary(); // nothing chosen yet
    CHECK(controller.step() == WizardStep::Presets);
    CHECK(controller.message().find("Choose") != std::string::npos);
    w.chooseDefaults();
    render(w, "calibration-presets.png");
    w.clickPrimary();
    CHECK(controller.step() == WizardStep::Routing);
    CHECK(w.titleText() == "Inputs and outputs");

    // routing: the user must say monitoring is off; the device comes from Audio settings
    RoutingPlan plan;
    plan.outputDevice = plan.inputDevice = "Interface";
    plan.outputChannels = {0, 1};
    plan.inputChannels = {0, 1};
    w.setRoutingPlan(plan, "Interface, outputs 1-2, inputs 1-2");
    w.clickPrimary();
    CHECK(controller.step() == WizardStep::Routing); // monitoring not confirmed off: refused
    CHECK(controller.message().find("monitoring") != std::string::npos);
    w.setMonitoringConfirmed(true);
    w.clickPrimary();
    CHECK(controller.step() == WizardStep::InterfaceCheck);
    CHECK(w.primaryText() == "Start");
    render(w, "calibration-interface.png");
}

TEST_CASE("wizard window: a finished measurement shows left and right apart and can be kept", "[ui][wizard][slow]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    TempFolder tmp;
    PresetStore presets{juce::File()};
    MeasurementStore store(tmp.dir);
    auto c = make(false);
    toMeasure(c);
    Path tape;
    tape.hissDbfs = -75.0;
    tape.saturateDbfs = -14.0;
    measureThreeHead(c, tape);
    REQUIRE(c->step() == WizardStep::Result);

    ui::CalibrationWizard w(*c.p, presets, store);
    w.tick();
    CHECK(w.titleText() == "Result");
    CHECK(w.resultText().contains("LEFT"));
    CHECK(w.resultText().contains("RIGHT"));
    CHECK(w.resultText().contains("Saturation"));
    CHECK(w.primaryText() == "Keep");
    render(w, "calibration-result.png");

    bool kept = false;
    w.onKept = [&](const calibration::MeasurementRecord& r) { kept = r.status == calibration::MeasurementStatus::Valid; };
    w.clickPrimary();
    CHECK(kept);
    CHECK(store.all().size() == 1);
    CHECK(w.titleText() == "Done");
}

TEST_CASE("wizard window: a failed run says why and offers only to close", "[ui][wizard]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    TempFolder tmp;
    PresetStore presets{juce::File()};
    MeasurementStore store(tmp.dir);
    auto c = make(false);
    toMeasure(c);
    Path tape;
    REQUIRE(c->confirmStart());
    pump(c, tape, [] { return false; }, 100);
    c->deviceLost();

    bool closed = false;
    ui::CalibrationWizard w(*c.p, presets, store);
    w.onClose = [&] { closed = true; };
    w.tick();
    CHECK(w.titleText() == "Stopped");
    CHECK(w.bodyText().contains("device was lost"));
    CHECK(w.primaryText().isEmpty());
    render(w, "calibration-failed.png");
    CHECK(store.all().empty());
}

TEST_CASE("wizard window: the alignment step offers a tone, the confirmation and skipping", "[ui][wizard]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    TempFolder tmp;
    PresetStore presets{juce::File()};
    MeasurementStore store(tmp.dir);
    auto c = make(true);
    passInterface(c);
    REQUIRE(c->next());
    ui::CalibrationWizard w(*c.p, presets, store);
    RoutingPlan plan;
    plan.outputDevice = plan.inputDevice = "Interface";
    plan.outputChannels = {0, 1};
    plan.inputChannels = {0, 1};
    w.setRoutingPlan(plan, "Interface");
    w.setMonitoringConfirmed(true); // the window assumes monitoring is on until the user says otherwise
    w.tick();
    CHECK(w.titleText().contains("0 VU"));
    CHECK(w.bodyText().contains("-24 dBFS")); // says it is stronger than the quiet checks
    w.clickSecondary();                       // Play tone
    CHECK(c->instruction().emitting);
    w.tick();
    w.clickSecondary();                       // My deck reads 0 VU
    CHECK_FALSE(c->instruction().emitting);
    render(w, "calibration-alignment.png");
}

TEST_CASE("preset editor: factory presets are read-only, copies are editable and saved as the user's", "[ui][presets]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    TempFolder tmp;
    presets::PresetStore store(tmp.dir);
    ui::PresetEditor editor(store, "2026-12-12");
    editor.showKind(ui::PresetEditor::Kind::Deck);
    CHECK_FALSE(editor.editable());
    CHECK_FALSE(editor.saveSelected());
    CHECK(editor.statusText().contains("Factory"));
    CHECK(editor.valueLabel().contains("0 VU"));

    REQUIRE(editor.duplicateSelected());
    CHECK(editor.editable());
    editor.setName("My Nakamichi");
    editor.setValue("-6.5");
    REQUIRE(editor.saveSelected());
    const auto saved = store.deckById("generic-two-head-copy");
    REQUIRE(saved.has_value());
    CHECK(saved->name == "My Nakamichi");
    REQUIRE(saved->vuReferenceDbu.has_value());
    CHECK(saved->vuReferenceDbu->value == Catch::Approx(-6.5));
    CHECK(saved->vuReferenceDbu->provenance.source == presets::Source::Manual); // typed by hand: never "measured"
    CHECK(saved->vuReferenceDbu->provenance.date == "2026-12-12");

    editor.setValue("loud");
    CHECK_FALSE(editor.saveSelected());
    CHECK(editor.statusText().contains("number"));
    CHECK(store.deckById("generic-two-head-copy")->vuReferenceDbu->value == Catch::Approx(-6.5)); // unchanged
    render(editor, "preset-editor.png");

    REQUIRE(editor.removeSelected());
    CHECK_FALSE(store.deckById("generic-two-head-copy").has_value());
}

TEST_CASE("preset editor: counter readings are typed, saved as the user's, refused when they make no sense, and the deck can be used for the project", "[ui][presets][counter]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    TempFolder tmp;
    presets::PresetStore store(tmp.dir);
    ui::PresetEditor editor(store, "2026-12-12");
    editor.showKind(ui::PresetEditor::Kind::Deck);
    REQUIRE(editor.duplicateSelected());
    const std::string id = "generic-two-head-copy";

    editor.setCounterReadings("10:00 120\n30:00 330\n45 420\n", "90");
    REQUIRE(editor.saveSelected());
    auto saved = store.deckById(id);
    REQUIRE(saved.has_value());
    REQUIRE(saved->counter.has_value());
    REQUIRE(saved->counter->points.size() == 3);
    CHECK(saved->counter->points[2].seconds == Catch::Approx(2700.0)); // "45" is minutes
    CHECK(saved->counter->cassetteMinutes == 90);
    CHECK(saved->counter->provenance.source == presets::Source::Manual);
    CHECK(saved->counter->provenance.date == "2026-12-12");
    render(editor, "preset-editor-counter.png");

    // the readings come back when the deck is shown again
    editor.select(id);
    CHECK(editor.counterReadingsText().contains("10:00 120"));

    // nonsense is refused with a reason and the saved readings stay
    for (const char* bad : {"10:00\n", "ten 120\n", "10:00 120\n5:00 200\n", "10:00 120 extra\n", "10:00 120\n"})
    {
        editor.setCounterReadings(bad, "90");
        CHECK_FALSE(editor.saveSelected());
        CHECK(editor.statusText().isNotEmpty());
    }
    editor.setCounterReadings("10:00 120\n30:00 330\n", "");
    CHECK_FALSE(editor.saveSelected()); // no cassette length
    CHECK(store.deckById(id)->counter->points.size() == 3);

    // using the deck for the project
    std::string used;
    editor.onUseInProject = [&](const std::string& deckId) { used = deckId; };
    CHECK(editor.useInProject());
    CHECK(used == id);

    // clearing the readings removes the calibration
    editor.setCounterReadings("", "");
    REQUIRE(editor.saveSelected());
    CHECK_FALSE(store.deckById(id)->counter.has_value());
}
