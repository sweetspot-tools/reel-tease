#pragma once

// Names and version of the project file. A project is one JSON document:
//
//   { "format": "reel-tease-project", "version": 1, "name": ..., "nextTrackId": N,
//     "sides": { "A": { capacityMicros, preRollMicros, postRollMicros, tracks: [id, ...] }, "B": { ... } },
//     "unplaced": [id, ...],
//     "tracks": [ { id, path, absolutePath, title, artist, durationMicros, pauseMicros, previewTailMicros,
//                   previewIntroMicros, fileSizeBytes, fileModifiedMillis }, ... ],
//     "presets": { "<kind>": { ... } } }
//
// All times are whole microseconds. `path` is relative to the project file when possible, with forward slashes;
// `absolutePath` is the fallback. A change that old readers cannot understand bumps `version`; a reader refuses
// versions it does not know rather than guessing.

namespace reeltease::schema
{
inline constexpr const char* kFormat = "reel-tease-project";
inline constexpr int kCurrentVersion = 1;
} // namespace reeltease::schema
