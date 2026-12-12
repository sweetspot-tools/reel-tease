#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "ProjectController.h"

using namespace reeltease;

namespace
{
// Side A: tracks 1,2,3 (10 s each, pauses 1,2,3 s). Side B: 4,5. Unplaced: 6.
CassetteProject sample()
{
    CassetteProject p;
    const auto add = [&p](std::vector<Track>& into, double pause) {
        Track t;
        t.id = p.allocateTrackId();
        t.title = "t" + std::to_string(t.id.value);
        t.duration = Duration::fromSeconds(10);
        t.transition.pause = Duration::fromSeconds(pause);
        into.push_back(t);
    };
    add(p.sideA.tracks, 1);
    add(p.sideA.tracks, 2);
    add(p.sideA.tracks, 3);
    add(p.sideB.tracks, 4);
    add(p.sideB.tracks, 5);
    add(p.unplaced, 6);
    return p;
}

std::vector<std::uint64_t> ids(const std::vector<Track>& tracks)
{
    std::vector<std::uint64_t> v;
    for (const auto& t : tracks)
        v.push_back(t.id.value);
    return v;
}

using V = std::vector<std::uint64_t>;
constexpr TrackId id(std::uint64_t v) { return TrackId { v }; }
} // namespace

TEST_CASE("drag within a side: the track ends up at the destination index", "[side-list]")
{
    ProjectController c(sample());
    // Index is the position the track has once it has been taken out and put back.
    REQUIRE(c.moveTrack(id(1), { ListId::SideA, 2 }));
    CHECK(ids(c.project().sideA.tracks) == V { 2, 3, 1 });
    REQUIRE(c.moveTrack(id(1), { ListId::SideA, 0 }));
    CHECK(ids(c.project().sideA.tracks) == V { 1, 2, 3 });
    REQUIRE(c.moveTrack(id(2), { ListId::SideA, 99 })); // clamped to the end
    CHECK(ids(c.project().sideA.tracks) == V { 1, 3, 2 });
}

TEST_CASE("dropping a track where it already is changes nothing and is not an undo step", "[side-list]")
{
    ProjectController c(sample());
    CHECK_FALSE(c.moveTrack(id(2), { ListId::SideA, 1 }));
    CHECK_FALSE(c.canUndo());
    CHECK_FALSE(c.moveTrack(id(99), { ListId::SideA, 0 })); // unknown track
    CHECK_FALSE(c.canUndo());
}

TEST_CASE("drag between sides and from or to the unplaced list", "[side-list]")
{
    ProjectController c(sample());
    REQUIRE(c.moveTrack(id(2), { ListId::SideB, 1 }));
    CHECK(ids(c.project().sideA.tracks) == V { 1, 3 });
    CHECK(ids(c.project().sideB.tracks) == V { 4, 2, 5 });

    REQUIRE(c.moveTrack(id(6), { ListId::SideA, 0 }));
    CHECK(ids(c.project().unplaced).empty());
    CHECK(ids(c.project().sideA.tracks) == V { 6, 1, 3 });

    REQUIRE(c.moveTrack(id(3), { ListId::Unplaced, 0 }));
    CHECK(ids(c.project().unplaced) == V { 3 });
    CHECK(c.project().sideA.tracks.size() + c.project().sideB.tracks.size() + c.project().unplaced.size() == 6);
    CHECK_NOTHROW(c.project().validate());
}

TEST_CASE("keyboard equivalents: up, down, other side", "[side-list]")
{
    ProjectController c(sample());
    REQUIRE(c.moveUp(id(3)));
    CHECK(ids(c.project().sideA.tracks) == V { 1, 3, 2 });
    CHECK_FALSE(c.moveUp(id(1))); // already first
    REQUIRE(c.moveDown(id(1)));
    CHECK(ids(c.project().sideA.tracks) == V { 3, 1, 2 });
    CHECK_FALSE(c.moveDown(id(2))); // already last

    // To the other side at the same position (clamped), so the row stays where the eye expects it.
    REQUIRE(c.moveToOtherSide(id(1)));
    CHECK(ids(c.project().sideA.tracks) == V { 3, 2 });
    CHECK(ids(c.project().sideB.tracks) == V { 4, 1, 5 });
    REQUIRE(c.moveToOtherSide(id(2))); // index 1 on A, so index 1 on B
    CHECK(ids(c.project().sideB.tracks) == V { 4, 2, 1, 5 });
    REQUIRE(c.moveToOtherSide(id(2))); // back; index 1 is clamped to the end of the shorter side A
    CHECK(ids(c.project().sideA.tracks) == V { 3, 2 });

    CHECK_FALSE(c.moveToOtherSide(id(6))); // unplaced tracks have no "other side"
}

