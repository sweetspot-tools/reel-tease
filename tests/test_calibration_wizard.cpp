#include <cmath>
#include <random>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "calibration_rig.h"

using namespace reeltease::calibration;
using namespace reeltease::presets;
using Catch::Approx;

using namespace calibration_rig;

// ---- navigation and safety --------------------------------------------------------------------------------------------

TEST_CASE("the first steps need the equipment and a safe routing", "[wizard][steps]")
{
    CalibrationWizardController c;
    CHECK(c.step() == WizardStep::Presets);
    CHECK_FALSE(c.next()); // nothing chosen
    CHECK(c.message().find("Choose") != std::string::npos);

    c.setSelection(chain(false));
    REQUIRE(c.next());
    CHECK(c.step() == WizardStep::Routing);
    CHECK_FALSE(c.next()); // no routing yet
    auto bad = routing();
    bad.inputMonitoringEnabled = true;
    c.setRouting(bad);
    CHECK_FALSE(c.next());
    CHECK(c.message().find("monitoring") != std::string::npos);
    c.setRouting(routing());
    REQUIRE(c.next());
    CHECK(c.step() == WizardStep::InterfaceCheck);
    CHECK_FALSE(c.next()); // the interface check cannot be skipped
}

TEST_CASE("nothing is emitted before the user starts a run, whatever arrives on the input", "[wizard][safety]")
{
    auto c = make(false);
    Path loud;
    loud.stuckInputDbfs = -10.0; // a loud signal on the inputs the whole time
    std::vector<float> in(512, 0.5f), outL(512, 9.0f), outR(512, 9.0f);
    for (int i = 0; i < 3; ++i)
    {
        c->process(in.data(), in.data(), outL.data(), outR.data(), 512);
        for (float v : outL) REQUIRE(v == 0.0f);
        for (float v : outR) REQUIRE(v == 0.0f);
    }
    REQUIRE(c->next());
    REQUIRE(c->next());
    // on the interface-check step, still not started
    std::fill(outL.begin(), outL.end(), 9.0f);
    c->process(in.data(), in.data(), outL.data(), outR.data(), 512);
    for (float v : outL) REQUIRE(v == 0.0f);
    // a start with monitoring switched on is refused
    auto bad = routing();
    bad.inputMonitoringEnabled = true;
    c->setRouting(bad);
    CHECK_FALSE(c->confirmStart());
    CHECK(c->message().find("monitoring") != std::string::npos);
}

TEST_CASE("the input is never copied to the output", "[wizard][safety]")
{
    auto c = make(false);
    Path path;
    path.stuckInputDbfs = -3.0; // a very loud, constant input
    path.kind = Path::Kind::Silent;
    REQUIRE(c->next());
    REQUIRE(c->next());
    REQUIRE(c->confirmStart());
    const auto p = pump(c, path, [&] { return c->step() != WizardStep::InterfaceCheck; }, 2000);
    // nothing but the quiet interface-check signals ever leaves: at most the marker's level, far under the input's
    CHECK(p.peakDbfs <= -30.0);
}

TEST_CASE("the interface check sends only quiet signals, and passes on a good interface", "[wizard][interface]")
{
    auto c = make(false);
    Path direct;
    direct.gainDb = 0.0;
    REQUIRE(c->next());
    REQUIRE(c->next());
    REQUIRE(c->confirmStart());
    const auto p = pump(c, direct, [&] { return c->step() != WizardStep::InterfaceCheck; });
    CHECK(p.peakDbfs <= kLowLevelCeilingDbfs + 1.0e-6);
    REQUIRE(c->step() == WizardStep::ConnectDeck);
    REQUIRE(c->interfaceResult().has_value());
    CHECK(c->interfaceResult()->quality == Quality::Ok);
    CHECK(c->instruction().text.find("deck's line") != std::string::npos); // the cable-change prompt
}

TEST_CASE("an interface check that fails stays put and says what to fix", "[wizard][interface]")
{
    for (auto kind : {Path::Kind::Silent, Path::Kind::Direct})
    {
        auto c = make(false);
        Path path;
        path.kind = kind;
        path.gainDb = 0.0;
        path.swap = kind == Path::Kind::Direct; // swapped cables
        REQUIRE(c->next());
        REQUIRE(c->next());
        REQUIRE(c->confirmStart());
        pump(c, path, [&] { return c->step() != WizardStep::InterfaceCheck || c->instruction().emitting == false; }, 60000);
        pump(c, path, [&] { return c->instruction().emitting == false; }, 60000);
        INFO(c->message());
        CHECK(c->step() != WizardStep::ConnectDeck);
        CHECK_FALSE(c->message().empty());
        CHECK(c->confirmStart()); // it can be tried again
    }
}

