#include "ProjectController.h"

#include <algorithm>
#include <cmath>

namespace reeltease
{
namespace
{
constexpr std::size_t kMaxHistory = 200;

std::vector<Track>& listOf(CassetteProject& p, ListId list)
{
    switch (list)
    {
        case ListId::SideA: return p.sideA.tracks;
        case ListId::SideB: return p.sideB.tracks;
        case ListId::Unplaced: return p.unplaced;
    }
    return p.unplaced;
}

const std::vector<Track>& listOf(const CassetteProject& p, ListId list)
{
    return listOf(const_cast<CassetteProject&>(p), list);
}

bool sameArrangement(const CassetteProject& a, const CassetteProject& b)
{
    for (auto list : { ListId::SideA, ListId::SideB, ListId::Unplaced })
    {
        const auto& x = listOf(a, list);
        const auto& y = listOf(b, list);
        if (x.size() != y.size())
            return false;
        for (std::size_t i = 0; i < x.size(); ++i)
            if (x[i].id != y[i].id)
                return false;
    }
    return true;
}
} // namespace

ProjectController::ProjectController(CassetteProject project) : current(std::move(project)) {}

std::optional<Destination> ProjectController::locate(TrackId id) const
{
    for (auto list : { ListId::SideA, ListId::SideB, ListId::Unplaced })
    {
        const auto& tracks = listOf(current, list);
        for (std::size_t i = 0; i < tracks.size(); ++i)
            if (tracks[i].id == id)
                return Destination { list, i };
    }
    return std::nullopt;
}

bool ProjectController::moveTrack(TrackId id, Destination to)
{
    const auto from = locate(id);
    if (!from)
        return false;
    auto next = current;
    auto& source = listOf(next, from->list);
    const Track moved = source[from->index];
    source.erase(source.begin() + static_cast<std::ptrdiff_t>(from->index));
    auto& target = listOf(next, to.list);
    const auto index = std::min(to.index, target.size());
    if (to.list == from->list && index == from->index)
        return false;
    target.insert(target.begin() + static_cast<std::ptrdiff_t>(index), moved);
    commit(std::move(next));
    return true;
}

bool ProjectController::setTrackGain(TrackId id, double gainDb)
{
    auto next = current;
    if (!reeltease::setTrackGain(next, id, gainDb))
        return false;
    commit(std::move(next));
    return true;
}

bool ProjectController::detachTrim(TrackId id)
{
    auto next = current;
    if (!detachTrack(next, id))
        return false;
    commit(std::move(next));
    return true;
}

bool ProjectController::attachTrim(TrackId id)
{
    auto next = current;
    if (!attachTrack(next, id))
        return false;
    commit(std::move(next));
    return true;
}

bool ProjectController::applyTrim(const std::vector<TrimChange>& changes)
{
    auto next = current;
    if (!applyTrimChanges(next, changes))
        return false;
    commit(std::move(next));
    return true;
}

bool ProjectController::applyPreparation(const std::vector<PreparationChange>& changes)
{
    auto next = current;
    bool any = false;
    for (const auto& c : changes)
    {
        if (c.settings && !c.settings->valid())
            return false; // nothing is applied when any of it is invalid
        for (auto list : { ListId::SideA, ListId::SideB, ListId::Unplaced })
            for (auto& t : listOf(next, list))
                if (t.id == c.id && t.preparation != c.settings)
                {
                    t.preparation = c.settings;
                    any = true;
                }
    }
    if (!any)
        return false;
    commit(std::move(next));
    return true;
}

bool ProjectController::setClippingOverride(TrackId id, bool allowed)
{
    auto next = current;
    bool any = false;
    for (auto list : { ListId::SideA, ListId::SideB, ListId::Unplaced })
        for (auto& t : listOf(next, list))
            if (t.id == id && t.clippingOverride != allowed)
            {
                t.clippingOverride = allowed;
                any = true;
            }
    if (!any)
        return false;
    commit(std::move(next));
    return true;
}

bool ProjectController::setPresets(std::map<std::string, std::string> presets)
{
    if (presets == current.presets)
        return false;
    auto next = current;
    next.presets = std::move(presets);
    commit(std::move(next));
    return true;
}

bool ProjectController::moveUp(TrackId id)
{
    const auto at = locate(id);
    return at && at->index > 0 && moveTrack(id, { at->list, at->index - 1 });
}

bool ProjectController::moveDown(TrackId id)
{
    const auto at = locate(id);
    return at && at->index + 1 < listOf(current, at->list).size() && moveTrack(id, { at->list, at->index + 1 });
}

bool ProjectController::moveToOtherSide(TrackId id)
{
    const auto at = locate(id);
    if (!at || at->list == ListId::Unplaced)
        return false;
    return moveTrack(id, { at->list == ListId::SideA ? ListId::SideB : ListId::SideA, at->index });
}

bool ProjectController::setPause(TrackId id, Duration pause)
{
    auto next = current;
    for (auto list : { ListId::SideA, ListId::SideB, ListId::Unplaced })
        for (auto& t : listOf(next, list))
            if (t.id == id)
            {
                if (t.transition.pause == pause)
                    return false;
                t.transition.pause = pause;
                commit(std::move(next));
                return true;
            }
    return false;
}

bool ProjectController::applyArrangement(const ArrangementCandidate& candidate)
{
    CassetteProject next;
    try
    {
        next = applyCandidate(current, candidate);
    }
    catch (const std::invalid_argument&)
    {
        return false;
    }
    if (sameArrangement(current, next))
        return false;
    commit(std::move(next));
    return true;
}

TrackId ProjectController::addTrack(Track track)
{
    auto next = current;
    track.id = next.allocateTrackId();
    // A new file joins the linked group only while the group sits at 0 dB: otherwise it would be boosted or cut
    // before anyone measured it.
    if (const auto group = linkedGainDb(next); group && std::abs(*group) > 1.0e-9)
    {
        track.trimLinked = false;
        track.gainDb = 0.0;
    }
    next.unplaced.push_back(track);
    commit(std::move(next));
    return track.id;
}

void ProjectController::replaceProject(CassetteProject project)
{
    current = std::move(project);
    undoStack.clear();
    redoStack.clear();
    notify();
}

bool ProjectController::undo()
{
    if (undoStack.empty())
        return false;
    redoStack.push_back(std::move(current));
    current = std::move(undoStack.back());
    undoStack.pop_back();
    notify();
    return true;
}

bool ProjectController::redo()
{
    if (redoStack.empty())
        return false;
    undoStack.push_back(std::move(current));
    current = std::move(redoStack.back());
    redoStack.pop_back();
    notify();
    return true;
}

void ProjectController::addListener(std::function<void()> listener)
{
    listeners.push_back(std::move(listener));
}

void ProjectController::commit(CassetteProject next)
{
    undoStack.push_back(std::move(current));
    if (undoStack.size() > kMaxHistory)
        undoStack.erase(undoStack.begin());
    redoStack.clear();
    current = std::move(next);
    notify();
}

void ProjectController::notify()
{
    for (const auto& listener : listeners)
        listener();
}
} // namespace reeltease