TEST_CASE("every command is one undo step and redo replays it", "[side-list]")
{
    ProjectController c(sample());
    const auto start = c.project();
    c.moveTrack(id(1), { ListId::SideB, 0 });
    c.setPause(id(4), Duration::fromSeconds(7));
    c.moveDown(id(1));

    REQUIRE(c.undo());
    CHECK(c.project().sideB.tracks[0].id.value == 1);
    CHECK(c.project().sideB.tracks[1].transition.pause == Duration::fromSeconds(7)); // setPause still in place
    REQUIRE(c.undo());
    CHECK(c.project().sideB.tracks[1].transition.pause == Duration::fromSeconds(4));
    REQUIRE(c.undo());
    CHECK(ids(c.project().sideA.tracks) == ids(start.sideA.tracks));
    CHECK(ids(c.project().sideB.tracks) == ids(start.sideB.tracks));
    CHECK_FALSE(c.canUndo());
    CHECK_FALSE(c.undo());

    REQUIRE(c.redo());
    REQUIRE(c.redo());
    REQUIRE(c.redo());
    CHECK_FALSE(c.canRedo());
    CHECK(ids(c.project().sideB.tracks) == V { 4, 1, 5 });
}

TEST_CASE("a new command after undo drops the redo history", "[side-list]")
{
    ProjectController c(sample());
    c.moveTrack(id(1), { ListId::SideB, 0 });
    c.undo();
    REQUIRE(c.canRedo());
    c.moveTrack(id(2), { ListId::SideB, 0 });
    CHECK_FALSE(c.canRedo());
}

TEST_CASE("the pause belongs to its track and follows it", "[side-list]")
{
    ProjectController c(sample());
    // Track 2 has a 2 s pause. Moving it keeps the 2 s whichever side it lands on.
    REQUIRE(c.moveTrack(id(2), { ListId::SideB, 0 }));
    CHECK(c.project().findTrack(id(2))->transition.pause == Duration::fromSeconds(2));

    // The pause of the track that ends a side is kept but not played or counted.
    REQUIRE(c.moveTrack(id(3), { ListId::SideB, 99 })); // track 3 (pause 3 s) becomes last of B
    const auto& b = c.project().sideB;
    REQUIRE(b.tracks.back().id == id(3));
    CHECK(b.tracks.back().transition.pause == Duration::fromSeconds(3));
    // B = 2, 4, 5, 3 → 40 s of music + pauses of 2, 4, 5 (not 3's).
    CHECK(sideDuration(b) == Duration::fromSeconds(40 + 2 + 4 + 5));

    // Put a track after it: its pause counts again.
    REQUIRE(c.moveTrack(id(1), { ListId::SideB, 99 }));
    CHECK(sideDuration(c.project().sideB) == Duration::fromSeconds(50 + 2 + 4 + 5 + 3));
}

TEST_CASE("setPause edits one track and rejects nothing silently", "[side-list]")
{
    ProjectController c(sample());
    REQUIRE(c.setPause(id(1), Duration::fromSeconds(3.5)));
    CHECK(c.project().findTrack(id(1))->transition.pause == Duration::fromSeconds(3.5));
    CHECK_FALSE(c.setPause(id(1), Duration::fromSeconds(3.5))); // unchanged: no history entry
    CHECK_FALSE(c.setPause(id(99), Duration::fromSeconds(1)));
}

