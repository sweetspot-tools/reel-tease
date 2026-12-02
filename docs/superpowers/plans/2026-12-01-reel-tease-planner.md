# Reel Tease Planner Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a usable native cassette planner that imports audio files, proposes arrangements, supports manual reordering, saves projects, and exports one M3U8 playlist per side.

**Architecture:** A JUCE GUI app calls a UI-independent `core` library. Immutable arrangement requests produce ranked candidates; project persistence and file inspection stay outside realtime audio code.

**Tech Stack:** C++20, CMake 3.22+, JUCE 8.0.4, Catch2 3.5.2, AGPL-3.0.

**Spec:** `docs/superpowers/specs/2026-12-01-reel-tease-design.md`

## Global Constraints

- Product, repository, and executable names are `Reel Tease`, `reel-tease`, and `reel-tease`; bundle id is `com.sweetspot-tools.reeltease`.
- Never modify source audio files or split a track across sides.
- Count pre-roll, playable inter-track pauses, and post-roll in side capacity.
- A pause belongs to the preceding track and follows it during drag-and-drop.
- Keep `core/` independent of GUI and audio devices.
- Pin third-party repositories as submodules and document their licenses.
- Build and test on Linux, Windows, and macOS.

## Review Focus

- Missing or moved audio files reopen as resolvable entries without losing the arrangement (Task 5).
- A track longer than one side is reported as unplaceable and never silently omitted (Task 3).
- Duplicate filenames from different folders keep distinct stable identities (Task 2).
- Boundary durations include fractional seconds without rounding a valid side into overflow or vice versa (Task 2).
- Dragging the last track to another side preserves its “pause after” value without counting it at the new side end (Task 6).

---

### Task 1: Project skeleton and test harness

**Files:** Create `CMakeLists.txt`, `.gitmodules`, `.gitignore`, `LICENSE`, `THIRD_PARTY.md`, `app/Main.cpp`, `tests/CMakeLists.txt`, `tests/test_smoke.cpp`; add `vendors/JUCE`, `vendors/Catch2`.

**Interfaces:** Produces CMake targets `reel_tease_core`, `ReelTease`, and `reel_tease_tests`.

- [ ] Add a failing smoke test asserting `reeltease::productName() == "Reel Tease"`; run `ctest --test-dir /tmp/reel-tease-build --output-on-failure` and verify failure.
- [ ] Add `core/Product.h/.cpp` with `std::string_view productName() noexcept`; configure JUCE GUI app and Catch2 targets.
- [ ] Configure and build with `cmake -S . -B /tmp/reel-tease-build -G Ninja -DCMAKE_BUILD_TYPE=Debug` and `cmake --build /tmp/reel-tease-build -j2`; verify the test passes and the app opens.
- [ ] Commit with `git add ... && git commit -m "build: add JUCE application skeleton"`.

### Task 2: Cassette project domain model

**Files:** Create `core/Track.h`, `core/TapeSide.h`, `core/CassetteProject.h`, matching `.cpp` files, and `tests/test_project_model.cpp`.

**Interfaces:** Produces `TrackId`, `Track`, `TransitionSettings`, `TapeSide`, `CassetteProject`, `sideDuration(const TapeSide&) -> Duration`.

- [ ] Write failing tests for stable ids, fractional durations, pre/post-roll, and omission of the final track's inter-track pause.
- [ ] Run `/tmp/reel-tease-build/tests/reel_tease_tests "[project-model]"` and verify failures.
- [ ] Implement value types using integer sample-independent microseconds; reject negative durations and duplicate ids.
- [ ] Run all tests and commit `feat: add cassette project model`.

### Task 3: Ranked arrangement engine

**Files:** Create `core/Arrangement.h/.cpp`, `core/ArrangementStrategies.h/.cpp`, and `tests/test_arrangement.cpp`.

**Interfaces:** Consumes `CassetteProject`; produces `ArrangementRequest`, `ArrangementCandidate`, `ArrangementScore`, `arrange(const ArrangementRequest&) -> std::vector<ArrangementCandidate>`.

