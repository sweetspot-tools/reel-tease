#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "PreparationJson.h"
#include "PreparationProposal.h"

using namespace reeltease;
using namespace reeltease::preparation;
using Catch::Approx;

namespace
{
Track trackWithFile(std::uint64_t id, std::int64_t size, std::int64_t modified)
{
    Track t;
    t.id = TrackId{id};
    t.fileSizeBytes = size;
    t.fileModifiedMillis = modified;
    return t;
}

TrackMeasurement measurement(std::uint64_t id)
{
    TrackMeasurement m;
    m.id = TrackId{id};
    m.samplePeakDb = -1.0;
    m.rmsDb = -14.0;
    m.lufs = -12.5;
    return m;
}
} // namespace

TEST_CASE("evidence derives the crest factor and records where it came from", "[preparation][model]")
{
    const auto track = trackWithFile(7, 1000, 5000);
    const auto e = makeEvidence(measurement(7), track);
    CHECK(e.id.value == 7);
    CHECK(e.crestFactorDb == Approx(13.0));
    CHECK(e.provenance.fileSizeBytes == 1000);
    CHECK(e.provenance.fileModifiedMillis == 5000);
    CHECK(e.provenance.analyzerVersion == kAnalyzerVersion);
    CHECK_FALSE(e.truePeakDb.has_value()); // this analyzer does not measure inter-sample peaks
    CHECK_FALSE(e.calibration.has_value());
    CHECK(e.confidence == 1.0);
}

TEST_CASE("an unreadable file gives evidence with no confidence", "[preparation][model]")
{
    auto m = measurement(1);
    m.valid = false;
    const auto e = makeEvidence(m, trackWithFile(1, 10, 10));
    CHECK_FALSE(e.valid);
    CHECK(e.confidence == 0.0);
    CHECK(makeEvidence(measurement(1), trackWithFile(1, 10, 10), 3.0).confidence == 1.0); // clamped
}

TEST_CASE("evidence goes stale when the file or the analyzer changes", "[preparation][model]")
{
    const auto track = trackWithFile(1, 1000, 5000);
    auto e = makeEvidence(measurement(1), track);
    CHECK_FALSE(isStale(e, track));
    CHECK(isStale(e, trackWithFile(1, 1001, 5000)));
    CHECK(isStale(e, trackWithFile(1, 1000, 5001)));
    e.provenance.analyzerVersion = "older";
    CHECK(isStale(e, track));
    // A file whose identity was never recorded cannot be shown to be the one analysed.
    CHECK(isStale(makeEvidence(measurement(2), trackWithFile(2, 0, 0)), trackWithFile(2, 0, 0)));
}

TEST_CASE("the four states have stable names; an unknown one is a warning", "[preparation][model]")
{
    for (auto c : {PreparationClass::Ready, PreparationClass::Adapt, PreparationClass::Finish, PreparationClass::Warning})
        CHECK(classFromString(toString(c)) == c);
    CHECK(classFromString("quantum") == PreparationClass::Warning);
    CHECK(classFromString("") == PreparationClass::Warning);
}

TEST_CASE("settings: default does nothing, ranges are enforced", "[preparation][model]")
{
    PreparationSettings s;
    CHECK(s.neutral());
    CHECK(s.valid());
    s.gainDb = 1.0;
    CHECK_FALSE(s.neutral());
    s.bypass = true;
    CHECK(s.neutral()); // bypass silences every stage

    PreparationSettings bad;
    bad.peakControlDb = kMaxPeakControlDb + 0.1;
    CHECK_FALSE(bad.valid());
    bad = {};
    bad.glueAmount = 1.5;
    CHECK_FALSE(bad.valid());
    bad = {};
    bad.toneTiltDb = -7.0;
    CHECK_FALSE(bad.valid());
    bad = {};
    bad.gainDb = 30.0;
    CHECK_FALSE(bad.valid());
    bad = {};
    bad.gainDb = std::nan("");
    CHECK_FALSE(bad.valid());
}

TEST_CASE("accepted settings are separate from regenerated proposals", "[preparation][model]")
{
    PreparationState state;
    CHECK_FALSE(state.acceptProposal()); // nothing offered

    PreparationProposal first;
    first.id = TrackId{1};
    first.classification = PreparationClass::Adapt;
    first.settings.gainDb = 2.0;
    state.offer(first);
    REQUIRE(state.acceptProposal());
    CHECK(state.accepted->gainDb == 2.0);
    CHECK(state.accepted->source == PreparationSource::Proposal);

    PreparationProposal second = first;
    second.settings.gainDb = 4.0;
    state.offer(second); // regenerated
    CHECK(state.accepted->gainDb == 2.0); // what was accepted is untouched
    CHECK(state.proposal->settings.gainDb == 4.0);

    PreparationSettings mine;
    mine.gainDb = -1.0;
    REQUIRE(state.acceptUser(mine));
    CHECK(state.accepted->source == PreparationSource::User);
    state.offer(first);
    CHECK(state.accepted->gainDb == -1.0);

    PreparationSettings bad;
    bad.peakControlDb = 5.0;
    CHECK_FALSE(state.acceptUser(bad));
    CHECK(state.accepted->gainDb == -1.0);

    state.clearAccepted();
    CHECK_FALSE(state.accepted.has_value());
    CHECK(state.proposal.has_value());
}