TEST_CASE("applying an arrangement candidate is one undo step", "[side-list]")
{
    ProjectController c(sample());
    ArrangementCandidate candidate;
    candidate.sideA = { id(1), id(2) };
    candidate.sideB = { id(3), id(4), id(5), id(6) };
    REQUIRE(c.applyArrangement(candidate));
    CHECK(ids(c.project().sideA.tracks) == V { 1, 2 });
    CHECK(ids(c.project().sideB.tracks) == V { 3, 4, 5, 6 });
    REQUIRE(c.undo());
    CHECK(ids(c.project().sideA.tracks) == V { 1, 2, 3 });
    CHECK(ids(c.project().unplaced) == V { 6 });
}

TEST_CASE("listeners hear every change, including undo", "[side-list]")
{
    ProjectController c(sample());
    int calls = 0;
    c.addListener([&calls] { ++calls; });
    c.moveUp(id(2));
    c.undo();
    c.redo();
    CHECK(calls == 3);
    c.moveUp(id(2)); // already first after the redo: refused, no change, no call
    CHECK(calls == 3);
}

TEST_CASE("added tracks go to the unplaced list with fresh ids", "[side-list]")
{
    ProjectController c(sample());
    Track t;
    t.title = "new";
    t.duration = Duration::fromSeconds(30);
    const auto added = c.addTrack(t);
    CHECK(added.value == 7);
    CHECK(ids(c.project().unplaced) == V { 6, 7 });
    CHECK(c.undo());
    CHECK(ids(c.project().unplaced) == V { 6 });
}

#include "UiModel.h"

TEST_CASE("clock and pause formats", "[side-list][ui-model]")
{
    CHECK(ui::formatClock(Duration::fromSeconds(0)) == "0:00");
    CHECK(ui::formatClock(Duration::fromSeconds(2592)) == "43:12");
    CHECK(ui::formatClock(Duration::fromSeconds(5400)) == "90:00"); // a C90 counts in minutes
    CHECK(ui::formatClock(Duration::fromSeconds(59.6)) == "1:00");  // rounds to the nearest second
    CHECK(ui::formatPause(Duration::fromSeconds(2)) == "2.0 s");
    CHECK(ui::formatPause(Duration::fromSeconds(3.54)) == "3.5 s");
}

TEST_CASE("pause text accepts what people type and nothing else", "[side-list][ui-model]")
{
    CHECK(*ui::parsePause("3") == Duration::fromSeconds(3));
    CHECK(*ui::parsePause("3.5") == Duration::fromSeconds(3.5));
    CHECK(*ui::parsePause(" 3,5 s ") == Duration::fromSeconds(3.5));
    CHECK(*ui::parsePause("0") == Duration());
    CHECK_FALSE(ui::parsePause("").has_value());
    CHECK_FALSE(ui::parsePause("abc").has_value());
    CHECK_FALSE(ui::parsePause("-2").has_value());
    CHECK_FALSE(ui::parsePause("1.2.3").has_value());
    CHECK_FALSE(ui::parsePause(".").has_value());
    CHECK_FALSE(ui::parsePause("9999").has_value());
}

TEST_CASE("capacity bar: lit segments, free time and overflow", "[side-list][ui-model]")
{
    const auto cap = Duration::fromSeconds(2700);
    const auto r = ui::capacityReading(Duration::fromSeconds(1350), cap, 45);
    CHECK(r.litSegments == 23); // 22.5 rounds up: a bar never looks emptier than the tape is
    CHECK_FALSE(r.over);
    CHECK(r.free == Duration::fromSeconds(1350));

    CHECK(ui::capacityReading(Duration(), cap, 45).litSegments == 0);
    CHECK(ui::capacityReading(Duration::fromMicros(1), cap, 45).litSegments == 1);

    const auto full = ui::capacityReading(cap, cap, 45);
    CHECK(full.litSegments == 45);
    CHECK_FALSE(full.over); // exactly full is not an overflow

    const auto over = ui::capacityReading(Duration::fromMicros(cap.micros() + 1), cap, 45);
    CHECK(over.over);
    CHECK(over.overBy == Duration::fromMicros(1));
    CHECK(over.litSegments == 45);
    CHECK(over.free == Duration());
}

