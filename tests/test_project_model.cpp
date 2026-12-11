#include <catch2/catch_test_macros.hpp>

#include <stdexcept>

#include "CassetteProject.h"
#include "Duration.h"
#include "TapeSide.h"
#include "Track.h"

using namespace reeltease;

namespace
{
Track makeTrack(CassetteProject& project, const char* path, double seconds, double pauseAfter = 2.0)
{
    Track t;
    t.id = project.allocateTrackId();
    t.path = path;
    t.duration = Duration::fromSeconds(seconds);
    t.transition.pause = Duration::fromSeconds(pauseAfter);
    return t;
}
} // namespace

TEST_CASE("duration keeps fractional seconds as exact microseconds", "[project-model]")
{
    CHECK(Duration::fromSeconds(0.1).micros() == 100000);
    CHECK(Duration::fromSeconds(207.25).micros() == 207250000);
    CHECK(Duration::fromSeconds(0.3) == Duration::fromSeconds(0.1) + Duration::fromSeconds(0.2));
    CHECK(Duration::fromMicros(1) < Duration::fromMicros(2));
}

TEST_CASE("duration rejects negative and non-finite values", "[project-model]")
{
    CHECK_THROWS_AS(Duration::fromMicros(-1), std::invalid_argument);
    CHECK_THROWS_AS(Duration::fromSeconds(-0.5), std::invalid_argument);
    CHECK_THROWS_AS(Duration::fromSeconds(std::numeric_limits<double>::quiet_NaN()), std::invalid_argument);
    CHECK_THROWS_AS(Duration::fromSeconds(std::numeric_limits<double>::infinity()), std::invalid_argument);
}

TEST_CASE("same file name in different folders keeps distinct stable ids", "[project-model]")
{
    CassetteProject project;
    const auto a = makeTrack(project, "/music/a/intro.flac", 60);
    const auto b = makeTrack(project, "/music/b/intro.flac", 60);
    CHECK(a.id != b.id);
    CHECK(a.path != b.path);
    // Ids come from the project, not from the file: they never repeat.
    CHECK(project.allocateTrackId() != a.id);
    CHECK(project.allocateTrackId() != b.id);
}

TEST_CASE("side duration counts pre-roll, pauses between tracks and post-roll", "[project-model]")
{
    CassetteProject project;
    TapeSide side;
    side.preRoll = Duration::fromSeconds(5);
    side.postRoll = Duration::fromSeconds(3);
    side.tracks = { makeTrack(project, "a.wav", 100, 2), makeTrack(project, "b.wav", 200, 4) };
    // 5 + 100 + 2 + 200 + 3: the last track's pause is not played.
    CHECK(sideDuration(side) == Duration::fromSeconds(310));
}

TEST_CASE("the final track's pause is kept but not counted", "[project-model]")
{
    CassetteProject project;
    TapeSide side;
    side.tracks = { makeTrack(project, "a.wav", 100, 2), makeTrack(project, "b.wav", 200, 9) };
    CHECK(sideDuration(side) == Duration::fromSeconds(302));
    CHECK(side.tracks.back().transition.pause == Duration::fromSeconds(9));

    // Once a track follows it, the pause is counted again.
    side.tracks.push_back(makeTrack(project, "c.wav", 50, 1));
    CHECK(sideDuration(side) == Duration::fromSeconds(361));
}

TEST_CASE("empty side lasts pre-roll plus post-roll only", "[project-model]")
{
    TapeSide side;
    side.preRoll = Duration::fromSeconds(5);
    side.postRoll = Duration::fromSeconds(3);
    CHECK(sideDuration(side) == Duration::fromSeconds(8));
}

TEST_CASE("fit is exact at the microsecond boundary", "[project-model]")
{
    CassetteProject project;
    TapeSide side;
    side.capacity = Duration::fromSeconds(1800);
    side.tracks = { makeTrack(project, "a.wav", 1799.5, 0) };
    side.postRoll = Duration::fromSeconds(0.5);
    CHECK(sideDuration(side) == side.capacity);
    CHECK(fits(side));

    side.postRoll = Duration::fromMicros(500001);
    CHECK_FALSE(fits(side));
}

TEST_CASE("project rejects duplicate track ids across sides and unplaced", "[project-model]")
{
    CassetteProject project;
    const auto a = makeTrack(project, "a.wav", 10);
    project.sideA.tracks.push_back(a);
    CHECK_NOTHROW(project.validate());

    project.sideB.tracks.push_back(a);
    CHECK_THROWS_AS(project.validate(), std::invalid_argument);

    project.sideB.tracks.clear();
    project.unplaced.push_back(a);
    CHECK_THROWS_AS(project.validate(), std::invalid_argument);
}

TEST_CASE("project finds a track wherever it is", "[project-model]")
{
    CassetteProject project;
    const auto a = makeTrack(project, "a.wav", 10);
    const auto b = makeTrack(project, "b.wav", 10);
    project.sideA.tracks.push_back(a);
    project.unplaced.push_back(b);
    REQUIRE(project.findTrack(a.id) != nullptr);
    REQUIRE(project.findTrack(b.id) != nullptr);
    CHECK(project.findTrack(b.id)->path == "b.wav");
    CHECK(project.findTrack(TrackId { 999 }) == nullptr);
}
