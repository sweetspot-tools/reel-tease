#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <set>
#include <vector>

#include "Arrangement.h"
#include "CassetteProject.h"

using namespace reeltease;

namespace
{
struct Spec
{
    double seconds;
    double pause = 0.0;
};

std::vector<Track> makeTracks(const std::vector<Spec>& specs)
{
    CassetteProject ids;
    std::vector<Track> tracks;
    for (const auto& s : specs)
    {
        Track t;
        t.id = ids.allocateTrackId();
        t.path = "t" + std::to_string(t.id.value) + ".wav";
        t.duration = Duration::fromSeconds(s.seconds);
        t.transition.pause = Duration::fromSeconds(s.pause);
        tracks.push_back(t);
    }
    return tracks;
}

SideLayout layout(double capacity, double pre = 0.0, double post = 0.0)
{
    return { Duration::fromSeconds(capacity), Duration::fromSeconds(pre), Duration::fromSeconds(post) };
}

ArrangementRequest request(std::vector<Track> tracks, Strategy strategy, SideLayout a, SideLayout b)
{
    ArrangementRequest r;
    r.tracks = std::move(tracks);
    r.strategy = strategy;
    r.sideA = a;
    r.sideB = b;
    return r;
}

std::vector<std::uint64_t> values(const std::vector<TrackId>& ids)
{
    std::vector<std::uint64_t> v;
    for (auto id : ids)
        v.push_back(id.value);
    return v;
}

// Every input id appears exactly once in side A, side B or overflow; `tooLong` is a subset of overflow.
void checkPartition(const ArrangementRequest& r, const ArrangementCandidate& c)
{
    std::multiset<std::uint64_t> seen;
    for (const auto* list : { &c.sideA, &c.sideB, &c.overflow })
        for (auto id : *list)
            seen.insert(id.value);
    REQUIRE(seen.size() == r.tracks.size());
    for (const auto& t : r.tracks)
        CHECK(seen.count(t.id.value) == 1);
    for (auto id : c.tooLong)
        CHECK(std::count(c.overflow.begin(), c.overflow.end(), id) == 1);
}

// No side that is not flagged exceeds its capacity.
void checkFits(const ArrangementRequest& r, const ArrangementCandidate& c)
{
    CHECK(c.usedA <= r.sideA.capacity);
    CHECK(c.usedB <= r.sideB.capacity);
}
} // namespace

TEST_CASE("preserve order: picks the best side change and never reorders", "[arrangement]")
{
    const auto tracks = makeTracks({ { 40 }, { 30 }, { 25 }, { 30 }, { 35 } });
    const auto r = request(tracks, Strategy::PreserveOrder, layout(100), layout(100));
    const auto result = arrange(r);
    REQUIRE(result.size() >= 2);

    // Splits after track 2 (70 | 90) and after track 3 (95 | 65): the first is more even.
    CHECK(values(result[0].sideA) == std::vector<std::uint64_t> { 1, 2 });
    CHECK(values(result[0].sideB) == std::vector<std::uint64_t> { 3, 4, 5 });
    CHECK(values(result[1].sideA) == std::vector<std::uint64_t> { 1, 2, 3 });

    for (const auto& c : result)
    {
        std::vector<std::uint64_t> all = values(c.sideA);
        for (auto id : c.sideB)
            all.push_back(id.value);
        CHECK(std::is_sorted(all.begin(), all.end()));
        CHECK(c.score.moves == 0);
        CHECK(c.overflow.empty());
        checkPartition(r, c);
    }
}

TEST_CASE("balanced: evens out the two sides", "[arrangement]")
{
    const auto r = request(makeTracks({ { 60 }, { 50 }, { 30 }, { 20 }, { 20 } }), Strategy::Balanced, layout(100),
                           layout(100));
    const auto result = arrange(r);
    REQUIRE_FALSE(result.empty());
    CHECK(result[0].usedA == result[0].usedB);
    CHECK(result[0].score.sideDifference == Duration());
    checkPartition(r, result[0]);
    checkFits(r, result[0]);
}

