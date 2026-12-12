#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "MeasurementStore.h"
#include "RecommendationEngine.h"

using namespace reeltease::calibration;
using namespace reeltease::presets;
using Catch::Approx;

namespace
{
struct TempFolder
{
    juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                         .getChildFile("reel-tease-meas-" + juce::String(juce::Time::currentTimeMillis()) + "-" +
                                       juce::String(juce::Random::getSystemRandom().nextInt64()));
    TempFolder() { dir.deleteRecursively(); }
    ~TempFolder() { dir.deleteRecursively(); }
};

PresetSelection chain(const std::string& deckId = "generic-three-head")
{
    PresetSelection s;
    s.interface = factoryInterfaces()[0];
    for (const auto& d : factoryDecks())
        if (d.id == deckId) s.deck = d;
    s.cassette = factoryCassettes()[0];
    return s;
}

ChannelMeasurement good(double clean = -10.0, std::optional<double> saturation = std::nullopt)
{
    ChannelMeasurement c;
    c.gainDb = -2.0;
    c.noiseDbfs = -70.0;
    c.snrDb = 45.0;
    c.thdPercent = 0.4;
    c.saturationLevelDbfs = saturation;
    c.highestCleanDbfs = clean;
    return c;
}

MeasurementRecord valid(const std::string& id = "m-20261203-001", const std::string& date = "2026-12-03")
{
    MeasurementRecord m;
    m.id = id;
    m.date = date;
    m.status = MeasurementStatus::Valid;
    m.flow = DeckFlow::ThreeHead;
    m.sequenceId = 18446744073709551000ULL; // beyond a double's exact range
    m.testedMaxDbfs = -7.0;
    m.selection = chain();
    m.left = good(-13.0, -10.0);
    m.right = good(-13.0, -10.0);
    m.latencySamples = 4410;
    return m;
}
} // namespace

TEST_CASE("a measurement round-trips through JSON, including a 64-bit sequence id", "[recommendation][record]")
{
    auto m = valid();
    m.zeroVuDbfs = -18.0;
    m.notes = {"left and right differ"};
    const auto back = recordFromSnapshot(snapshotText(m));
    REQUIRE(back.ok);
    CHECK(back.record == m);
    CHECK(back.record.sequenceId == 18446744073709551000ULL);
}

TEST_CASE("invalid records are refused on write and on read", "[recommendation][record]")
{
    auto m = valid();
    m.id = "Bad Id";
    CHECK_FALSE(validate(m).empty());
    m = valid();
    m.date = "";
    CHECK_FALSE(validate(m).empty());
    m = valid();
    m.left.gainDb = std::nan("");
    CHECK_FALSE(validate(m).empty());
    m = valid();
    m.testedMaxDbfs = 3.0;
    CHECK_FALSE(validate(m).empty());
    m = valid();
    m.zeroVuDbfs = -200.0;
    CHECK_FALSE(validate(m).empty());

    auto v = toVar(valid());
    v.getDynamicObject()->setProperty("status", "maybe");
    CHECK_FALSE(recordFromVar(v).ok);
    v = toVar(valid());
    v.getDynamicObject()->setProperty("version", 99);
    CHECK_FALSE(recordFromVar(v).ok);
    v = toVar(valid());
    v.getDynamicObject()->setProperty("left", juce::var("x"));
    CHECK_FALSE(recordFromVar(v).ok);
    CHECK_FALSE(recordFromSnapshot("not json").ok);
}

TEST_CASE("a clean measurement gives a recommendation tied to the weaker channel", "[recommendation]")
{
    auto m = valid();
    m.left = good(-13.0, -10.0);
    m.right = good(-19.0, -16.0);
    const auto r = recommend(m);
    CHECK(r.status == RecommendationStatus::Caution); // the channels differ by more than 3 dB
    REQUIRE(r.cleanLevelDbfs.has_value());
    CHECK(*r.cleanLevelDbfs == Approx(-19.0));
    REQUIRE(r.peakCeilingDbfs.has_value());
    CHECK(*r.peakCeilingDbfs == Approx(-19.5));
    CHECK_FALSE(r.lowerBound);
    CHECK(r.evidence.size() == 3);
    CHECK(r.evidence[0].find("Left") == 0);
    CHECK(r.evidence[1].find("Right") == 0);
    CHECK(r.confidence > 0.0);
}