- [ ] Write failing fixtures for preserve-order split, balanced sides, fill-A-first, free-order optimum, oversized track, and a case where greedy longest-first is not optimal.
- [ ] Run the arrangement test tag and verify failures.
- [ ] Implement deterministic ranked candidates with exact search for normal playlist sizes and a documented bounded-search fallback; expose score dimensions separately.
- [ ] Run property tests proving every input id appears exactly once in a side or overflow and no unmarked side exceeds capacity.
- [ ] Run all tests and commit `feat: add ranked cassette arrangements`.

### Task 4: Audio file inspection and analysis cache

**Files:** Create `files/AudioFileInspector.h/.cpp`, `files/AnalysisCache.h/.cpp`, `tests/test_audio_file_inspector.cpp`, and small audio fixtures under `tests/fixtures/audio/`.

**Interfaces:** Produces `inspectAudioFiles(const std::vector<juce::File>&, StopToken) -> InspectionResult`; cache key is canonical path, size, and modification time.

- [ ] Write failing tests for metadata/duration, duplicate names, unsupported/corrupt files, cancellation, and cache invalidation.
- [ ] Run the file test tag and verify failures.
- [ ] Implement inspection with JUCE audio formats on a worker thread; return per-file warnings without aborting the batch.
- [ ] Run all tests and commit `feat: inspect audio files without blocking UI`.

### Task 5: Versioned project persistence

**Files:** Create `persistence/ProjectDocument.h/.cpp`, `persistence/ProjectSchema.h`, `tests/test_project_document.cpp`, and JSON fixtures.

**Interfaces:** Produces `saveProjectAtomically(const CassetteProject&, const juce::File&)` and `loadProject(const juce::File&) -> LoadResult`.

- [ ] Write failing round-trip, unknown-version, malformed-file, missing-track, and interrupted-save tests.
- [ ] Run the persistence test tag and verify failures.
- [ ] Implement version `1`, relative paths when possible, embedded preset snapshots, and temp-file-plus-rename saving.
- [ ] Run all tests and commit `feat: save versioned Reel Tease projects`.

### Task 6: Rack UI and editable sides

**Files:** Create `ui/RackLookAndFeel.*`, `ui/MainComponent.*`, `ui/SideListComponent.*`, `ui/TrackRowComponent.*`, `ui/CassetteCapacityComponent.*`, `ui/ArrangementChooser.*`, and `tests/test_side_list_model.cpp`.

**Interfaces:** UI edits commands on a `ProjectController`; list operations are `moveTrack(trackId, destinationSide, destinationIndex)`, `moveUp`, `moveDown`, and `moveToOtherSide`.

- [ ] Write failing controller/model tests for within-side drag, cross-side drag, keyboard equivalents, undo, and pause-following-track behavior at side ends.
- [ ] Run UI model tests and verify failures.
- [ ] Implement the controller command layer, virtualized lists, precise drop indicator, duration/overflow labels, and rack styling with functional cassette capacity indicator.
- [ ] Add an offscreen render smoke test at normal and narrow sizes; run all tests.
- [ ] Commit `feat: add editable cassette side interface`.

### Task 7: M3U8 export and milestone verification

**Files:** Create `export/M3uExporter.h/.cpp`, `tests/test_m3u_export.cpp`, `.github/workflows/build.yml`; update `README.md` and `THIRD_PARTY.md`.

**Interfaces:** Produces `exportM3u8(const CassetteProject&, const juce::File& directory, std::string_view baseName) -> ExportResult`.

- [ ] Write failing tests for order, UTF-8, relative paths, name sanitization, missing files, and clear warnings that M3U8 omits gain and custom silence.
- [ ] Implement export without overwriting unrelated files and run the export tests.
- [ ] Add three-platform CI that configures, builds, and runs tests; run a local Release build and complete a manual planner workflow.
- [ ] Commit `feat: complete cassette planner milestone`.