TEST_CASE("fill A first: side A is filled as much as possible", "[arrangement]")
{
    const auto r = request(makeTracks({ { 45 }, { 35 }, { 30 }, { 25 }, { 25 } }), Strategy::FillSideAFirst,
                           layout(100), layout(100));
    const auto result = arrange(r);
    REQUIRE_FALSE(result.empty());
    CHECK(result[0].score.residualA == Duration());
    CHECK(result[0].overflow.empty());
    checkPartition(r, result[0]);
}

TEST_CASE("greedy longest-first is not optimal and the engine does better", "[arrangement]")
{
    // Greedy takes 60, then nothing else fits side A (50 + 60 > 100). The optimum is 50 + 50.
    const auto r =
        request(makeTracks({ { 60 }, { 50 }, { 50 } }), Strategy::FillSideAFirst, layout(100), layout(100));
    const auto result = arrange(r);
    REQUIRE_FALSE(result.empty());
    CHECK(result[0].usedA == Duration::fromSeconds(100));
    CHECK(values(result[0].sideB) == std::vector<std::uint64_t> { 1 });
}

TEST_CASE("free order finds a fit that preserving the order cannot", "[arrangement]")
{
    const auto tracks = makeTracks({ { 60 }, { 50 }, { 50 }, { 40 } });

    const auto kept = arrange(request(tracks, Strategy::PreserveOrder, layout(100), layout(100)));
    REQUIRE_FALSE(kept.empty());
    CHECK_FALSE(kept[0].overflow.empty());

    const auto free = arrange(request(tracks, Strategy::FreeOrder, layout(100), layout(100)));
    REQUIRE_FALSE(free.empty());
    CHECK(free[0].overflow.empty());
    CHECK(free[0].score.residualA == Duration());
    CHECK(free[0].score.residualB == Duration());
    CHECK(free[0].score.moves > 0); // and it says so
}

TEST_CASE("a track longer than one side is reported, never dropped silently", "[arrangement]")
{
    const auto tracks = makeTracks({ { 40 }, { 150 }, { 30 } });
    for (auto strategy : { Strategy::PreserveOrder, Strategy::Balanced, Strategy::FillSideAFirst, Strategy::FreeOrder })
    {
        const auto r = request(tracks, strategy, layout(100), layout(100));
        const auto result = arrange(r);
        REQUIRE_FALSE(result.empty());
        CHECK(values(result[0].tooLong) == std::vector<std::uint64_t> { 2 });
        CHECK(values(result[0].overflow) == std::vector<std::uint64_t> { 2 });
        CHECK(result[0].sideA.size() + result[0].sideB.size() == 2);
        checkPartition(r, result[0]);
    }
}

TEST_CASE("pre-roll and post-roll count against a track's own fit", "[arrangement]")
{
    // 95 s of music fits a 100 s side alone, but not with 5 s pre-roll and 3 s post-roll.
    const auto r = request(makeTracks({ { 95 } }), Strategy::FreeOrder, layout(100, 5, 3), layout(100, 5, 3));
    const auto result = arrange(r);
    REQUIRE_FALSE(result.empty());
    CHECK(values(result[0].tooLong) == std::vector<std::uint64_t> { 1 });
}

TEST_CASE("the last track's pause is not counted when fitting", "[arrangement]")
{
    // 50 + 50 (pause) + 50 = 150: the second pause is not played.
    const auto r = request(makeTracks({ { 50, 50 }, { 50, 50 } }), Strategy::PreserveOrder, layout(150), layout(10));
    const auto result = arrange(r);
    REQUIRE_FALSE(result.empty());
    CHECK(result[0].overflow.empty());
    CHECK(result[0].sideA.size() == 2);
}

TEST_CASE("results are deterministic and ranked best first", "[arrangement]")
{
    const auto r = request(makeTracks({ { 40 }, { 35 }, { 30 }, { 25 }, { 20 }, { 15 } }), Strategy::FreeOrder,
                           layout(100), layout(100));
    const auto first = arrange(r);
    const auto second = arrange(r);
    REQUIRE(first.size() == second.size());
    for (size_t i = 0; i < first.size(); ++i)
    {
        CHECK(values(first[i].sideA) == values(second[i].sideA));
        CHECK(values(first[i].sideB) == values(second[i].sideB));
    }
    for (size_t i = 1; i < first.size(); ++i)
        CHECK(first[i - 1].score.overflowCount <= first[i].score.overflowCount);
}

