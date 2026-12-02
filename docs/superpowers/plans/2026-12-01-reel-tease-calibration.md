# Reel Tease Calibration Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Complete Reel Tease 1.0 with editable hardware/tape presets, interface loopback, Full Calibration and a fast pre-transfer Quick Check for two-head and three-head cassette decks.

**Architecture:** A protocol engine generates identifiable low-risk test sequences and records return input through the existing audio backend. Offline analyzers align send/return and produce channel-specific measured results; a wizard orchestrates physical user actions without pretending to control the deck.

**Tech Stack:** Existing Reel Tease stack, JUCE DSP/audio I/O, deterministic signal analysis, JSON preset/project persistence.

**Spec:** `docs/superpowers/specs/2026-12-01-reel-tease-design.md`

## Global Constraints

- Dolby is metadata/instruction only; do not implement Dolby encoding or decoding.
- Start calibration at a low level and require confirmation before stronger tones.
- Measure left and right independently and never enable input-to-output monitoring.
- Factory/manual/user/measured values retain visible provenance and date.
- First release includes generic safe profiles and user presets, not an unverified hardware database.
- Absolute analog reference requires documented interface level, external measurement, or one guided physical alignment to deck 0 VU; never claim it can be inferred in software alone.

## Review Focus

- Input/output accidentally connected in a feedback loop is detected or blocked before tones start (Task 2).
- A two-head capture beginning late or containing extra silence still aligns or reports why it cannot (Task 4).
- Channel swap and polarity inversion are detected rather than producing misleading measurements (Task 3).
- Interrupted calibration never overwrites the last valid measurement (Task 5).
- Noise or clipping beyond analysis validity produces “inconclusive”, not a confident recommendation (Task 5).
- A changed gain, swapped channel, wrong routing or abnormal noise is caught by Quick Check before a side starts (Task 7).

---

### Task 1: Versioned preset library

**Files:** Create `presets/AudioInterfacePreset.*`, `presets/DeckPreset.*`, `presets/CassettePreset.*`, `presets/PresetStore.*`, fixtures, and `tests/test_presets.cpp`.

**Interfaces:** Produces versioned import/export, immutable factory presets, editable user copies, and provenance-tagged fields.

- [ ] Write failing tests for round-trip, invalid values, unknown fields/version, immutable factory data, and project-embedded snapshots.
- [ ] Implement generic interface/deck/tape profiles and atomic user storage.
- [ ] Run all tests and commit `feat: add calibration preset library`.

### Task 2: Interface loopback and safe calibration protocol

**Files:** Create `calibration/TestSignalGenerator.*`, `calibration/CalibrationProtocol.*`, `calibration/InterfaceLoopback.*`, `calibration/SafetyCheck.*`, and `tests/test_calibration_protocol.cpp`.

**Interfaces:** Produces deterministic marker, reference-tone, stepped-level, frequency-sweep/multitone, and silence segments described by `CalibrationSequence`.

- [ ] Write failing sample-level tests for sequence identity, levels, ramps, channel isolation, confirmations, cancellation, loop-risk validation, loopback latency/gain and L/R mismatch.
- [ ] Implement loopback characterization, the one-time 0 VU alignment state, signals and protocol states without emitting until routing and user confirmation pass.
- [ ] Run all tests and commit `feat: generate safe cassette calibration sequences`.

### Task 3: Three-head send/return analysis

**Files:** Create `calibration/SignalAligner.*`, `calibration/ReturnAnalyzer.*`, `calibration/ThreeHeadSession.*`, and tests with synthetic return fixtures.

**Interfaces:** Produces per-channel latency, gain, noise, frequency response, THD estimate, saturation onset, channel swap, and polarity results with confidence/status.

- [ ] Write failing tests for known delay/gain/EQ/distortion, L/R imbalance, swap, inversion, dropout, and inconclusive noise.
- [ ] Implement robust alignment and windowed offline analysis; do not run it in the device callback.
- [ ] Compare recovered values with fixture tolerances, run all tests, and commit `feat: analyze three-head tape monitor return`.

### Task 4: Two-head record/rewind/play workflow

**Files:** Create `calibration/TwoHeadSession.*`, `calibration/CaptureRecognizer.*`, and `tests/test_two_head_session.cpp`.

**Interfaces:** Produces resumable protocol states for record, stop, rewind, playback capture, recognition, and analysis.

- [ ] Write failing tests for leading/trailing silence, late capture, repeated marker, wrong sequence, cancel/resume, and missing channel.
- [ ] Implement marker recognition and feed the aligned capture into `ReturnAnalyzer`.
- [ ] Run all tests and commit `feat: calibrate two-head cassette decks`.

### Task 5: Measurement records and recommendations

**Files:** Create `calibration/MeasurementRecord.*`, `calibration/RecommendationEngine.*`, persistence migration, and `tests/test_recommendations.cpp`.

**Interfaces:** Produces dated, immutable measurements for an interface+deck+cassette combination and conservative `LevelRecommendation` with evidence/confidence.

- [ ] Write failing tests for channel-specific limits, uncertain saturation, clipping/noise invalidity, interrupted sessions, and preservation of prior valid results.
- [ ] Implement recommendations that map calibrated digital level to deck reference and never infer certainty from cassette type alone.
- [ ] Embed selected measurement snapshots in projects; run tests and commit `feat: save measured cassette level recommendations`.

### Task 6: Calibration wizard UI

**Files:** Create `ui/calibration/CalibrationWizard.*`, step components, `ui/PresetEditor.*`, and `tests/test_calibration_wizard.cpp`.

**Interfaces:** UI selects two/three-head flow, routing, preset combination, physical instructions, measurement progress, and explicit result acceptance.

- [ ] Write failing controller tests for every step, Back/Cancel, device loss, low-level confirmation, cable-change and 0 VU prompts, and no direct input monitoring.
- [ ] Implement the rack-style Full Calibration wizard with plain-language instructions and separate L/R results.
- [ ] Add offscreen renders for both deck types and error states; run tests and commit `feat: add guided deck calibration`.

### Task 7: Pre-transfer Quick Check

**Files:** Create `calibration/QuickCheck.*`, `ui/calibration/QuickCheckPanel.*`, session-log persistence, and `tests/test_quick_check.cpp`.

**Interfaces:** Compares a short low-risk measurement with the selected valid calibration and returns pass, actionable mismatch, or inconclusive with per-check evidence.

- [ ] Write failing tests for unchanged chain, gain shift, L/R swap, missing channel, routing mismatch, added noise, clipped return, stale calibration and two-head guided capture.
- [ ] Block side playback after a material mismatch, identify the corrective action and provide an explicit `Proceed Anyway` path.
- [ ] Record check result and any override in the project/session log; run all tests and commit `feat: verify tape chain before transfer`.

### Task 8: 1.0 verification and release preparation

**Files:** Create `docs/calibration-validation.md`, hardware test records template, packaging scripts/workflows; update README and notices.

**Interfaces:** Release artifacts for Linux, Windows, and macOS include license/notices and documented backend support.

- [ ] Run synthetic analyzer validation, loopback validation, Quick Check fault injection, two-head and three-head hardware matrices, channel-routing tests, and a complete tape-recording workflow.
- [ ] Verify ASIO/WASAPI, ALSA/JACK/PipeWire, and Core Audio packaging on their native platforms; document unsupported combinations honestly.
- [ ] Run all tests/validators, archive results, and commit `release: prepare Reel Tease 1.0`.