TEST_CASE("drop position: the gap index becomes the final index", "[side-list][ui-model]")
{
    // Dragging row 1 to the gap before row 3 (same list) lands at index 2 once row 1 is out.
    CHECK(ui::dropIndex(true, 1, 3) == 2);
    CHECK(ui::dropIndex(true, 3, 1) == 1); // upwards: unchanged
    CHECK(ui::dropIndex(true, 2, 2) == 2); // gap right before itself
    CHECK(ui::dropIndex(true, 2, 3) == 2); // gap right after itself: same place
    CHECK(ui::dropIndex(false, 1, 3) == 3); // from another list nothing shifts
}

TEST_CASE("transport reading: status, time left and warnings", "[ui-model][transport]")
{
    audio::TransportSnapshot t;
    CHECK(ui::transportReading(t, 48000.0, 0).status == "STOPPED");
    CHECK(ui::transportReading(t, 48000.0, 0).remaining == "--:--");
    CHECK_FALSE(ui::transportReading(t, 48000.0, 0).active);
    CHECK(ui::transportReading(t, 48000.0, 0).warning.empty());

    t.state = audio::EngineState::Playing;
    t.side = audio::SideId::B;
    t.totalSamples = 48000 * 125;
    t.positionSamples = 48000 * 20;
    auto r = ui::transportReading(t, 48000.0, 3);
    CHECK(r.status == "PLAYING SIDE B");
    CHECK(r.remaining == "-1:45");
    CHECK(r.active);

    t.mode = audio::TransportMode::Preview;
    t.previewTransition = 1;
    CHECK(ui::transportReading(t, 48000.0, 3).status == "PREVIEW 2/3");

    t.underruns = 2;
    CHECK(ui::transportReading(t, 48000.0, 3).warning == "UNDERRUNS 2 - RECORDING NOT TRUSTED");
    t.underruns = 0;
    t.readErrors = 1;
    CHECK(ui::transportReading(t, 48000.0, 3).warning == "READ ERRORS - RECORDING NOT TRUSTED");

    t.readErrors = 0;
    t.state = audio::EngineState::Error;
    r = ui::transportReading(t, 48000.0, 3);
    CHECK(r.status == "DEVICE LOST");
    CHECK_FALSE(r.warning.empty());
    CHECK_FALSE(r.active);

    t.state = audio::EngineState::Finished;
    t.positionSamples = t.totalSamples + 10;
    CHECK(ui::transportReading(t, 48000.0, 3).status == "FINISHED");
    CHECK(ui::transportReading(t, 48000.0, 3).remaining == "-0:00");
}

TEST_CASE("level text: one decimal, -inf for silence", "[ui-model][meters]")
{
    CHECK(ui::formatLevel(-3.0103) == "-3.0");
    CHECK(ui::formatLevel(-23.04) == "-23.0");
    CHECK(ui::formatLevel(0.0) == "0.0");
    CHECK(ui::formatLevel(-0.04) == "0.0");
    CHECK(ui::formatLevel(1.26) == "1.3");
    CHECK(ui::formatLevel(-std::numeric_limits<double>::infinity()) == "-inf");
    CHECK(ui::formatLevel(-250.0) == "-inf");
}

TEST_CASE("level LEDs: nothing below the floor, all of them at full scale", "[ui-model][meters]")
{
    CHECK(ui::litSegmentsFor(-std::numeric_limits<double>::infinity(), 40) == 0);
    CHECK(ui::litSegmentsFor(-60.0, 40) == 0);
    CHECK(ui::litSegmentsFor(-59.9, 40) == 1); // a signal never looks like silence
    CHECK(ui::litSegmentsFor(-30.0, 40) == 20);
    CHECK(ui::litSegmentsFor(-0.1, 40) == 40);
    CHECK(ui::litSegmentsFor(0.0, 40) == 40);
    CHECK(ui::litSegmentsFor(3.0, 40) == 40);
}

#include "LevelsModel.h"

TEST_CASE("gain text always shows its sign", "[ui-model][levels]")
{
    CHECK(ui::formatGain(3.5) == "+3.5");
    CHECK(ui::formatGain(-2.0) == "-2.0");
    CHECK(ui::formatGain(0.0) == "0.0");
    CHECK(ui::formatGain(-0.04) == "0.0"); // never "-0.0"
    CHECK(ui::formatGain(12.34) == "+12.3");
}

