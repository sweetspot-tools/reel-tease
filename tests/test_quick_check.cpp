#include "QuickCheck.h"
#include "SessionLog.h"
#include "calibration_rig.h"

using namespace calibration_rig;
using Catch::Approx;

namespace
{
CalibrationSequence checkSequence()
{
    SequenceOptions o;
    o.profile = Profile::Quick;
    o.markerVariant = 2;
    return buildSequence(o);
}

struct Capture { std::vector<float> l, r; };

// The sequence played through `path`, with `lead` frames of silence before it.
Capture through(const CalibrationSequence& s, Path& path, std::int64_t lead = 0)
{
    constexpr int n = 512;
    std::vector<float> inL(n), inR(n), outL(n), outR(n);
    const std::int64_t total = lead + s.totalSamples + 48000;
    for (std::int64_t at = 0; at < total; at += n)
    {
        render(s, at - lead, n, outL.data(), outR.data());
        path.input(n, inL, inR);
        path.sent(outL.data(), outR.data(), n);
    }
    return {path.backL, path.backR};
}

MeasurementRecord reference(DeckFlow flow = DeckFlow::ThreeHead)
{
    MeasurementRecord m;
    m.id = "m-20261201-001";
    m.date = "2026-12-01";
    m.status = MeasurementStatus::Valid;
    m.flow = flow;
    m.selection = chain(flow == DeckFlow::TwoHead);
    m.device = "Interface";
    m.outputChannels = {0, 1};
    m.inputChannels = {0, 1};
    m.testedMaxDbfs = -7.0;
    for (auto* c : {&m.left, &m.right})
    {
        c->gainDb = -2.0;
        c->noiseDbfs = -75.0;
        c->snrDb = 40.0;
        c->highestCleanDbfs = -13.0;
    }
    return m;
}

QuickCheckResult run(const MeasurementRecord& ref, const Capture& cap, const CalibrationSequence& seq, RoutingPlan routing = routingWithMonitoringOff(),
                     PresetSelection current = {}, const std::string& today = "2026-12-12")
{
    if (!current.deck) current = ref.selection;
    QuickCheckInput in;
    in.reference = &ref;
    in.current = current;
    in.routing = routing;
    in.today = today;
    in.sequence = &seq;
    in.left = &cap.l;
    in.right = &cap.r;
    return quickCheck(in);
}

const CheckItem* find(const QuickCheckResult& r, const char* id)
{
    for (const auto& i : r.items)
        if (i.id == id) return &i;
    return nullptr;
}

Path goodPath()
{
    Path p;
    p.gainDb = -2.0;
    p.hissDbfs = -75.0;
    return p;
}
} // namespace

TEST_CASE("an unchanged chain passes, with evidence for every check", "[quick]")
{
    const auto seq = checkSequence();
    auto path = goodPath();
    const auto r = run(reference(), through(seq, path, 20000), seq);
    CHECK(r.overall == CheckStatus::Pass);
    CHECK(r.passed());
    for (const auto& i : r.items)
    {
        INFO(i.id << ": " << i.evidence);
        CHECK(i.status == CheckStatus::Pass);
        CHECK_FALSE(i.evidence.empty());
        CHECK(i.action.empty());
    }
    CHECK(r.items.size() >= 7);
}

TEST_CASE("a gain shift names the channel and the size", "[quick]")
{
    const auto seq = checkSequence();
    auto path = goodPath();
    path.gainDb = 2.0; // 4 dB more than the calibration
    const auto r = run(reference(), through(seq, path, 20000), seq);
    CHECK(r.overall == CheckStatus::Mismatch);
    REQUIRE(find(r, "level") != nullptr);
    CHECK(find(r, "level")->status == CheckStatus::Mismatch);
    CHECK(find(r, "level")->evidence.find("+4.0") != std::string::npos);
    CHECK_FALSE(find(r, "level")->action.empty());
    CHECK(find(r, "channels")->status == CheckStatus::Pass); // the rest is fine
}

TEST_CASE("a small shift within tolerance still passes", "[quick]")
{
    const auto seq = checkSequence();
    auto path = goodPath();
    path.gainDb = -1.4;
    CHECK(run(reference(), through(seq, path, 20000), seq).passed());
}

TEST_CASE("swapped channels are caught", "[quick]")
{
    const auto seq = checkSequence();
    auto path = goodPath();
    path.swap = true;
    const auto r = run(reference(), through(seq, path, 20000), seq);
    CHECK(r.overall == CheckStatus::Mismatch);
    CHECK(find(r, "channels")->status == CheckStatus::Mismatch);
    CHECK(find(r, "channels")->evidence.find("swapped") != std::string::npos);
}