TEST_CASE("back works on the instruction steps and is refused while a run is going", "[wizard][steps]")
{
    auto c = make(false);
    REQUIRE(c->next());
    REQUIRE(c->next());
    REQUIRE(c->back());
    CHECK(c->step() == WizardStep::Routing);
    REQUIRE(c->next());
    REQUIRE(c->confirmStart());
    std::vector<float> in(512, 0.0f), l(512), r(512);
    c->process(in.data(), in.data(), l.data(), r.data(), 512);
    CHECK_FALSE(c->back()); // a run is going
    CHECK(c->message().find("Stop") != std::string::npos);
    c->cancel();
    CHECK(c->step() == WizardStep::Cancelled);
    CHECK_FALSE(c->back());
}

TEST_CASE("the 0 VU alignment: a steady tone only on request, recorded when confirmed, optional", "[wizard][alignment]")
{
    auto c = make(false);
    passInterface(c);
    REQUIRE(c->next());
    REQUIRE(c->step() == WizardStep::Alignment);
    std::vector<float> in(512, 0.0f), l(512), r(512);
    c->process(in.data(), in.data(), l.data(), r.data(), 512);
    for (float v : l) REQUIRE(v == 0.0f); // silent until asked

    REQUIRE(c->playAlignmentTone());
    double peak = 0.0;
    for (int i = 0; i < 200; ++i)
    {
        c->process(in.data(), in.data(), l.data(), r.data(), 512);
        for (float v : l) peak = std::max(peak, std::abs(static_cast<double>(v)));
    }
    CHECK(20.0 * std::log10(peak) == Approx(kAlignmentToneDbfs).margin(0.3));
    CHECK_FALSE(c->next()); // the tone must be confirmed or stopped first
    REQUIRE(c->confirmZeroVu());
    for (int i = 0; i < 20; ++i)
        c->process(in.data(), in.data(), l.data(), r.data(), 512);
    for (float v : l) REQUIRE(v == 0.0f); // faded out
    REQUIRE(c->next());
    CHECK(c->step() == WizardStep::Measure);

    auto skipped = make(false);
    passInterface(skipped);
    REQUIRE(skipped->next());
    REQUIRE(skipped->skipAlignment());
    CHECK(skipped->step() == WizardStep::Measure);
}

// ---- three-head ------------------------------------------------------------------------------------------------------

TEST_CASE("three-head: quiet first, a pause before stronger tones, then a result that can be kept", "[wizard][three-head]")
{
    auto c = make(false);
    toMeasure(c);
    Path tape;
    tape.gainDb = -2.0;
    tape.hissDbfs = -75.0;
    REQUIRE(c->confirmStart());
    const auto quiet = pump(c, tape, [&] { return c->instruction().needsStrongerConfirmation || c->step() != WizardStep::Measure; });
    REQUIRE(c->step() == WizardStep::Measure);
    REQUIRE(c->instruction().needsStrongerConfirmation);
    CHECK(quiet.peakDbfs <= kLowLevelCeilingDbfs + 1.0e-6); // nothing above the low-level ceiling yet
    CHECK(c->instruction().title == "Stronger tones ahead");

    // while waiting, nothing is emitted
    const auto waiting = pump(c, tape, [] { return false; }, 20);
    CHECK(waiting.peakDbfs < -150.0);

    REQUIRE(c->confirmStronger());
    pump(c, tape, [&] { return c->step() != WizardStep::Measure; });
    REQUIRE(c->step() == WizardStep::Result);
    REQUIRE(c->record().has_value());
    CHECK(c->record()->status == MeasurementStatus::Valid);
    REQUIRE(c->recommendation().has_value());
    CHECK(c->recommendation()->status != RecommendationStatus::Inconclusive);
    CHECK(c->record()->left.gainDb == Approx(-2.0).margin(0.2)); // left and right are reported separately
    CHECK(c->record()->right.gainDb == Approx(-2.0).margin(0.2));

    TempFolder tmp;
    MeasurementStore store(tmp.dir);
    REQUIRE(c->accept(store));
    CHECK(c->step() == WizardStep::Done);
    CHECK(store.latestValid(c->selection(), DeckFlow::ThreeHead).has_value());
}