TEST_CASE("no saturation seen: a lower bound, with less confidence and a warning", "[recommendation]")
{
    auto m = valid();
    m.left = good(-7.0);
    m.right = good(-7.0);
    const auto r = recommend(m);
    CHECK(r.lowerBound);
    CHECK(r.confidence < 0.7);
    CHECK(r.summary.find("At least") == 0);
    CHECK(r.status == RecommendationStatus::Caution);
    bool said = false;
    for (const auto& w : r.warnings) said = said || w.find("lower bound") != std::string::npos;
    CHECK(said);
}

TEST_CASE("the ceiling never goes above -1 dBFS", "[recommendation]")
{
    auto m = valid();
    m.left = good(0.0);
    m.right = good(0.0);
    CHECK(*recommend(m).peakCeilingDbfs == Approx(-1.0));
}

TEST_CASE("uncertain or troubled measurements lower the confidence and say why", "[recommendation]")
{
    const auto base = recommend(valid());
    CHECK(base.status == RecommendationStatus::Recommended);
    CHECK(base.warnings.empty());

    auto noisy = valid();
    noisy.left.snrDb = 24.0;
    CHECK(recommend(noisy).confidence < base.confidence);

    auto swapped = valid();
    swapped.swapped = true;
    CHECK(recommend(swapped).status == RecommendationStatus::Caution);

    auto imbalance = valid();
    imbalance.imbalanceDb = -2.5;
    CHECK(recommend(imbalance).confidence < base.confidence);

    auto lowSat = valid();
    lowSat.left = good(-37.0, -34.0);
    lowSat.right = good(-37.0, -34.0);
    const auto low = recommend(lowSat);
    CHECK(low.confidence <= 0.5);
    CHECK(low.warnings.front().find("very low level") != std::string::npos);

    auto slow = valid();
    slow.speedErrorPercent = 2.0;
    CHECK(recommend(slow).confidence < base.confidence);
}

TEST_CASE("an invalid measurement gives no figures", "[recommendation]")
{
    auto inconclusive = valid();
    inconclusive.status = MeasurementStatus::Inconclusive;
    inconclusive.message = "The return is too noisy.";
    auto r = recommend(inconclusive);
    CHECK(r.status == RecommendationStatus::Inconclusive);
    CHECK_FALSE(r.cleanLevelDbfs.has_value());
    CHECK_FALSE(r.peakCeilingDbfs.has_value());
    CHECK(r.confidence == Approx(0.0));
    CHECK(r.summary.find("too noisy") != std::string::npos);

    auto interrupted = valid();
    interrupted.status = MeasurementStatus::Interrupted;
    CHECK(recommend(interrupted).status == RecommendationStatus::Inconclusive);
}

TEST_CASE("no measurement means no recommendation, whatever the presets are", "[recommendation]")
{
    const auto r = recommend(std::nullopt);
    CHECK(r.status == RecommendationStatus::Inconclusive);
    CHECK_FALSE(r.cleanLevelDbfs.has_value());
    CHECK(r.summary.find("Not measured") == 0);
}

TEST_CASE("the absolute analog level is only claimed from a recorded 0 VU alignment", "[recommendation]")
{
    auto m = valid();
    const auto without = recommend(m);
    CHECK_FALSE(without.zeroVuDbfs.has_value());
    CHECK(without.absoluteLevelNote.find("unknown") != std::string::npos);
    m.zeroVuDbfs = -18.0;
    const auto with = recommend(m);
    CHECK(with.zeroVuDbfs == std::optional<double>(-18.0));
    CHECK(with.absoluteLevelNote.find("alignment") != std::string::npos);
}