TEST_CASE("a missing channel is a mismatch that says which", "[quick]")
{
    const auto seq = checkSequence();
    auto path = goodPath();
    auto cap = through(seq, path, 20000);
    std::fill(cap.r.begin(), cap.r.end(), 0.0f); // the right cable is out
    const auto r = run(reference(), cap, seq);
    CHECK(r.overall == CheckStatus::Mismatch);
    REQUIRE(find(r, "channels") != nullptr);
    CHECK(find(r, "channels")->evidence.find("right") != std::string::npos);
}

TEST_CASE("added noise is caught", "[quick]")
{
    const auto seq = checkSequence();
    auto path = goodPath();
    path.hissDbfs = -55.0; // 20 dB more than at the calibration
    const auto r = run(reference(), through(seq, path, 20000), seq);
    CHECK(find(r, "noise")->status == CheckStatus::Mismatch);
    CHECK(r.overall == CheckStatus::Mismatch);
}

TEST_CASE("a clipped return is caught", "[quick]")
{
    const auto seq = checkSequence();
    auto path = goodPath();
    path.spikeAt = 90000;
    const auto r = run(reference(), through(seq, path, 20000), seq);
    CHECK(find(r, "clipping")->status == CheckStatus::Mismatch);
}

TEST_CASE("a different routing is a mismatch", "[quick]")
{
    const auto seq = checkSequence();
    auto path = goodPath();
    auto routing = routingWithMonitoringOff();
    routing.inputChannels = {2, 3};
    const auto r = run(reference(), through(seq, path, 20000), seq, routing);
    CHECK(find(r, "routing")->status == CheckStatus::Mismatch);
    CHECK(r.overall == CheckStatus::Mismatch);
}

TEST_CASE("input monitoring switched on is a mismatch with the reason", "[quick]")
{
    const auto seq = checkSequence();
    auto path = goodPath();
    auto routing = routingWithMonitoringOff();
    routing.inputMonitoringEnabled = true;
    const auto r = run(reference(), through(seq, path, 20000), seq, routing);
    CHECK(r.overall == CheckStatus::Mismatch);
    bool said = false;
    for (const auto& i : r.items) said = said || i.evidence.find("monitoring") != std::string::npos;
    CHECK(said);
}

TEST_CASE("a calibration made for other equipment, or long ago, is stale", "[quick]")
{
    const auto seq = checkSequence();
    auto path = goodPath();
    auto other = reference().selection;
    other.deck = factoryDecks()[1];
    other.deck->name = "Another deck";
    CHECK(find(run(reference(), through(seq, path, 20000), seq, routingWithMonitoringOff(), other), "calibration")->status == CheckStatus::Mismatch);
    auto path2 = goodPath();
    CHECK(find(run(reference(), through(seq, path2, 20000), seq, routingWithMonitoringOff(), {}, "2028-06-01"), "calibration")->status == CheckStatus::Mismatch);
}

TEST_CASE("an invalid calibration or a missing one is inconclusive, never a pass", "[quick]")
{
    const auto seq = checkSequence();
    auto path = goodPath();
    auto ref = reference();
    ref.status = MeasurementStatus::Inconclusive;
    const auto cap = through(seq, path, 20000);
    CHECK(run(ref, cap, seq).overall != CheckStatus::Pass);
    QuickCheckInput none;
    CHECK(quickCheck(none).overall == CheckStatus::Inconclusive);
}

TEST_CASE("a capture that holds no signal is inconclusive, not a pass", "[quick]")
{
    const auto seq = checkSequence();
    Path silent;
    silent.kind = Path::Kind::Silent;
    silent.hissDbfs = -70.0;
    const auto r = run(reference(), through(seq, silent, 20000), seq);
    CHECK(r.overall == CheckStatus::Inconclusive);
    CHECK_FALSE(r.passed());
    CHECK(find(r, "signal")->status == CheckStatus::Inconclusive);
}

TEST_CASE("two-head: the playback is recognised and checked the same way", "[quick][two-head]")
{
    const auto seq = checkSequence();
    auto path = goodPath();
    const auto ref = reference(DeckFlow::TwoHead);
    const auto cap = through(seq, path, 60000); // the tape plays back after a lead-in
    CHECK(run(ref, cap, seq).overall == CheckStatus::Pass);

    auto hot = goodPath();
    hot.gainDb = 3.0;
    CHECK(find(run(ref, through(seq, hot, 60000), seq), "level")->status == CheckStatus::Mismatch);

    // some other recording: not this check's sequence
    SequenceOptions other;
    other.profile = Profile::Quick;
    other.markerVariant = 5;
    const auto wrong = buildSequence(other);
    auto path2 = goodPath();
    CHECK(run(ref, through(wrong, path2, 60000), seq).overall == CheckStatus::Inconclusive);
}