TEST_CASE("property: every id appears exactly once and no side exceeds capacity", "[arrangement][property]")
{
    std::uint32_t state = 12345;
    const auto next = [&state](std::uint32_t modulo) {
        state = state * 1664525u + 1013904223u;
        return (state >> 8) % modulo;
    };
    for (int round = 0; round < 40; ++round)
    {
        std::vector<Spec> specs;
        const auto n = 1 + next(9);
        for (std::uint32_t i = 0; i < n; ++i)
            specs.push_back({ double(20 + next(80)) + next(4) * 0.25, double(next(6)) });
        const auto a = layout(150 + next(100), next(4), next(4));
        const auto b = layout(100 + next(150), next(4), next(4));
        for (auto strategy :
             { Strategy::PreserveOrder, Strategy::Balanced, Strategy::FillSideAFirst, Strategy::FreeOrder })
        {
            const auto r = request(makeTracks(specs), strategy, a, b);
            const auto result = arrange(r);
            REQUIRE_FALSE(result.empty());
            for (const auto& c : result)
            {
                checkPartition(r, c);
                checkFits(r, c);
            }
        }
    }
}

TEST_CASE("large playlists use the bounded search and say so", "[arrangement]")
{
    std::vector<Spec> specs;
    for (int i = 0; i < 40; ++i)
        specs.push_back({ 150.0 + (i * 7) % 90, 2.0 });
    auto r = request(makeTracks(specs), Strategy::Balanced, layout(2700), layout(2700));
    r.nodeLimit = 20000;
    const auto result = arrange(r);
    REQUIRE_FALSE(result.empty());
    CHECK_FALSE(result[0].exhaustive);
    checkPartition(r, result[0]);
    checkFits(r, result[0]);

    // A small playlist is searched exhaustively.
    const auto small = request(makeTracks({ { 40 }, { 30 }, { 20 } }), Strategy::FreeOrder, layout(100), layout(100));
    CHECK(arrange(small)[0].exhaustive);
}

TEST_CASE("duplicate ids in a request are rejected", "[arrangement]")
{
    auto tracks = makeTracks({ { 10 }, { 20 } });
    tracks[1].id = tracks[0].id;
    CHECK_THROWS_AS(arrange(request(tracks, Strategy::FreeOrder, layout(100), layout(100))), std::invalid_argument);
}

TEST_CASE("a candidate applies back to a project without losing tracks", "[arrangement]")
{
    CassetteProject project;
    for (auto& t : makeTracks({ { 40 }, { 40 }, { 40 } }))
    {
        project.reserve(t.id);
        project.unplaced.push_back(t);
    }
    project.sideA.capacity = Duration::fromSeconds(100);
    project.sideB.capacity = Duration::fromSeconds(100);
    const auto candidates = arrange(requestFromProject(project, Strategy::PreserveOrder));
    REQUIRE_FALSE(candidates.empty());
    const auto applied = applyCandidate(project, candidates[0]);
    CHECK_NOTHROW(applied.validate());
    CHECK(applied.sideA.tracks.size() + applied.sideB.tracks.size() + applied.unplaced.size() == 3);
    CHECK(fits(applied.sideA));
    CHECK(fits(applied.sideB));
}

TEST_CASE("twenty tracks on a C90 are searched exhaustively within the default limit", "[arrangement]")
{
    std::vector<Spec> specs;
    for (int i = 0; i < 20; ++i)
        specs.push_back({ 190.0 + (i * 37) % 110, 3.0 });
    for (auto strategy : { Strategy::Balanced, Strategy::FillSideAFirst, Strategy::FreeOrder, Strategy::PreserveOrder })
    {
        const auto r = request(makeTracks(specs), strategy, layout(2700, 5, 3), layout(2700, 5, 3));
        const auto result = arrange(r);
        REQUIRE_FALSE(result.empty());
        CHECK(result[0].exhaustive);
        checkPartition(r, result[0]);
        checkFits(r, result[0]);
    }
}
