#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <juce_core/juce_core.h>

#include "CassetteProject.h"

namespace reeltease
{
struct SaveResult
{
    bool ok = false;
    std::string message; // why it failed
};

// Test seam: lets a test stop a save at the worst moment.
struct SaveHooks
{
    // Called after the new content is fully written to its temporary file and before it replaces the project.
    // Returning false abandons the save, as if the process had died there.
    std::function<bool()> beforeCommit;
};

// Writes the project as a temporary file next to the target, keeps the previous version as "<name>.bak", then replaces
// the target. The previous project is never left half-written. Does not touch the audio files.
SaveResult saveProjectAtomically(const CassetteProject& project, const juce::File& file, const SaveHooks& hooks = {});

enum class LoadStatus
{
    Ok,
    NotFound,
    Malformed,         // not valid JSON, or valid JSON that is not a project this version can trust
    UnsupportedVersion // written by a newer Reel Tease
};

struct LoadResult
{
    LoadStatus status = LoadStatus::Malformed;
    std::string message;
    std::optional<CassetteProject> project;     // set only when status is Ok
    std::vector<TrackId> missingTracks;         // audio file not found: still in the arrangement, to be relinked
    std::vector<TrackId> changedTracks;         // audio file found but its size or modification time differ
    std::vector<std::string> warnings;          // things repaired on the way in
};

// Reads a project. Never writes. A project that cannot be fully trusted is refused as a whole.
LoadResult loadProject(const juce::File& file);
} // namespace reeltease