TEST_CASE("makeRecord from a verdict: valid, inconclusive, clipped and interrupted", "[recommendation][record]")
{
    const auto seq = buildSequence(SequenceOptions{});
    ThreeHeadVerdict v;
    v.quality = Quality::Ok;
    v.analysis.quality = Quality::Ok;
    v.analysis.loopback.quality = Quality::Ok;
    v.analysis.loopback.left.gainDb = -2.0;
    v.analysis.loopback.right.gainDb = -2.5;
    v.analysis.loopback.latencySamples = 1234;
    v.analysis.left.snrDb = v.analysis.right.snrDb = 40.0;
    v.analysis.left.saturationLevelDbfs = -16.0;
    RunInfo run{"m-20261203-001", "2026-12-03", DeckFlow::ThreeHead, chain(), {}, 0.4, false, std::nullopt};

    const auto ok = makeRecord(seq, v, run);
    CHECK(ok.status == MeasurementStatus::Valid);
    CHECK(ok.left.highestCleanDbfs == Approx(-19.0)); // the step before the first saturated one
    CHECK(ok.right.highestCleanDbfs == Approx(seq.peakLevelDbfs)); // never saturated: the strongest level sent
    CHECK(ok.latencySamples == 1234);
    CHECK(ok.speedErrorPercent == Approx(0.4));
    CHECK(validate(ok).empty());

    auto clipped = run;
    clipped.captureClipped = true;
    const auto c = makeRecord(seq, v, clipped);
    CHECK(c.status == MeasurementStatus::Inconclusive);
    CHECK(c.message.find("full scale") != std::string::npos);

    ThreeHeadVerdict bad;
    bad.quality = Quality::Inconclusive;
    bad.message = "The return is too noisy.";
    const auto n = makeRecord(seq, bad, run);
    CHECK(n.status == MeasurementStatus::Inconclusive);
    CHECK(n.message == "The return is too noisy.");

    const auto i = makeInterrupted(seq, run, "The device was lost.");
    CHECK(i.status == MeasurementStatus::Interrupted);
    CHECK(i.message == "The device was lost.");
    CHECK(validate(i).empty());

    CHECK(captureClipped({0.1f, 1.0f}, {0.0f}));
    CHECK_FALSE(captureClipped({0.5f}, {-0.99f}));
}

TEST_CASE("the store keeps records immutable and never loses the last valid one", "[recommendation][store]")
{
    TempFolder tmp;
    MeasurementStore store(tmp.dir);
    const auto selection = chain();
    CHECK_FALSE(store.latestValid(selection, DeckFlow::ThreeHead).has_value());

    auto first = valid("m-20261203-001", "2026-12-03");
    REQUIRE(store.save(first).ok);
    CHECK_FALSE(store.save(first).ok); // same id: refused

    auto changed = first;
    changed.left.gainDb = -9.0;
    CHECK_FALSE(store.save(changed).ok); // not rewritten either
    CHECK(store.byId(first.id)->left.gainDb == Approx(-2.0));

    auto interrupted = valid("m-20261204-001", "2026-12-04");
    interrupted.status = MeasurementStatus::Interrupted;
    interrupted.message = "cancelled";
    const auto refused = store.save(interrupted);
    CHECK_FALSE(refused.ok);
    CHECK(refused.message.find("interrupted") != std::string::npos);

    auto noisy = valid("m-20261205-001", "2026-12-05");
    noisy.status = MeasurementStatus::Inconclusive;
    noisy.message = "noise";
    REQUIRE(store.save(noisy).ok); // kept as history
    CHECK(store.latestValid(selection, DeckFlow::ThreeHead)->id == first.id); // but never counts as valid

    auto newer = valid("m-20261206-001", "2026-12-06");
    REQUIRE(store.save(newer).ok);
    CHECK(store.latestValid(selection, DeckFlow::ThreeHead)->id == newer.id);
    CHECK(store.all().front().id == newer.id); // newest first
}

