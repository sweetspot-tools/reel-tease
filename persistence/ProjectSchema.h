#pragma once

// Names and version of the project file. A project is one JSON document:
//
//   { "format": "reel-tease-project", "version": 3, "name": ..., "nextTrackId": N,
//     "sides": { "A": { capacityMicros, preRollMicros, postRollMicros, tracks: [id, ...] }, "B": { ... } },
//     "unplaced": [id, ...],
//     "tracks": [ { id, path, absolutePath, title, artist, durationMicros, pauseMicros, previewTailMicros,
//                   previewIntroMicros, fileSizeBytes, fileModifiedMillis, gainDb, trimLinked, preparation?, clippingOverride? }, ... ],
//     "presets": { "<kind>": { ... } } }
//
// All times are whole microseconds. `path` is relative to the project file when possible, with forward slashes;
// `absolutePath` is the fallback. A change that old readers cannot understand bumps `version`; a reader refuses
// versions it does not know rather than guessing.
//
// Version 2 added the per-track trim (`gainDb`, `trimLinked`). Version 1 files still load: no gain, linked.
// Version 3 added the optional per-track `preparation` (the tape preparation the user accepted). Older files have none.

namespace reeltease::schema
{
inline constexpr const char* kFormat = "reel-tease-project";
inline constexpr int kCurrentVersion = 3;
} // namespace reeltease::schema