TEST_CASE("three-head: discard keeps nothing; an earlier valid measurement is untouched", "[wizard][three-head]")
{
    TempFolder tmp;
    MeasurementStore store(tmp.dir);
    MeasurementRecord earlier;
    earlier.id = "m-20261201-001";
    earlier.date = "2026-12-01";
    earlier.status = MeasurementStatus::Valid;
    earlier.flow = DeckFlow::ThreeHead;
    earlier.selection = chain(false);
    earlier.testedMaxDbfs = -7.0;
    earlier.left.highestCleanDbfs = earlier.right.highestCleanDbfs = -12.0;
    REQUIRE(store.save(earlier).ok);

    auto c = make(false);
    toMeasure(c);
    Path tape;
    tape.hissDbfs = -75.0;
    measureThreeHead(c, tape);
    REQUIRE(c->step() == WizardStep::Result);
    c->discard();
    CHECK(c->step() == WizardStep::Done);
    CHECK(store.all().size() == 1);
    CHECK(store.latestValid(earlier.selection, DeckFlow::ThreeHead)->id == earlier.id);
}

TEST_CASE("three-head: a feedback loop is caught on the quiet probe, before anything stronger", "[wizard][three-head][safety]")
{
    auto c = make(false);
    toMeasure(c);
    Path loop;
    loop.kind = Path::Kind::Feedback;
    loop.delay = 24000;
    loop.gainDb = -3.0;
    REQUIRE(c->confirmStart());
    const auto p = pump(c, loop, [&] { return c->step() != WizardStep::Measure; });
    REQUIRE(c->step() == WizardStep::Failed);
    CHECK(c->message().find("feedback") != std::string::npos);
    CHECK(p.peakDbfs <= kLowLevelCeilingDbfs + 1.0e-6);
    const auto after = pump(c, loop, [] { return false; }, 20);
    CHECK(after.peakDbfs < -150.0); // silent from then on
    REQUIRE(c->interruptedRecord().has_value());
    CHECK(c->interruptedRecord()->status == MeasurementStatus::Interrupted);
}

TEST_CASE("three-head: no return at all stops the run with a clear message", "[wizard][three-head][safety]")
{
    auto c = make(false);
    toMeasure(c);
    Path none;
    none.kind = Path::Kind::Silent;
    REQUIRE(c->confirmStart());
    const auto p = pump(c, none, [&] { return c->step() != WizardStep::Measure; });
    CHECK(c->step() == WizardStep::Failed);
    CHECK(c->message().find("did not come back") != std::string::npos);
    CHECK(p.peakDbfs <= kLowLevelCeilingDbfs + 1.0e-6);
}

TEST_CASE("cancel silences the output at once and stores nothing", "[wizard][safety]")
{
    TempFolder tmp;
    MeasurementStore store(tmp.dir);
    auto c = make(false);
    toMeasure(c);
    Path tape;
    REQUIRE(c->confirmStart());
    pump(c, tape, [] { return false; }, 200);
    c->cancel();
    CHECK(c->step() == WizardStep::Cancelled);
    const auto after = pump(c, tape, [] { return false; }, 10);
    CHECK(after.peakDbfs < -150.0);
    REQUIRE(c->interruptedRecord().has_value());
    CHECK(c->interruptedRecord()->status == MeasurementStatus::Interrupted);
    CHECK_FALSE(c->accept(store));
    CHECK(store.all().empty());
    CHECK(c->instruction().text.find("Nothing was changed") != std::string::npos);
}

TEST_CASE("a lost device ends the run and says so", "[wizard][safety]")
{
    auto c = make(false);
    toMeasure(c);
    Path tape;
    REQUIRE(c->confirmStart());
    pump(c, tape, [] { return false; }, 100);
    c->deviceLost();
    CHECK(c->step() == WizardStep::Failed);
    CHECK(c->message().find("device was lost") != std::string::npos);
    CHECK(pump(c, tape, [] { return false; }, 10).peakDbfs < -150.0);
    CHECK(c->interruptedRecord()->status == MeasurementStatus::Interrupted);
}

TEST_CASE("a capture that reached full scale is not used", "[wizard][three-head]")
{
    auto c = make(false);
    toMeasure(c);
    Path clipped;
    clipped.spikeAt = 1500000; // late in the sequence, after the quiet probe
    measureThreeHead(c, clipped);
    REQUIRE(c->step() == WizardStep::Result);
    CHECK(c->record()->status == MeasurementStatus::Inconclusive);
    CHECK(c->record()->message.find("full scale") != std::string::npos);
    CHECK(c->recommendation()->status == RecommendationStatus::Inconclusive);

    TempFolder tmp;
    MeasurementStore store(tmp.dir);
    REQUIRE(c->accept(store)); // kept as history only
    CHECK_FALSE(store.latestValid(c->selection(), DeckFlow::ThreeHead).has_value());
}

