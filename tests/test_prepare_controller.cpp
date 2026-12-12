#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "PrepareController.h"

using namespace reeltease;
using namespace reeltease::preparation;
using Catch::Approx;

namespace
{
struct Fixture
{
    ProjectController project;
    std::vector<TrackId> a;

    Fixture() : project(make()) {}

    static CassetteProject make()
    {
        CassetteProject p;
        for (int i = 0; i < 5; ++i)
        {
            Track t;
            t.id = p.allocateTrackId();
            t.title = "t" + std::to_string(i);
            t.duration = Duration::fromSeconds(200);
            t.fileSizeBytes = 1000 + i;
            t.fileModifiedMillis = 5000;
            p.sideA.tracks.push_back(t);
        }
        return p;
    }

    const Track& track(int i) { return project.project().sideA.tracks[static_cast<std::size_t>(i)]; }

    PreparationEvidence evidence(int i, double lufs, double peak, double confidence = 1.0)
    {
        PreparationEvidence e;
        e.id = track(i).id;
        e.lufs = lufs;
        e.samplePeakDb = peak;
        e.rmsDb = lufs - 1.5;
        e.crestFactorDb = peak - e.rmsDb;
        e.confidence = confidence;
        e.provenance.fileSizeBytes = track(i).fileSizeBytes;
        e.provenance.fileModifiedMillis = track(i).fileModifiedMillis;
        return e;
    }

    void analyseAll(PrepareController& c, std::vector<std::pair<double, double>> levels)
    {
        const int token = c.beginAnalysis();
        for (int i = 0; i < static_cast<int>(levels.size()); ++i)
            REQUIRE(c.deliver(token, evidence(i, levels[static_cast<std::size_t>(i)].first, levels[static_cast<std::size_t>(i)].second)));
        c.finishAnalysis(token);
    }
};

const std::vector<std::pair<double, double>> kMixed = {{-14, -3}, {-14, -3}, {-8, -3}, {-14, -3}, {-14, -3}};
} // namespace

TEST_CASE("analysis can be cancelled; late results are ignored", "[prepare]")
{
    Fixture f;
    PrepareController c(f.project);
    const int first = c.beginAnalysis();
    CHECK(c.analysing());
    CHECK(c.deliver(first, f.evidence(0, -14, -3)));
    c.cancelAnalysis();
    CHECK_FALSE(c.analysing());
    CHECK_FALSE(c.deliver(first, f.evidence(1, -14, -3))); // arrives after the cancel
    CHECK(c.analysedCount() == 1);

    const int second = c.beginAnalysis();
    CHECK_FALSE(c.deliver(first, f.evidence(2, -14, -3))); // superseded run
    CHECK(c.deliver(second, f.evidence(2, -14, -3)));
    c.finishAnalysis(first); // a stale finish must not end the new run
    CHECK(c.analysing());
    c.finishAnalysis(second);
    CHECK_FALSE(c.analysing());
}

TEST_CASE("Prepare All makes proposals and changes nothing in the project", "[prepare]")
{
    Fixture f;
    PrepareController c(f.project);
    f.analyseAll(c, kMixed);
    c.prepareAll();
    const auto st = c.statuses();
    REQUIRE(st.size() == 5);
    CHECK(st[2].label == "ADAPT");
    CHECK(st[2].gainDb < 0.0);
    CHECK(st[0].label == "READY");
    for (std::size_t i = 0; i < 5; ++i)
        CHECK_FALSE(f.project.project().sideA.tracks[i].preparation.has_value());
    CHECK_FALSE(f.project.canUndo());
    CHECK(c.notes().size() >= 3);
}

TEST_CASE("Apply All writes the accepted settings as one undo step", "[prepare]")
{
    Fixture f;
    PrepareController c(f.project);
    f.analyseAll(c, kMixed);
    c.prepareAll();
    const auto r = c.applyAll();
    CHECK(r.applied == 5);
    CHECK(f.track(2).preparation.has_value());
    CHECK(f.track(2).preparation->gainDb < 0.0);
    CHECK(f.track(2).preparation->source == PreparationSource::Proposal);
    CHECK(f.track(0).preparation->neutral()); // ready: accepted as nothing to do

    REQUIRE(f.project.undo()); // a single step undoes all of it
    for (int i = 0; i < 5; ++i)
        CHECK_FALSE(f.track(i).preparation.has_value());
    CHECK_FALSE(f.project.canUndo());
}

TEST_CASE("a user override survives regeneration and Apply All", "[prepare]")
{
    Fixture f;
    PrepareController c(f.project);
    f.analyseAll(c, kMixed);
    c.prepareAll();
    c.applyAll();

    PreparationSettings mine;
    mine.gainDb = -1.0;
    mine.subsonicFilter = true;
    REQUIRE(c.override_(f.track(2).id, mine));
    CHECK(c.status(f.track(2).id).userEdited);

    c.setStrength(Strength::Strong);
    c.prepareAll(); // regenerates every proposal
    CHECK(f.track(2).preparation->gainDb == -1.0); // the accepted settings were not touched
    CHECK(c.stateOf(f.track(2).id).proposal->settings.gainDb != -1.0);

    const auto r = c.applyAll();
    CHECK(r.keptUserEdits == 1);
    CHECK(f.track(2).preparation->gainDb == -1.0);
    CHECK(f.track(2).preparation->source == PreparationSource::User);
}

