#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "PreparationEngine.h"

using namespace reeltease;
using namespace reeltease::preparation;
using Catch::Approx;

namespace
{
EngineInput item(std::uint64_t id, double lufs, double peak, double confidence = 1.0)
{
    EngineInput in;
    in.evidence.id = TrackId{id};
    in.evidence.lufs = lufs;
    in.evidence.samplePeakDb = peak;
    in.evidence.rmsDb = lufs - 1.5;
    in.evidence.crestFactorDb = peak - in.evidence.rmsDb;
    in.evidence.confidence = confidence;
    in.evidence.provenance.fileSizeBytes = 1;
    return in;
}

const PreparationProposal& of(const PreparationPlan& plan, std::uint64_t id)
{
    for (const auto& t : plan.tracks)
        if (t.id.value == id)
            return t;
    FAIL("no proposal for the track");
    return plan.tracks.front();
}

bool mentions(const PreparationProposal& p, const char* word)
{
    for (const auto& r : p.reasons)
        if (r.find(word) != std::string::npos)
            return true;
    return false;
}
} // namespace

TEST_CASE("the sequence reference is the median of usable evidence", "[preparation][engine]")
{
    auto stale = item(4, -5.0, -3.0);
    stale.stale = true;
    auto bad = item(5, -40.0, -30.0);
    bad.evidence.valid = false;
    const auto c = makeSequenceContext({item(1, -14.0, -2.0), item(2, -10.0, -2.0), item(3, -12.0, -2.0), stale, bad});
    CHECK(c.analysed == 3);
    CHECK(c.hasReference);
    CHECK(c.referenceLufs == Approx(-12.0));
    CHECK(c.spreadDb == Approx(4.0));
    CHECK_FALSE(makeSequenceContext({item(1, -14.0, -2.0)}).hasReference);
    CHECK(makeSequenceContext({}).analysed == 0);
}

TEST_CASE("already-ready material passes with no processing", "[preparation][engine]")
{
    const auto plan = recommend({item(1, -14.0, -3.0), item(2, -14.5, -3.5), item(3, -13.5, -3.0)}, Strength::Normal);
    for (const auto& t : plan.tracks)
    {
        CHECK(t.classification == PreparationClass::Ready);
        CHECK(t.settings.neutral());
        CHECK(t.settings.valid());
    }
    CHECK(plan.notes.back() == "3 ready, 0 adapt, 0 finish, 0 warning.");
}

TEST_CASE("no universal target: a programme that is quiet throughout stays quiet", "[preparation][engine]")
{
    const auto plan = recommend({item(1, -26.0, -8.0), item(2, -25.0, -7.0), item(3, -27.0, -9.0)}, Strength::Strong);
    for (const auto& t : plan.tracks)
    {
        CHECK(t.classification == PreparationClass::Ready);
        CHECK(t.settings.gainDb == 0.0);
    }
}

TEST_CASE("an inconsistent master is brought towards the programme, partly and capped", "[preparation][engine]")
{
    // reference -14 (median); the third master is 6 dB hotter, the fourth 5 dB quieter
    const std::vector<EngineInput> in{item(1, -14.0, -3.0), item(2, -14.0, -3.0), item(3, -8.0, -3.0), item(4, -19.0, -6.0), item(5, -14.0, -3.0)};
    const auto normal = recommend(in, Strength::Normal);
    CHECK(of(normal, 3).classification == PreparationClass::Adapt);
    CHECK(of(normal, 3).settings.gainDb == Approx(-3.0)); // (6 - 2) * 0.75, capped at 3 dB
    CHECK(of(normal, 4).settings.gainDb == Approx(2.3).margin(0.05)); // (5 - 2) * 0.75 = 2.25 -> 2.3, room under the ceiling
    CHECK(of(normal, 1).classification == PreparationClass::Ready);

    const auto gentle = recommend(in, Strength::Gentle);
    CHECK(of(gentle, 3).settings.gainDb == Approx(-1.5)); // (6 - 3) * 0.5
    CHECK(std::abs(of(gentle, 3).settings.gainDb) < std::abs(of(normal, 3).settings.gainDb));

    const auto strong = recommend(in, Strength::Strong);
    CHECK(of(strong, 3).settings.gainDb == Approx(-4.0)); // 5 dB beyond the deadband, capped at 4
    for (const auto* p : {&of(normal, 3), &of(gentle, 3), &of(strong, 3)})
        CHECK_FALSE(p->reasons.empty());
}