TEST_CASE("a return far louder than what was sent stops the run before stronger tones", "[wizard][three-head][safety]")
{
    auto c = make(false);
    toMeasure(c);
    Path hot;
    hot.gainDb = 14.0;
    REQUIRE(c->confirmStart());
    const auto p = pump(c, hot, [&] { return c->step() != WizardStep::Measure; });
    CHECK(c->step() == WizardStep::Failed);
    CHECK(c->message().find("louder") != std::string::npos);
    CHECK(p.peakDbfs <= kLowLevelCeilingDbfs + 1.0e-6);
}

// ---- two-head --------------------------------------------------------------------------------------------------------

TEST_CASE("two-head: record, rewind, play back, analyse", "[wizard][two-head]")
{
    auto c = make(true);
    toMeasure(c);
    CHECK(c->instruction().title == "Record the test sequence");
    CHECK_FALSE(c->back()); // once the recording starts, there is no way back

    // the deck records what the interface sends
    Path deck;
    measureThreeHead(c, deck); // the same pause before stronger tones
    REQUIRE(c->step() == WizardStep::TapeRewind);
    CHECK(c->instruction().text.find("rewind") != std::string::npos);

    REQUIRE(c->next());
    REQUIRE(c->step() == WizardStep::TapePlayback);
    REQUIRE(c->confirmStart());

    // playback: what was recorded comes back, after a lead-in of silence, with hiss; nothing is sent out meanwhile
    Path play;
    play.kind = Path::Kind::Silent;
    std::vector<float> l(512), r(512), ol(512), orr(512);
    std::mt19937 rng(5);
    std::normal_distribution<double> hiss(0.0, std::pow(10.0, -75.0 / 20.0));
    const std::int64_t lead = 40000;
    double peakOut = -200.0;
    for (std::int64_t at = 0; at < lead + static_cast<std::int64_t>(deck.sentL.size()) + 30000; at += 512)
    {
        for (int i = 0; i < 512; ++i)
        {
            const auto k = at + i - lead;
            const double g = std::pow(10.0, -3.0 / 20.0);
            l[static_cast<std::size_t>(i)] = static_cast<float>((k >= 0 && k < static_cast<std::int64_t>(deck.sentL.size()) ? deck.sentL[static_cast<std::size_t>(k)] * g : 0.0) + hiss(rng));
            r[static_cast<std::size_t>(i)] = static_cast<float>((k >= 0 && k < static_cast<std::int64_t>(deck.sentR.size()) ? deck.sentR[static_cast<std::size_t>(k)] * g : 0.0) + hiss(rng));
        }
        c->process(l.data(), r.data(), ol.data(), orr.data(), 512);
        for (float v : ol) peakOut = std::max(peakOut, static_cast<double>(std::abs(v)));
    }
    CHECK(peakOut == Approx(0.0)); // silent while the tape plays back
    REQUIRE(c->finishCapture());
    c->poll();
    REQUIRE(c->step() == WizardStep::Result);
    REQUIRE(c->record().has_value());
    CHECK(c->record()->status == MeasurementStatus::Valid);
    CHECK(c->record()->flow == DeckFlow::TwoHead);
    CHECK(c->record()->left.gainDb == Approx(-3.0).margin(0.3));
}

TEST_CASE("two-head: a playback that stops early is inconclusive, not guessed", "[wizard][two-head]")
{
    auto c = make(true);
    toMeasure(c);
    Path deck;
    measureThreeHead(c, deck);
    REQUIRE(c->next());
    REQUIRE(c->confirmStart());
    std::vector<float> l(512), r(512), ol(512), orr(512);
    const auto keep = static_cast<std::int64_t>(deck.sentL.size() * 6 / 10);
    for (std::int64_t at = 0; at < keep; at += 512)
    {
        for (int i = 0; i < 512; ++i)
        {
            const auto k = static_cast<std::size_t>(std::min<std::int64_t>(at + i, keep - 1));
            l[static_cast<std::size_t>(i)] = at + i < keep ? static_cast<float>(deck.sentL[k] * 0.7) : 0.0f;
            r[static_cast<std::size_t>(i)] = at + i < keep ? static_cast<float>(deck.sentR[k] * 0.7) : 0.0f;
        }
        c->process(l.data(), r.data(), ol.data(), orr.data(), 512);
    }
    REQUIRE(c->finishCapture());
    c->poll();
    REQUIRE(c->step() == WizardStep::Result);
    CHECK(c->record()->status == MeasurementStatus::Inconclusive);
    CHECK(c->record()->message.find("end marker") != std::string::npos);
}

TEST_CASE("the two flows give different instructions", "[wizard][steps]")
{
    auto three = make(false);
    auto two = make(true);
    passInterface(three);
    passInterface(two);
    CHECK(three->instruction().text.find("tape monitor") != std::string::npos);
    CHECK(two->instruction().text.find("tape monitor") == std::string::npos);
}