TEST_CASE("the session log keeps every entry and survives a restart", "[quick][log]")
{
    TempFolder tmp;
    const auto file = tmp.dir.getChildFile("logs").getChildFile("sessions.jsonl");
    {
        SessionLog log(file);
        QuickCheckResult r;
        r.overall = CheckStatus::Mismatch;
        r.items.push_back({"level", "Level", CheckStatus::Mismatch, "Left +4.0 dB", "set it back"});
        r.items.push_back({"noise", "Noise", CheckStatus::Pass, "fine", ""});
        REQUIRE(log.append(entryFor(r, "quick-check", "Mix 3", "2026-12-12")));
        REQUIRE(log.append(entryFor(r, "proceed-anyway", "Mix 3", "2026-12-12")));
    }
    SessionLog again(file);
    const auto entries = again.read();
    REQUIRE(entries.size() == 2);
    CHECK(entries[0].kind == "quick-check");
    CHECK(entries[1].kind == "proceed-anyway");
    CHECK(entries[1].project == "Mix 3");
    CHECK(entries[1].outcome == "MISMATCH");
    REQUIRE(entries[1].details.size() == 1); // only what was not a pass
    CHECK(entries[1].details[0].find("Left +4.0") != std::string::npos);

    file.appendText("{ broken\n"); // a damaged line is skipped, the rest still read
    CHECK(again.read().size() == 2);
    CHECK_FALSE(SessionLog(juce::File()).append(entries[0]));
}

// ---- through the wizard -----------------------------------------------------------------------------------------------

namespace
{
Wizard quickWizard(const MeasurementRecord& ref, bool two)
{
    WizardOptions o;
    o.today = "2026-12-12";
    o.reference = ref;
    o.current = ref.selection;
    Wizard w{std::make_unique<CalibrationWizardController>(o)};
    w->setRouting(routing());
    (void) two;
    return w;
}
}

TEST_CASE("quick check through the wizard: straight to a short run, then a verdict that is logged", "[quick][wizard]")
{
    TempFolder tmp;
    SessionLog log(tmp.dir.getChildFile("sessions.jsonl"));
    auto w = quickWizard(reference(), false);
    CHECK(w->step() == WizardStep::Routing);
    REQUIRE(w->next());
    REQUIRE(w->step() == WizardStep::Measure);
    CHECK(w->instruction().title == "Quick check");

    auto path = goodPath();
    REQUIRE(w->confirmStart());
    const auto p = pump(w, path, [&] { return w->step() != WizardStep::Measure; });
    CHECK(p.peakDbfs <= kLowLevelCeilingDbfs + 1.0e-6); // quiet from first to last
    REQUIRE(w->step() == WizardStep::Result);
    REQUIRE(w->quickResult().has_value());
    CHECK(w->quickResult()->passed());
    CHECK(w->instruction().title == "The chain matches");
    CHECK_FALSE(w->proceedAnyway(log, "Mix 3")); // nothing to go ahead against
    REQUIRE(w->finishQuick(log, "Mix 3"));
    CHECK(log.read().size() == 1);
    CHECK(log.read()[0].outcome == "PASS");
}

TEST_CASE("quick check through the wizard: a mismatch can be gone ahead with, and that is on the record", "[quick][wizard]")
{
    TempFolder tmp;
    SessionLog log(tmp.dir.getChildFile("sessions.jsonl"));
    auto w = quickWizard(reference(), false);
    REQUIRE(w->next());
    auto path = goodPath();
    path.gainDb = 3.0;
    REQUIRE(w->confirmStart());
    pump(w, path, [&] { return w->step() != WizardStep::Measure; });
    REQUIRE(w->step() == WizardStep::Result);
    CHECK_FALSE(w->quickResult()->passed());
    CHECK(w->instruction().title == "Check the chain");
    REQUIRE(w->proceedAnyway(log, "Mix 3"));
    const auto entries = log.read();
    REQUIRE(entries.size() == 2);
    CHECK(entries[0].kind == "quick-check");
    CHECK(entries[1].kind == "proceed-anyway");
    CHECK(w->step() == WizardStep::Done);
}

TEST_CASE("quick check needs the same safe routing as the full run", "[quick][wizard]")
{
    auto w = quickWizard(reference(), false);
    auto bad = routing();
    bad.inputMonitoringEnabled = true;
    w->setRouting(bad);
    CHECK_FALSE(w->next());
    CHECK(w->message().find("monitoring") != std::string::npos);
}