TEST_CASE("intentional quiet and loud sequencing is not flattened", "[preparation][engine]")
{
    // a quiet interlude 10 dB under the programme and a very loud finale 9 dB over it
    const auto plan = recommend({item(1, -14.0, -3.0), item(2, -14.0, -3.0), item(3, -24.0, -12.0), item(4, -14.0, -3.0), item(5, -5.5, -3.0)},
                                Strength::Strong);
    CHECK(of(plan, 3).settings.gainDb == 0.0);
    CHECK(mentions(of(plan, 3), "intentional"));
    CHECK(of(plan, 5).settings.gainDb == 0.0);
    CHECK(mentions(of(plan, 5), "intentional"));
}

TEST_CASE("a boost is never allowed to pass the peak ceiling", "[preparation][engine]")
{
    // quiet by 5 dB but its peak is already at -2.5 dBFS: only 1.5 dB of room under -1 dBFS
    const auto plan = recommend({item(1, -14.0, -3.0), item(2, -14.0, -3.0), item(3, -19.0, -2.5), item(4, -14.0, -3.0)}, Strength::Normal);
    const auto& t = of(plan, 3);
    CHECK(t.settings.gainDb <= 1.5);
    CHECK(t.predictedPeakDb <= kDigitalCeilingDb + 1.0e-9);
    CHECK(t.settings.peakControlDb == 0.0); // the boost was cut, not compensated by processing
    CHECK(mentions(t, "limited"));
}

TEST_CASE("a boost that cannot be afforded at all is dropped", "[preparation][engine]")
{
    const auto plan = recommend({item(1, -14.0, -3.0), item(2, -14.0, -3.0), item(3, -19.0, -1.2), item(4, -14.0, -3.0)}, Strength::Normal);
    CHECK(of(plan, 3).settings.gainDb == 0.0);
}

TEST_CASE("clipped sources are a warning and nothing is changed", "[preparation][engine]")
{
    const auto plan = recommend({item(1, -14.0, -3.0), item(2, -9.0, 0.0), item(3, -14.0, -3.0)}, Strength::Strong);
    const auto& t = of(plan, 2);
    CHECK(t.classification == PreparationClass::Warning);
    CHECK(t.settings.neutral());
    CHECK(mentions(t, "full scale"));
}

TEST_CASE("peaks over the ceiling get peak control, within the strength's limit", "[preparation][engine]")
{
    // a calibrated path with a 4.5 dB-lower ceiling than the digital one
    auto track = item(1, -14.0, -3.0);
    track.evidence.calibration = CalibrationReference{"deck", -2.5}; // ceiling = -2.5 - 0.5 = -3.0 -> just met
    CHECK(peakCeilingDb(track.evidence) == Approx(-3.0));
    CHECK(recommend({track, item(2, -14.0, -3.0)}, Strength::Normal).tracks[0].classification == PreparationClass::Ready);

    track.evidence.calibration = CalibrationReference{"deck", -3.0}; // ceiling -3.5: 0.5 dB over
    const auto plan = recommend({track, item(2, -14.0, -3.0)}, Strength::Normal);
    CHECK(plan.tracks[0].classification == PreparationClass::Finish);
    CHECK(plan.tracks[0].settings.peakControlDb == Approx(0.5));
    CHECK(plan.tracks[0].calibrationKnown);

    track.evidence.calibration = CalibrationReference{"deck", -4.5}; // ceiling -5: 2 dB over, beyond Normal's 1.5 dB
    const auto over = recommend({track, item(2, -14.0, -3.0)}, Strength::Normal);
    CHECK(over.tracks[0].classification == PreparationClass::Warning); // a warning, not more reduction
    CHECK(over.tracks[0].settings.peakControlDb == 0.0);
    CHECK(mentions(over.tracks[0], "peak control"));
    // Strong has the room for it
    CHECK(recommend({track, item(2, -14.0, -3.0)}, Strength::Strong).tracks[0].classification == PreparationClass::Finish);
}

TEST_CASE("a generous calibration never raises the ceiling above the digital one", "[preparation][engine]")
{
    auto e = item(1, -14.0, -3.0).evidence;
    e.calibration = CalibrationReference{"deck", 12.0};
    CHECK(peakCeilingDb(e) == Approx(kDigitalCeilingDb));
}