TEST_CASE("latestValid matches the chain and the deck flow, not a similar one", "[recommendation][store]")
{
    TempFolder tmp;
    MeasurementStore store(tmp.dir);
    REQUIRE(store.save(valid()).ok);
    CHECK(store.latestValid(chain(), DeckFlow::ThreeHead).has_value());
    CHECK_FALSE(store.latestValid(chain(), DeckFlow::TwoHead).has_value());
    CHECK_FALSE(store.latestValid(chain("generic-two-head"), DeckFlow::ThreeHead).has_value());
}

TEST_CASE("records survive a restart; damaged files are reported, not deleted", "[recommendation][store]")
{
    TempFolder tmp;
    {
        MeasurementStore store(tmp.dir);
        REQUIRE(store.save(valid()).ok);
    }
    tmp.dir.getChildFile("measurement-broken.json").replaceWithText("{ nope");
    MeasurementStore again(tmp.dir);
    CHECK(again.all().size() == 1);
    CHECK(again.problems().size() == 1);
    CHECK(tmp.dir.getChildFile("measurement-broken.json").existsAsFile());
    for (const auto& f : tmp.dir.findChildFiles(juce::File::findFiles, false, "*.tmp"))
        FAIL("a temporary file was left behind: " << f.getFileName());
}

TEST_CASE("ids are allocated per date and never reused", "[recommendation][store]")
{
    TempFolder tmp;
    MeasurementStore store(tmp.dir);
    CHECK(store.nextId("2026-12-03") == "m-20261203-001");
    REQUIRE(store.save(valid("m-20261203-001")).ok);
    CHECK(store.nextId("2026-12-03") == "m-20261203-002");
    CHECK(store.nextId("2026-12-04") == "m-20261204-001");
}

TEST_CASE("staleness: a changed preset or an old date, not a rerun of the same chain", "[recommendation]")
{
    const auto m = valid("m-20261203-001", "2026-12-03");
    CHECK_FALSE(isStale(m, chain(), "2026-12-10"));
    CHECK(isStale(m, chain("generic-two-head"), "2026-12-10"));
    auto edited = chain();
    edited.deck->name = "Renamed deck"; // the values the record was made with changed
    CHECK(isStale(m, edited, "2026-12-10"));
    CHECK(isStale(m, chain(), "2028-01-01")); // over a year
    CHECK(isStale(m, chain(), "garbage"));
    CHECK(daysBetween("2026-12-03", "2026-12-10") == 7);
    CHECK(daysBetween("2026-02-28", "2026-03-01") == 1);
    CHECK(daysBetween("2026-12-03", "bad") == -1);
}

TEST_CASE("the preparation engine gets the measured headroom, marked stale when the chain changed", "[recommendation]")
{
    auto m = valid();
    m.left = good(-13.0, -10.0);
    m.right = good(-15.0, -12.0);
    const auto fresh = calibrationInput(m, chain(), "2026-12-04");
    REQUIRE(fresh.has_value());
    CHECK(fresh->reference.id == m.id);
    CHECK(fresh->reference.analogHeadroomDb == Approx(-15.0)); // the weaker channel
    CHECK_FALSE(fresh->stale);
    CHECK(calibrationInput(m, chain("generic-two-head"), "2026-12-04")->stale);

    auto bad = m;
    bad.status = MeasurementStatus::Inconclusive;
    CHECK_FALSE(calibrationInput(bad, chain(), "2026-12-04").has_value());
}

TEST_CASE("a snapshot embedded in a project keeps the measurement the project was made with", "[recommendation][store]")
{
    reeltease::CassetteProject project;
    project.presets[kProjectSnapshotKey] = snapshotText(valid());
    TempFolder tmp;
    MeasurementStore store(tmp.dir);
    auto newer = valid("m-20261210-001", "2026-12-10");
    newer.left.gainDb = -6.0;
    REQUIRE(store.save(newer).ok);
    const auto snap = recordFromSnapshot(project.presets[kProjectSnapshotKey]);
    REQUIRE(snap.ok);
    CHECK(snap.record.id == "m-20261203-001");
    CHECK(snap.record.left.gainDb == Approx(-2.0));
}
