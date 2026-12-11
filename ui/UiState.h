#pragma once

#include <functional>
#include <optional>
#include <set>

#include "Track.h"

namespace reeltease::ui
{
// What the views share besides the project: which track is selected and which audio files could not be found.
struct UiState
{
    std::optional<TrackId> selected;
    std::set<std::uint64_t> missing;
    std::function<void()> selectionChanged;

    void select(std::optional<TrackId> id)
    {
        if (selected == id)
            return;
        selected = id;
        if (selectionChanged)
            selectionChanged();
    }
};
} // namespace reeltease::ui
