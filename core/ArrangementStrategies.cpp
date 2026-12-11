#include "ArrangementStrategies.h"

#include <algorithm>
#include <limits>

namespace reeltease::detail
{
namespace
{
std::int64_t residual(const SideBase& side, std::int64_t used)
{
    return side.capacity - used;
}

bool better(const Raw& x, const Raw& y, const Problem& p)
{
    const auto kx = rankKey(x, p);
    const auto ky = rankKey(y, p);
    if (kx != ky)
        return kx < ky;
    return x.where < y.where;
}

// Keeps the `keep` best arrangements seen so far.
class TopK
{
public:
    explicit TopK(const Problem& p) : problem(p) {}

    // Fewest tracks left out among the arrangements worth keeping; a branch that already leaves out more is useless.
    std::size_t leftOutLimit() const
    {
        return items.size() < problem.keep ? std::numeric_limits<std::size_t>::max() : items.back().leftOut;
    }

    void offer(Raw&& raw)
    {
        const auto at = std::lower_bound(items.begin(), items.end(), raw,
                                         [this](const Raw& a, const Raw& b) { return better(a, b, problem); });
        if (items.size() >= problem.keep && at == items.end())
            return;
        items.insert(at, std::move(raw));
        if (items.size() > problem.keep)
            items.pop_back();
    }

    std::vector<Raw> take() { return std::move(items); }

private:
    const Problem& problem;
    std::vector<Raw> items;
};

// Depth-first assignment of the tracks, in order, to A, then B, then "left out". Tracks keep their relative order inside
// a side, so an arrangement is fully described by who goes where.
class Search
{
public:
    explicit Search(const Problem& p) : problem(p), top(p), where(p.duration.size(), kLeftOut) {}

    Outcome run()
    {
        descend(0, State {}, State {}, 0, 0);
        return { top.take(), !aborted };
    }

private:
    struct State
    {
        std::int64_t content = 0; // tracks and the pauses between them
        std::int64_t lastPause = 0;
        std::size_t count = 0;
        std::int64_t used(const SideBase& s) const { return s.rolls + content; }
    };

    static State appended(State s, std::int64_t duration, std::int64_t pause)
    {
        s.content += (s.count ? s.lastPause : 0) + duration;
        s.lastPause = pause;
        ++s.count;
        return s;
    }

    void descend(std::size_t i, const State& a, const State& b, std::size_t leftOut, std::size_t moves)
    {
        if (aborted || leftOut > top.leftOutLimit())
            return;
        if (++nodes > problem.nodeLimit)
        {
            aborted = true;
            return;
        }
        if (i == problem.duration.size())
        {
            Raw raw;
            raw.where = where;
            raw.usedA = a.used(problem.a);
            raw.usedB = b.used(problem.b);
            raw.leftOut = leftOut;
            raw.moves = moves;
            top.offer(std::move(raw));
            return;
        }
        const auto d = problem.duration[i];
        const auto p = problem.pause[i];

        const auto na = appended(a, d, p);
        if (na.used(problem.a) <= problem.a.capacity)
        {
            where[i] = kSideA;
            // Everything already on B comes earlier in the request but later in the result (A, then B).
            descend(i + 1, na, b, leftOut, moves + b.count);
        }
        const auto nb = appended(b, d, p);
        if (nb.used(problem.b) <= problem.b.capacity)
        {
            where[i] = kSideB;
            descend(i + 1, a, nb, leftOut, moves);
        }
        where[i] = kLeftOut;
        descend(i + 1, a, b, leftOut + 1, moves);
    }

    const Problem& problem;
    TopK top;
    std::vector<std::uint8_t> where;
    std::size_t nodes = 0;
    bool aborted = false;
};
} // namespace

std::array<std::int64_t, 4> rankKey(const Raw& r, const Problem& p)
{
    const auto left = static_cast<std::int64_t>(r.leftOut);
    const auto resA = residual(p.a, r.usedA);
    const auto resB = residual(p.b, r.usedB);
    const auto total = resA + resB;
    const auto diff = r.usedA > r.usedB ? r.usedA - r.usedB : r.usedB - r.usedA;
    const auto moves = static_cast<std::int64_t>(r.moves);
    switch (p.strategy)
    {
        case Strategy::PreserveOrder:
            return { left, total, diff, 0 };
        case Strategy::Balanced:
            return { left, diff, total, moves };
        case Strategy::FillSideAFirst:
            return { left, resA, total, moves };
        case Strategy::FreeOrder:
            return { left, total, moves, diff };
    }
    return { left, total, diff, moves };
}

Outcome searchPreserveOrder(const Problem& p)
{
    // Side A takes a prefix, side B the next stretch, whatever is left is left out. Nothing is reordered or skipped.
    const auto n = p.duration.size();
    std::vector<std::int64_t> sumDuration(n + 1, 0), sumPause(n + 1, 0);
    for (std::size_t i = 0; i < n; ++i)
    {
        sumDuration[i + 1] = sumDuration[i] + p.duration[i];
        sumPause[i + 1] = sumPause[i] + p.pause[i];
    }
    // Tracks i..j-1 on one side: durations plus the pauses between them (not the last one's).
    const auto content = [&](std::size_t i, std::size_t j) -> std::int64_t {
        if (j <= i)
            return 0;
        return sumDuration[j] - sumDuration[i] + sumPause[j - 1] - sumPause[i];
    };

    TopK top(p);
    for (std::size_t k = 0; k <= n; ++k)
    {
        const auto usedA = p.a.rolls + content(0, k);
        if (usedA > p.a.capacity)
            break; // longer prefixes only get longer
        for (std::size_t m = k; m <= n; ++m)
        {
            const auto usedB = p.b.rolls + content(k, m);
            if (usedB > p.b.capacity)
                break;
            Raw raw;
            raw.where.assign(n, kLeftOut);
            std::fill(raw.where.begin(), raw.where.begin() + static_cast<std::ptrdiff_t>(k), kSideA);
            std::fill(raw.where.begin() + static_cast<std::ptrdiff_t>(k),
                      raw.where.begin() + static_cast<std::ptrdiff_t>(m), kSideB);
            raw.usedA = usedA;
            raw.usedB = usedB;
            raw.leftOut = n - m;
            top.offer(std::move(raw));
        }
    }
    return { top.take(), true };
}

Outcome searchAssignments(const Problem& p)
{
    return Search(p).run();
}
} // namespace reeltease::detail
