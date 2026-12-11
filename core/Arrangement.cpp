#include "Arrangement.h"

#include <algorithm>
#include <set>
#include <stdexcept>

#include "ArrangementStrategies.h"

namespace reeltease
{
namespace
{
std::string clock(std::int64_t micros)
{
    const auto total = (micros + 500000) / 1000000;
    const auto seconds = total % 60;
    return std::to_string(total / 60) + ":" + (seconds < 10 ? "0" : "") + std::to_string(seconds);
}

const char* strategySentence(Strategy s)
{
    switch (s)
    {
        case Strategy::PreserveOrder: return "Keeps your order, with the side change that wastes the least tape.";
        case Strategy::Balanced: return "Makes the two sides as even as possible.";
        case Strategy::FillSideAFirst: return "Fills side A as much as possible.";
        case Strategy::FreeOrder: return "Reorders freely to leave the least tape unused.";
    }
    return "";
}

std::string explain(Strategy strategy, const ArrangementCandidate& c, const ArrangementRequest& r)
{
    std::string text = strategySentence(strategy);
    text += " Side A " + clock(c.usedA.micros()) + " of " + clock(r.sideA.capacity.micros()) + ", side B " +
            clock(c.usedB.micros()) + " of " + clock(r.sideB.capacity.micros()) + ".";
    if (c.score.moves > 0)
        text += " Changes the order of " + std::to_string(c.score.moves) + " track pair" +
                (c.score.moves == 1 ? "" : "s") + ".";
    if (!c.overflow.empty())
        text += " " + std::to_string(c.overflow.size()) + " track" + (c.overflow.size() == 1 ? "" : "s") +
                " left out" + (c.tooLong.empty() ? "." : " (" + std::to_string(c.tooLong.size()) + " longer than a side).");
    return text;
}

detail::SideBase base(const SideLayout& layout)
{
    return { layout.capacity.micros(), layout.preRoll.micros() + layout.postRoll.micros() };
}
} // namespace

std::vector<ArrangementCandidate> arrange(const ArrangementRequest& request)
{
    std::set<std::uint64_t> ids;
    for (const auto& t : request.tracks)
        if (!ids.insert(t.id.value).second)
            throw std::invalid_argument("duplicate track id in arrangement request");

    detail::Problem problem;
    problem.a = base(request.sideA);
    problem.b = base(request.sideB);
    problem.strategy = request.strategy;
    problem.keep = std::max<std::size_t>(1, request.maxCandidates);
    problem.nodeLimit = request.nodeLimit;

    // A track that does not fit even an empty side can never be placed: report it instead of searching around it.
    std::vector<std::size_t> placeable; // indices into request.tracks
    std::vector<bool> tooLong(request.tracks.size(), false);
    for (std::size_t i = 0; i < request.tracks.size(); ++i)
    {
        const auto d = request.tracks[i].duration.micros();
        if (problem.a.rolls + d <= problem.a.capacity || problem.b.rolls + d <= problem.b.capacity)
        {
            placeable.push_back(i);
            problem.duration.push_back(d);
            problem.pause.push_back(request.tracks[i].transition.pause.micros());
        }
        else
            tooLong[i] = true;
    }

    const auto outcome = request.strategy == Strategy::PreserveOrder ? detail::searchPreserveOrder(problem)
                                                                      : detail::searchAssignments(problem);

    std::vector<ArrangementCandidate> result;
    for (const auto& raw : outcome.ranked)
    {
        if (raw.leftOut != outcome.ranked.front().leftOut)
            break; // only proposals that place the most tracks
        ArrangementCandidate c;
        std::int64_t leftOutMicros = 0;
        std::vector<std::uint8_t> where(request.tracks.size(), detail::kLeftOut);
        for (std::size_t k = 0; k < placeable.size(); ++k)
            where[placeable[k]] = raw.where[k];
        for (std::size_t i = 0; i < request.tracks.size(); ++i)
        {
            const auto id = request.tracks[i].id;
            if (where[i] == detail::kSideA)
                c.sideA.push_back(id);
            else if (where[i] == detail::kSideB)
                c.sideB.push_back(id);
            else
            {
                c.overflow.push_back(id);
                leftOutMicros += request.tracks[i].duration.micros();
                if (tooLong[i])
                    c.tooLong.push_back(id);
            }
        }
        c.usedA = Duration::fromMicros(raw.usedA);
        c.usedB = Duration::fromMicros(raw.usedB);
        c.exhaustive = outcome.exhaustive;
        c.score.overflowCount = c.overflow.size();
        c.score.overflowDuration = Duration::fromMicros(leftOutMicros);
        c.score.residualA = Duration::fromMicros(std::max<std::int64_t>(0, problem.a.capacity - raw.usedA));
        c.score.residualB = Duration::fromMicros(std::max<std::int64_t>(0, problem.b.capacity - raw.usedB));
        c.score.sideDifference = Duration::fromMicros(raw.usedA > raw.usedB ? raw.usedA - raw.usedB : raw.usedB - raw.usedA);
        c.score.moves = raw.moves;
        c.explanation = explain(request.strategy, c, request);
        result.push_back(std::move(c));
    }
    return result;
}

ArrangementRequest requestFromProject(const CassetteProject& project, Strategy strategy)
{
    ArrangementRequest r;
    for (const auto* list : { &project.sideA.tracks, &project.sideB.tracks, &project.unplaced })
        r.tracks.insert(r.tracks.end(), list->begin(), list->end());
    r.sideA = { project.sideA.capacity, project.sideA.preRoll, project.sideA.postRoll };
    r.sideB = { project.sideB.capacity, project.sideB.preRoll, project.sideB.postRoll };
    r.strategy = strategy;
    return r;
}

CassetteProject applyCandidate(const CassetteProject& project, const ArrangementCandidate& candidate)
{
    const auto request = requestFromProject(project, Strategy::PreserveOrder);
    const auto find = [&](TrackId id) -> const Track& {
        for (const auto& t : request.tracks)
            if (t.id == id)
                return t;
        throw std::invalid_argument("candidate refers to a track that is not in the project");
    };
    CassetteProject out = project;
    out.sideA.tracks.clear();
    out.sideB.tracks.clear();
    out.unplaced.clear();
    for (auto id : candidate.sideA)
        out.sideA.tracks.push_back(find(id));
    for (auto id : candidate.sideB)
        out.sideB.tracks.push_back(find(id));
    for (auto id : candidate.overflow)
        out.unplaced.push_back(find(id));
    return out;
}
} // namespace reeltease
