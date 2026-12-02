# Reel Tease Prepare for Tape Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Prepare mastered tracks and nearly finished stereo mixes for a calibrated cassette chain with one primary action, while preserving musical loudness relationships and exposing every applied process.

**Architecture:** Offline analysis creates immutable per-track evidence and a conservative preparation proposal. A deterministic DSP graph applies accepted settings only during audition and realtime playback. LUFS guides perceptual consistency, while a selected calibration measurement constrains analog level and margin; neither is substituted for the other.

**Tech Stack:** Existing Reel Tease stack, JUCE DSP/audio I/O, shared BS.1770-4 analysis where licensing and tests permit, versioned project persistence.

**Spec:** `docs/superpowers/specs/2026-12-01-reel-tease-design.md`

## Global Constraints

- Never modify source audio files.
- Do not normalize every track to one LUFS value or erase intentional sequencing dynamics.
- No hidden limiter, compressor, EQ or loudness boost; every stage is reported and bypassable.
- Original/Prepared comparison is loudness-compensated.
- Unresolved digital clipping blocks playback unless the user performs an explicit recorded override.
- Without a valid calibration, show digital preparation separately from unknown analog tape capacity.

## Review Focus

- Quiet tracks intended to remain quiet do not get flattened to the loudest track (Tasks 1 and 2).
- Ready material passes with no unnecessary DSP (Tasks 2 and 3).
- Bypass and project reload reproduce the expected signal and settings (Tasks 3 and 5).
- Peak Control beyond the conservative threshold becomes Warning instead of silently increasing reduction (Tasks 2 and 3).
- A/B comparison cannot win merely because one path is louder (Task 4).

---

### Task 1: Preparation evidence model

**Files:** Create `preparation/PreparationEvidence.*`, `preparation/PreparationProposal.*`, persistence schema/migration, and `tests/test_preparation_model.cpp`.

**Interfaces:** Represents measured loudness, RMS, peaks/true-peak capability, crest factor, spectral indicators, calibration reference, confidence, classification and proposed processing with reasons.

- [ ] Write failing tests for Ready/Adapt/Finish/Warning states, missing calibration, stale analysis, provenance, round-trip and forward-compatible unknown fields.
- [ ] Implement immutable evidence/proposals and keep accepted user settings separate from regenerated proposals.
- [ ] Run all tests and commit `feat: model transparent tape preparation`.

### Task 2: Conservative recommendation engine

**Files:** Create `preparation/SequenceContext.*`, `preparation/PreparationEngine.*`, fixtures, and `tests/test_preparation_engine.cpp`.

**Interfaces:** Produces per-track proposals plus sequence-level explanation for Gentle, Normal and Strong without directly mutating track state.

- [ ] Write failing fixtures for intentional quiet/loud sequencing, inconsistent masters, already-ready material, clipped sources, unmastered mixes, uncertain evidence and calibrated tape limits.
- [ ] Implement sequence-relative loudness decisions and analog-margin constraints; do not use a universal cassette LUFS target.
- [ ] Make excessive dynamic control, source clipping and low-confidence correction return Warning; run tests and commit `feat: recommend conservative tape preparation`.

### Task 3: Realtime preparation DSP graph

**Files:** Create `audio/preparation/PreparationGraph.*`, explicit stages for DC/subsonic correction, gain, tone, glue/density and peak control, plus `tests/test_preparation_dsp.cpp`.

**Interfaces:** Builds preallocated per-track realtime snapshots and reports gain reduction and stage activity without allocation or file I/O in the audio callback.

- [ ] Write failing signal-level tests for bypass, silence, DC, gain, channel linking, parameter limits, smoothing, finite output and deterministic snapshot changes.
- [ ] Implement only the minimum validated DSP needed for proposals; unused stages remain bypassed.
- [ ] Enforce the validated automatic Peak Control limit and report reduction; run tests and commit `feat: process prepared tracks in realtime`.

### Task 4: Loudness-compensated audition

**Files:** Create `audio/LoudnessMatchedAudition.*`, controller state, and `tests/test_loudness_matched_audition.cpp`.

**Interfaces:** Switches Original/Prepared safely with a documented matching method, stable latency handling and no accidental level jump.

- [ ] Write failing tests for matching tolerance, switching ramps, latency alignment, rapidly repeated toggles and incomplete analysis.
- [ ] Implement compensated A/B and label unavailable or approximate matching honestly.
- [ ] Run DSP and realtime-safety tests and commit `feat: compare preparation at matched loudness`.

### Task 5: Analyze and Prepare All UI

**Files:** Create `ui/prepare/PreparePanel.*`, track status controls, advanced panel, controller tests and offscreen render fixtures.

**Interfaces:** Primary flow exposes Analyze, Prepare All, Gentle/Normal/Strong, Apply All and Original/Prepared; advanced controls expose per-track stages, link/detach and reasons.

- [ ] Write failing controller tests for analysis cancellation, Apply All, individual override, regeneration without overwriting accepted edits, Warning, clipping block and missing/stale calibration.
- [ ] Implement rack-style states Ready/Adapt/Finish/Warning with text in addition to color and show loudness, gain, predicted deck level and measured margin when available.
- [ ] Persist accepted settings and explicit overrides; run UI renders and all tests and commit `feat: add one-action tape preparation`.

### Task 6: Hardware and listening validation

**Files:** Create `docs/prepare-for-tape-validation.md`, anonymized fixture manifest and validation result template.

**Interfaces:** Documents repeatable checks across mastered tracks, dynamic mixes, dense mixes and multiple calibrated cassette paths.

- [ ] Validate that bypass is neutral, reported gain reduction matches processing and calibration changes update recommendations without changing source files.
- [ ] Conduct loudness-matched listening checks and hardware transfers; tune only documented thresholds, including the provisional 1–2 dB Peak Control range.
- [ ] Archive results, known limits and final thresholds; run all validators and commit `test: validate prepare for tape workflow`.
