#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <vector>

#include "Arrangement.h"
#include "CassetteProject.h"
#include "TrimModel.h"

namespace reeltease
{
enum class ListId
{
    SideA,
    SideB,
    Unplaced
};

// Where a track is, or should go. `index` is the position the track has in the list once the move is done.
struct Destination
{
    ListId list = ListId::SideA;
    std::size_t index = 0;
};

// Every edit the interface can make to a project, as commands with undo. No GUI types: the views only call these and
// redraw when told. A command that would change nothing returns false and leaves no undo step.
class ProjectController
{
public:
    explicit ProjectController(CassetteProject project = {});

    const CassetteProject& project() const noexcept { return current; }
    std::optional<Destination> locate(TrackId id) const;

    // Drag and drop.
    bool moveTrack(TrackId id, Destination to);
    // Keyboard equivalents.
    bool moveUp(TrackId id);
    bool moveDown(TrackId id);
    bool moveToOtherSide(TrackId id); // same position on the other side, clamped; unplaced tracks have no other side

    bool setPause(TrackId id, Duration pause); // "pause after this track"
    // Trim: linked tracks move together, see TrimModel.h. Each is one undo step.
    bool setTrackGain(TrackId id, double gainDb);
    bool detachTrim(TrackId id);
    bool attachTrim(TrackId id);
    bool applyTrim(const std::vector<TrimChange>& changes);
    // Tape preparation: what the user accepted, per track (empty = none). One undo step for the whole set. A no-op is false.
    struct PreparationChange
    {
        TrackId id;
        std::optional<PreparationSettings> settings;
    };
    bool applyPreparation(const std::vector<PreparationChange>& changes);
    // Records that the user accepts a digital clip on this track (or withdraws it).
    bool setClippingOverride(TrackId id, bool allowed);
    // Replaces the preset snapshots embedded in the project (an undoable change). False when nothing differs.
    bool setPresets(std::map<std::string, std::string> presets);
    bool applyArrangement(const ArrangementCandidate& candidate);
    TrackId addTrack(Track track); // gets a fresh id and goes to the unplaced list

    // Replaces the whole project (open, new). Clears the history.
    void replaceProject(CassetteProject project);

    bool canUndo() const noexcept { return !undoStack.empty(); }
    bool canRedo() const noexcept { return !redoStack.empty(); }
    bool undo();
    bool redo();

    // Called after every change, undo and redo included.
    void addListener(std::function<void()> listener);

private:
    void commit(CassetteProject next);
    void notify();

    CassetteProject current;
    std::vector<CassetteProject> undoStack;
    std::vector<CassetteProject> redoStack;
    std::vector<std::function<void()>> listeners;
};
} // namespace reeltease