TEST_CASE("gain typed by the user: signs, comma, unit, range", "[ui-model][levels]")
{
    CHECK(ui::parseGain("3") == 3.0);
    CHECK(ui::parseGain("+3.5") == 3.5);
    CHECK(ui::parseGain("-2") == -2.0);
    CHECK(ui::parseGain("3,5") == 3.5);
    CHECK(ui::parseGain(" 3.5 dB ") == 3.5);
    CHECK(ui::parseGain("-1.5db") == -1.5);
    CHECK(ui::parseGain("0") == 0.0);
    CHECK_FALSE(ui::parseGain("").has_value());
    CHECK_FALSE(ui::parseGain("+").has_value());
    CHECK_FALSE(ui::parseGain("abc").has_value());
    CHECK_FALSE(ui::parseGain("1.2.3").has_value());
    CHECK_FALSE(ui::parseGain("25").has_value());   // above +24
    CHECK_FALSE(ui::parseGain("-24.5").has_value()); // below -24
    CHECK(ui::parseGain("24") == 24.0);
    CHECK(ui::parseGain("-24") == -24.0);
}

TEST_CASE("levels rows: labels, readings, gain, link and proposal", "[ui-model][levels]")
{
    CassetteProject p;
    const auto add = [&](std::vector<Track>& list, const char* title, double gain, bool linked) {
        Track t;
        t.id = p.allocateTrackId();
        t.title = title;
        t.gainDb = gain;
        t.trimLinked = linked;
        list.push_back(t);
    };
    add(p.sideA.tracks, "one", 2.0, true);
    add(p.sideA.tracks, "two", 0.0, false);
    add(p.sideB.tracks, "three", 0.0, true);
    add(p.unplaced, "four", 0.0, true);

    std::map<std::uint64_t, TrackMeasurement> measured;
    TrackMeasurement m;
    m.id = TrackId{1};
    m.samplePeakDb = -3.04;
    m.rmsDb = -18.0;
    m.lufs = -14.0;
    measured[1] = m;
    TrackMeasurement bad;
    bad.id = TrackId{2};
    bad.valid = false;
    measured[2] = bad;

    TrimProposal proposal;
    TrackProposal tp;
    tp.id = TrackId{1};
    tp.gainDb = -2.0;
    tp.limited = true;
    tp.note = "limited";
    proposal.tracks.push_back(tp);

    const auto rows = ui::levelRows(p, measured, proposal);
    REQUIRE(rows.size() == 4);
    CHECK(rows[0].label == "A1");
    CHECK(rows[1].label == "A2");
    CHECK(rows[2].label == "B1");
    CHECK(rows[3].label == "U1");
    CHECK(rows[0].peak == "-3.0");
    CHECK(rows[0].lufs == "-14.0");
    CHECK(rows[0].gain == "+2.0");
    CHECK(rows[0].proposed == "-2.0");
    CHECK(rows[0].note == "limited");
    CHECK(rows[0].measured);
    CHECK_FALSE(rows[1].linked);
    CHECK(rows[1].peak == "--");
    CHECK(rows[1].note == "could not be read to its end");
    CHECK_FALSE(rows[2].measured);
    CHECK(rows[2].proposed.empty());

    const auto in = ui::trimInputs(p, measured);
    CHECK(in.size() == 2); // only tracks that have a measurement entry
    const auto changes = ui::changesFrom(proposal, p);
    REQUIRE(changes.size() == 1); // no linked group in this proposal: only the listed track
    CHECK(changes[0].gainDb == -2.0);

    proposal.hasLinkedGroup = true;
    proposal.linkedGainDb = -2.0;
    const auto withGroup = ui::changesFrom(proposal, p);
    REQUIRE(withGroup.size() == 3); // plus the unmeasured linked tracks 3 and 4; track 2 is detached and left alone
    CHECK(withGroup[1].id.value == 3);
    CHECK(withGroup[1].gainDb == -2.0);
    CHECK(withGroup[2].id.value == 4);
}