TEST_CASE("a warning is never accepted as proposed", "[preparation][model]")
{
    PreparationState state;
    PreparationProposal w;
    w.classification = PreparationClass::Warning;
    state.offer(w);
    CHECK_FALSE(state.acceptProposal());
    CHECK_FALSE(state.accepted.has_value());
}

TEST_CASE("evidence round-trips, including calibration and true peak", "[preparation][json]")
{
    auto e = makeEvidence(measurement(9), trackWithFile(9, 4096, 777), 0.8);
    e.truePeakDb = -0.4;
    e.subsonicRatio = 0.02;
    e.dcOffset = 0.001;
    e.highBandRatio = 0.11;
    e.calibration = CalibrationReference{"deck-1", 3.5};

    const auto text = juce::JSON::toString(toVar(e));
    const auto back = evidenceFromVar(juce::JSON::parse(text));
    REQUIRE(back.has_value());
    CHECK(back->id.value == 9);
    CHECK(back->lufs == Approx(-12.5));
    CHECK(back->truePeakDb.value() == Approx(-0.4));
    CHECK(back->crestFactorDb == Approx(13.0));
    CHECK(back->subsonicRatio == Approx(0.02));
    REQUIRE(back->calibration.has_value());
    CHECK(back->calibration->id == "deck-1");
    CHECK(back->calibration->analogHeadroomDb == Approx(3.5));
    CHECK(back->confidence == Approx(0.8));
    CHECK(back->provenance.fileSizeBytes == 4096);
    CHECK(back->provenance.fileModifiedMillis == 777);
}

TEST_CASE("missing calibration stays missing after a round trip", "[preparation][json]")
{
    const auto e = makeEvidence(measurement(1), trackWithFile(1, 1, 1));
    const auto back = evidenceFromVar(juce::JSON::parse(juce::JSON::toString(toVar(e))));
    REQUIRE(back.has_value());
    CHECK_FALSE(back->calibration.has_value());
    CHECK_FALSE(back->truePeakDb.has_value());
}

TEST_CASE("unknown fields are ignored; required ones are not optional", "[preparation][json]")
{
    const auto e = makeEvidence(measurement(3), trackWithFile(3, 5, 5));
    auto v = toVar(e);
    v.getDynamicObject()->setProperty("fromTheFuture", "yes");
    CHECK(evidenceFromVar(v).has_value());

    auto missing = toVar(e);
    missing.getDynamicObject()->removeProperty("lufs");
    CHECK_FALSE(evidenceFromVar(missing).has_value());

    auto noMargin = toVar(makeEvidence(measurement(3), trackWithFile(3, 5, 5)));
    auto* cal = new juce::DynamicObject();
    cal->setProperty("id", "x");
    noMargin.getDynamicObject()->setProperty("calibration", juce::var(cal));
    CHECK_FALSE(evidenceFromVar(noMargin).has_value());

    CHECK_FALSE(evidenceFromVar(juce::var("nonsense")).has_value());
}

TEST_CASE("a proposal round-trips with its reasons; a newer state becomes a warning", "[preparation][json]")
{
    PreparationProposal p;
    p.id = TrackId{4};
    p.classification = PreparationClass::Finish;
    p.settings.gainDb = -1.5;
    p.settings.subsonicFilter = true;
    p.settings.glueAmount = 0.3;
    p.settings.peakControlDb = 1.0;
    p.reasons = {"gain -1.5 dB: closer to the sequence", "subsonic filter: 3% of energy below 20 Hz"};
    p.confidence = 0.9;
    p.calibrationKnown = true;
    p.predictedPeakDb = -2.5;

    const auto back = proposalFromVar(juce::JSON::parse(juce::JSON::toString(toVar(p))));
    REQUIRE(back.has_value());
    CHECK(back->classification == PreparationClass::Finish);
    CHECK(back->settings == p.settings);
    CHECK(back->reasons == p.reasons);
    CHECK(back->calibrationKnown);
    CHECK(back->predictedPeakDb == Approx(-2.5));

    auto future = toVar(p);
    future.getDynamicObject()->setProperty("class", "transmute");
    const auto fb = proposalFromVar(future);
    REQUIRE(fb.has_value());
    CHECK(fb->classification == PreparationClass::Warning);
    CHECK(fb->reasons.size() == 3); // the explanation says why

    auto outOfRange = toVar(p);
    outOfRange.getDynamicObject()->getProperty("settings").getDynamicObject()->setProperty("peakControlDb", 9.0);
    CHECK_FALSE(proposalFromVar(outOfRange).has_value());
}
