# Reel Tease

Reel Tease is a cross-platform desktop application for arranging audio tracks across cassette sides, preparing their levels for a measured tape chain, playing them to a selected audio interface, and calibrating the interface–deck–cassette path.

Milestone A (the cassette planner) is implemented: import audio files, see side durations against the tape, get arrangement proposals (keep order, balance, fill A, free order), reorder by drag and drop or Alt+arrows with undo, set the pause after each track, save versioned projects, and export one M3U8 per side. M3U8 keeps the order only; it cannot carry gain or custom silence. Milestone B (playback and metering) is implemented too: explicit output routing, sample-accurate side playback with the configured pauses, transition preview, sample-peak / RMS / BS.1770 loudness meters, and safe linked trim (Levels view; a gain that would clip is refused). Milestone C (prepare for tape) is implemented as well: Analyze / Prepare All proposes conservative, explained preparation per track (Ready / Adapt / Finish / Warning), Apply All writes only what you accept, and Original / Prepared can be compared at matched loudness; hardware and listening validation is documented in `docs/prepare-for-tape-validation.md` and has not been run yet. Milestone D (calibration) is implemented: a preset library (interface, deck, cassette), a guided calibration for three-head decks (tape-monitor return) and two-head decks (record, rewind, play back), saved measurements with level recommendations that feed Prepare, and a Quick Check before a transfer. Nothing is sent to the deck until routing is checked and you confirm, and the input is never copied to the output. Validation against real hardware is documented in `docs/calibration-validation.md` and has not been run yet: figures are validated against simulated paths only. Milestone E adds an estimated tape counter: enter readings from your deck's own counter in the preset editor and each track shows where the counter should read at its start, with the position in the transport and in the M3U8 comments; it is an estimate, shown only for a calibrated deck and cassette length, and has not been compared with a real deck (`docs/tape-counter-validation.md`). Releases are packaged for Linux, Windows and macOS (`scripts/package.py`); the Windows and macOS builds pass the tests in CI but have not been run by hand on those systems, and the macOS app is not signed.

## Install

Once a release is out, [Sweetspot Center](https://github.com/sweetspot-tools/sweetspot-center) installs and updates Reel Tease on Linux, Windows and macOS.

## Build

```bash
git clone --recursive https://github.com/sweetspot-tools/reel-tease.git
cmake -S reel-tease -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Linux needs the usual JUCE development packages (ALSA, FreeType, X11, GL); see `.github/workflows/build.yml` for the list. A headless run of the tests needs a display (`xvfb-run`).

## Documentation

- `docs/superpowers/specs/2026-12-01-reel-tease-design.md` — approved product design
- `docs/superpowers/plans/2026-12-01-reel-tease-planner.md` — Milestone A: planner
- `docs/superpowers/plans/2026-12-01-reel-tease-playback-metering.md` — Milestone B: playback and metering
- `docs/superpowers/plans/2026-12-02-reel-tease-prepare-for-tape.md` — Milestone C: transparent program preparation
- `docs/superpowers/plans/2026-12-01-reel-tease-calibration.md` — Milestone D: calibration and 1.0
- `docs/superpowers/plans/2026-12-12-reel-tease-tape-counter.md` — Milestone E: estimated tape counter

## Stack

C++20, CMake, JUCE 8, Catch2, AGPL-3.0. Targets: Linux, Windows, and macOS.

## Versioning

Milestone A is `v1.0.0`. Each later milestone is tagged as the next minor version when it is complete: B `v1.1.0`, C `v1.2.0`, D `v1.3.0`, E `v1.4.0`. Tags are annotated and sit on the commit that completes the milestone.

## Playback notes and known limits

- The audio callback uses atomics only; files are decoded and resampled on a reader thread into a 2 s ring. An underrun is zero-filled, counted, and marks the recording as not trustworthy. A device loss stops playback with an error and keeps the position.
- The resampler is Catmull-Rom interpolation **without an anti-aliasing filter**: files at a rate other than the device rate are converted with some aliasing near Nyquist. Files already at the device rate are copied bit for bit. Prefer a device rate your files share.
- Peak meters show the **sample peak**, not the true (inter-sample) peak, and are labelled so. Loudness follows ITU-R BS.1770-4 (momentary, short-term, integrated).
- Gain is not limited: a positive gain needs a measured peak (Levels > Analyze) and is refused if it would clip. Clipping observed during playback is counted and marks the recording as not trustworthy.
- Driver behaviour (exclusive modes, rate switching, channel order) differs by platform; the audio settings list what the driver reports. Real-device playback is not part of the automated tests.

## Checks

```bash
ctest --test-dir build --output-on-failure                           # unit and workflow tests, fake device
build/reel_tease_audio_smoke --minutes 45 --speed 30                  # soak: a 45 min side, 30x real time
cmake -S . -B build-asan -G Ninja -DREEL_TEASE_SANITIZE=address       # ASan + UBSan (or =thread for TSan)
```
