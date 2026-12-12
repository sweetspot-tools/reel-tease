# Reel Tease Tape Counter Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Show the deck's tape counter (hub revolutions) for the current position and for the start of each track, as an estimate from a per-deck calibration. Milestone E, target tag `v1.4.0`.

**Architecture:** A pure model maps tape time to counter units from a few measured (time, counter) pairs. The pairs live in the deck preset. The UI and the export ask the model; with no calibration they show nothing.

**Tech Stack:** Existing Reel Tease stack. The model is std only.

**Spec:** `docs/superpowers/specs/2026-12-01-reel-tease-design.md` (this milestone extends it; no spec change beyond this plan).

## Global Constraints

- A counter value is always an estimate: shown with a "~" and never presented as a measurement of the tape.
- No calibration means no number. Never fall back to a generic curve.
- Calibration is per deck and per cassette length; a mismatch is stated, not hidden.
- The counter is not time: the model must not be linear unless the data says so.
- Nothing here touches audio, levels or calibration of signal paths.
- Hardware validation (a real deck's counter against the estimate) is documented and, until run, the feature is labelled as not validated.

## Review Focus

- The model reproduces its own calibration points (within 1 counter unit on the hub curve, exactly on straight lines) and stays monotonic between and beyond them (Task 1).
- Extrapolation past the measured range is flagged, not silent (Task 1).
- Fewer than two points, repeated times, a counter that goes backwards, or non-finite values are refused with a reason (Task 1).
- Old presets and projects without counter data load unchanged (Task 2).
- A deck without calibration shows no counter anywhere, including exports (Tasks 3, 4).

---

### Task 1: Counter model

**Files:** Create `calibration/TapeCounter.*`, `tests/test_tape_counter.cpp`.

**Interfaces:** `TapeCounterModel::fit(points)` returns the model or a refusal reason; `counterAt(seconds)` and `secondsAt(counter)` return a value and whether it is inside the measured range.

- [ ] Write failing tests: exact at calibration points, monotonic, inverse round trip, two-point and three-point data, a synthetic hub (counter proportional to hub turns, radius growing with wound tape) recovered within 1 counter unit, extrapolation flagged, invalid inputs refused.
- [ ] Implement the fit (hub-turn model with a small number of parameters; falls back to piecewise-linear through the points when the model cannot be fitted) and the inverse.
- [ ] Commit `feat: model the tape counter from calibration points`.

### Task 2: Counter data in the deck preset

**Files:** Modify `presets/DeckPreset.*`, `presets/PresetStore.*`; extend `tests/test_presets.cpp`.

**Interfaces:** A deck preset optionally carries counter points with provenance and date and the cassette length they were taken for.

- [ ] Write failing tests: round trip, absent data loads as "not calibrated", invalid points refused, factory decks carry no counter data, project snapshots keep it.
- [ ] Implement the fields (schema version bump with the old version still read) and validation.
- [ ] Commit `feat: store tape counter points in deck presets`.

### Task 3: Counter in the planner and playback

**Files:** Modify `ui/MainComponent.*` and the side list component, `core` formatting helpers; tests under `tests/`.

**Interfaces:** Each track row shows the counter at its start; the transport shows the counter for the current position. Hidden when the deck has no calibration.

- [ ] Write failing tests: values follow track order and pauses, hidden without calibration, a length mismatch shows a warning instead of a number, offscreen render with and without counter.
- [ ] Implement and check the narrow layout.
- [ ] Commit `feat: show estimated tape counter for tracks and position`.

### Task 4: Calibrate the counter, export and validation

**Files:** Modify `ui/PresetEditor.*`; export code; create `docs/tape-counter-validation.md`; update README.

**Interfaces:** The preset editor lets the user enter (time, counter) pairs; M3U8 and any printed track list include the counters when available.

- [ ] Write failing tests: entering and saving points, export contains "~" counters only when calibrated, an export without calibration is unchanged.
- [ ] Document the manual calibration procedure (wind to known times, read the counter) and the validation matrix. State that it has not been run on hardware.
- [ ] Run all tests, then commit `release: prepare Reel Tease 1.4` and tag `v1.4.0` annotated, stating what is not validated.