TEST_CASE("an invalid override is refused and changes nothing", "[prepare]")
{
    Fixture f;
    PrepareController c(f.project);
    PreparationSettings bad;
    bad.peakControlDb = 9.0;
    CHECK_FALSE(c.override_(f.track(0).id, bad));
    CHECK_FALSE(f.track(0).preparation.has_value());
    CHECK_FALSE(f.project.canUndo());
}

TEST_CASE("a single track can be applied, cleared, and undone", "[prepare]")
{
    Fixture f;
    PrepareController c(f.project);
    f.analyseAll(c, kMixed);
    c.prepareAll();
    REQUIRE(c.applyTo(f.track(2).id));
    CHECK(f.track(2).preparation.has_value());
    CHECK_FALSE(f.track(1).preparation.has_value());
    REQUIRE(c.clear(f.track(2).id));
    CHECK_FALSE(f.track(2).preparation.has_value());
    CHECK_FALSE(c.clear(f.track(2).id)); // nothing to clear
    REQUIRE(f.project.undo());
    CHECK(f.track(2).preparation.has_value());
}

TEST_CASE("a warning is not applied by Apply All", "[prepare]")
{
    Fixture f;
    PrepareController c(f.project);
    f.analyseAll(c, {{-14, -3}, {-14, -3}, {-9, 0.0}, {-14, -3}, {-14, -3}}); // the third is clipped
    c.prepareAll();
    CHECK(c.status(f.track(2).id).label == "WARNING");
    const auto r = c.applyAll();
    CHECK(r.skippedWarnings == 1);
    CHECK(r.applied == 4);
    CHECK_FALSE(f.track(2).preparation.has_value());
    CHECK_FALSE(c.applyTo(f.track(2).id));
}

TEST_CASE("an unanalysed or stale track is labelled as such and not prepared", "[prepare]")
{
    Fixture f;
    PrepareController c(f.project);
    const int token = c.beginAnalysis();
    for (int i : {0, 1, 3, 4})
        c.deliver(token, f.evidence(i, -14, -3));
    c.finishAnalysis(token);
    c.prepareAll();
    CHECK(c.status(f.track(2).id).label == "NOT ANALYSED");
    CHECK(c.status(f.track(2).id).reasons.front().find("Analyze") != std::string::npos);
    CHECK_FALSE(c.applyTo(f.track(2).id));

    // the file changes after analysis
    auto changed = f.project.project();
    changed.sideA.tracks[0].fileSizeBytes += 1;
    f.project.replaceProject(changed);
    c.prepareAll();
    CHECK(c.status(f.track(0).id).label == "STALE");
    CHECK(c.status(f.track(0).id).stale);
}

TEST_CASE("without a calibration the analog side is unknown; a calibration adds margin and changes advice", "[prepare]")
{
    Fixture f;
    PrepareController c(f.project);
    f.analyseAll(c, kMixed);
    c.prepareAll();
    CHECK_FALSE(c.status(f.track(0).id).calibrationKnown);
    CHECK_FALSE(c.status(f.track(0).id).marginDb.has_value());
    CHECK(c.calibrationText() == "No calibration: analog tape capacity unknown");
    CHECK(c.notes().back().find("analog tape capacity is unknown") != std::string::npos);

    c.setCalibration(CalibrationInput{{"deck-1", 3.0}, false});
    c.prepareAll();
    const auto s = c.status(f.track(0).id);
    CHECK(s.calibrationKnown);
    REQUIRE(s.marginDb.has_value());
    CHECK(*s.marginDb == Approx(-1.0 - (-3.0)));  // ceiling -1.0 dBFS, peak -3.0
    CHECK(c.calibrationText().find("deck-1") != std::string::npos);

    // a tighter path: the same material now needs peak control
    c.setCalibration(CalibrationInput{{"tight", -3.0}, false});
    c.prepareAll();
    CHECK(c.status(f.track(0).id).label == "FINISH");

    // out of date: not used, and the UI is told
    c.setCalibration(CalibrationInput{{"tight", -3.0}, true});
    c.prepareAll();
    CHECK_FALSE(c.status(f.track(0).id).calibrationKnown);
    CHECK(c.status(f.track(0).id).label == "READY");
    CHECK(c.calibrationText() == "Calibration out of date: analog tape capacity unknown");
}

TEST_CASE("a clipped source or a clipping boost blocks playback until it is recorded as allowed", "[prepare]")
{
    Fixture f;
    PrepareController c(f.project);
    f.analyseAll(c, {{-14, -3}, {-14, -3}, {-9, 0.0}, {-14, -3}, {-14, -3}});
    const auto blocks = c.playbackBlocks();
    REQUIRE(blocks.size() == 1);
    CHECK(blocks[0].id == f.track(2).id);
    CHECK(blocks[0].reason.find("full scale") != std::string::npos);

    REQUIRE(c.allowClipping(f.track(2).id, true));
    CHECK(f.track(2).clippingOverride); // recorded in the project
    CHECK(c.playbackBlocks().empty());
    REQUIRE(f.project.undo());
    CHECK(c.playbackBlocks().size() == 1);

    // a boost that would clip
    PrepareController d(f.project);
    f.analyseAll(d, {{-14, -3}, {-14, -3}, {-14, -3}, {-14, -3}, {-14, -3}});
    PreparationSettings loud;
    loud.gainDb = 4.0;
    REQUIRE(d.override_(f.track(1).id, loud));
    CHECK(d.playbackBlocks().size() == 1); // -3 + 4 = +1 dBFS
}
