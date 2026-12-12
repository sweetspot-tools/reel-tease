#include "TrimModel.h"

#include <algorithm>
#include <cmath>

namespace reeltease
{
namespace
{
template <typename Fn>
void forEachTrack(CassetteProject& p, Fn&& fn)
{
    for (auto* list : {&p.sideA.tracks, &p.sideB.tracks, &p.unplaced})
        for (auto& t : *list)
            fn(t);
}

Track* find(CassetteProject& p, TrackId id)
{
    Track* found = nullptr;
    forEachTrack(p, [&](Track& t) {
        if (t.id == id)
            found = &t;
    });
    return found;
}

bool same(double a, double b) { return !(a < b) && !(a > b); }
} // namespace

bool setTrackGain(CassetteProject& project, TrackId id, double gainDb)
{
    if (!std::isfinite(gainDb))
        return false;
    const double gain = std::clamp(gainDb, kMinGainDb, kMaxGainDb);
    auto* target = find(project, id);
    if (!target)
        return false;

    bool changed = false;
    const auto set = [&](Track& t) {
        if (!same(t.gainDb, gain))
        {
            t.gainDb = gain;
            changed = true;
        }
    };
    if (target->trimLinked)
        forEachTrack(project, [&](Track& t) {
            if (t.trimLinked)
                set(t);
        });
    else
        set(*target);
    return changed;
}

bool detachTrack(CassetteProject& project, TrackId id)
{
    auto* t = find(project, id);
    if (!t || !t->trimLinked)
        return false;
    t->trimLinked = false; // keeps its current gain
    return true;
}

bool attachTrack(CassetteProject& project, TrackId id)
{
    auto* t = find(project, id);
    if (!t || t->trimLinked)
        return false;
    const auto group = linkedGainDb(project);
    t->trimLinked = true;
    if (group)
        t->gainDb = *group;
    return true;
}

bool applyTrimChanges(CassetteProject& project, const std::vector<TrimChange>& changes)
{
    bool changed = false;
    for (const auto& c : changes)
    {
        auto* t = find(project, c.id);
        if (!t || !std::isfinite(c.gainDb))
            continue;
        const double gain = std::clamp(c.gainDb, kMinGainDb, kMaxGainDb);
        if (!same(t->gainDb, gain) || t->trimLinked != c.linked)
        {
            t->gainDb = gain;
            t->trimLinked = c.linked;
            changed = true;
        }
    }
    return changed;
}

std::optional<double> linkedGainDb(const CassetteProject& project)
{
    for (const auto* list : {&project.sideA.tracks, &project.sideB.tracks, &project.unplaced})
        for (const auto& t : *list)
            if (t.trimLinked)
                return t.gainDb;
    return std::nullopt;
}
} // namespace reeltease