TEST_CASE("without a calibration the digital preparation says analog capacity is unknown", "[preparation][engine]")
{
    const auto plan = recommend({item(1, -14.0, -3.0), item(2, -14.0, -3.0)}, Strength::Normal);
    CHECK_FALSE(plan.tracks[0].calibrationKnown);
    CHECK(mentions(plan.tracks[0], "unknown"));
}

TEST_CASE("a changed calibration changes the proposal; the input is untouched", "[preparation][engine]")
{
    auto a = item(1, -14.0, -3.0);
    const auto before = a;
    auto b = a;
    b.evidence.calibration = CalibrationReference{"tight", -4.0};
    const auto free = recommend({a, item(2, -14.0, -3.0)}, Strength::Normal);
    const auto tight = recommend({b, item(2, -14.0, -3.0)}, Strength::Normal);
    CHECK(free.tracks[0].classification == PreparationClass::Ready);
    CHECK(tight.tracks[0].classification == PreparationClass::Finish);
    CHECK(a.evidence.lufs == before.evidence.lufs);
    CHECK(a.evidence.samplePeakDb == before.evidence.samplePeakDb);
}

TEST_CASE("uncertain evidence: no correction, a warning when one is called for", "[preparation][engine]")
{
    const auto plan = recommend({item(1, -14.0, -3.0), item(2, -14.0, -3.0), item(3, -8.0, -3.0, 0.4), item(4, -14.0, -3.0, 0.4), item(5, -14.0, -3.0)},
                                Strength::Normal);
    CHECK(of(plan, 3).classification == PreparationClass::Warning); // wants -3 dB but the analysis is uncertain
    CHECK(mentions(of(plan, 3), "uncertain"));
    CHECK(of(plan, 4).classification == PreparationClass::Ready);    // nothing to correct: uncertainty does not matter
}

TEST_CASE("unreadable, silent and stale evidence are warnings", "[preparation][engine]")
{
    auto unreadable = item(1, -14.0, -3.0);
    unreadable.evidence.valid = false;
    auto silent = item(2, -14.0, -3.0, 0.1);
    auto stale = item(3, -14.0, -3.0);
    stale.stale = true;
    const auto plan = recommend({unreadable, silent, stale, item(4, -14.0, -3.0), item(5, -14.0, -3.0)}, Strength::Normal);
    CHECK(of(plan, 1).classification == PreparationClass::Warning);
    CHECK(of(plan, 2).classification == PreparationClass::Warning);
    CHECK(of(plan, 3).classification == PreparationClass::Warning);
    CHECK(of(plan, 3).stale);
    CHECK(of(plan, 4).classification == PreparationClass::Ready);
}

TEST_CASE("subsonic energy and DC offset turn on the filter and nothing else", "[preparation][engine]")
{
    auto rumble = item(1, -14.0, -3.0);
    rumble.evidence.subsonicRatio = 0.05;
    auto dc = item(2, -14.0, -3.0);
    dc.evidence.dcOffset = 0.01;
    const auto plan = recommend({rumble, dc, item(3, -14.0, -3.0)}, Strength::Normal);
    for (std::uint64_t id : {1u, 2u})
    {
        CHECK(of(plan, id).classification == PreparationClass::Adapt);
        CHECK(of(plan, id).settings.subsonicFilter);
        CHECK(of(plan, id).settings.gainDb == 0.0);
        CHECK(of(plan, id).settings.toneTiltDb == 0.0); // unused stages stay bypassed
        CHECK(of(plan, id).settings.glueAmount == 0.0);
    }
    CHECK_FALSE(of(plan, 3).settings.subsonicFilter);
}

TEST_CASE("every proposal is valid and explained; a single track is not judged against itself", "[preparation][engine]")
{
    const auto plan = recommend({item(1, -9.0, -3.0)}, Strength::Strong);
    REQUIRE(plan.tracks.size() == 1);
    CHECK(plan.tracks[0].settings.valid());
    CHECK(plan.tracks[0].settings.gainDb == 0.0);
    CHECK_FALSE(plan.tracks[0].reasons.empty());
    CHECK(plan.notes[0] == "Only one track is analysed: loudness cannot be judged relative to the others.");
}
