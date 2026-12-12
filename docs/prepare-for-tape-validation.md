# Prepare for tape: validation

What has been checked, what has not, and how to repeat it. Nothing here tunes a threshold on its own: thresholds in
`preparation/PreparationEngine.*` and `core/PreparationSettings.h` stay provisional until section 3 is done with real material.

## 1. Automated (no deck, no listening) — done, runs in CI

`tests/test_prepare_validation.cpp`, tag `[validation]`:

| Check | Result |
| --- | --- |
| Analysis, preparation, Apply All and playback never change the source files (content and modification time) | passes |
| Reported peak-control reduction equals what the signal lost (0.4, 1.0, 1.8 dB over the ceiling), within 0.1 dB | passes |
| Reported glue reduction equals what the signal lost, within 0.15 dB | passes |
| A changed calibration changes the recommendation (Ready -> Finish) and never the files | passes |
| Bypass is bit-exact (never configured, neutral, or bypassed), silence stays silent, output is always finite | `[dsp]` |
| Original / Prepared are level-matched to 0.1 dB and switch without a step | `[audition]` |

Related: `tests/test_preparation_engine.cpp` (recommendation fixtures), `tests/test_prepare_controller.cpp` (Apply All, overrides,
clipping blocks, stale and missing calibration), `tests/test_preparation_dsp.cpp`.

## 2. Not done: hardware and listening

These need a deck, a cassette and ears. They have **not** been run. Do them with `docs/validation/prepare-fixtures.json`
as the material list and fill in `docs/validation/results-template.md` for each run.

1. Transfers of the four fixture classes (mastered, dynamic mix, dense mix, quiet-by-design programme) at Gentle / Normal / Strong, each
   with and without a calibration, on at least two calibrated cassette paths.
2. Loudness-matched listening: Original against Prepared (listen mode "Prepared", matched by measurement) on the same passages, blind
   where possible. Record whether any difference is preference-neutral, better or worse, and why.
3. Re-record the transfer and compare the measured tape peaks with the engine's predicted margin (Prepare table, MARGIN column).

## 3. Thresholds under review

Provisional, to be confirmed or changed only from the results of section 2, and recorded with the run that justified the change:

| Threshold | Value | Where |
| --- | --- | --- |
| Peak ceiling without calibration | -1.0 dBFS | `kDigitalCeilingDb` |
| Peak ceiling with calibration | `min(-1.0, analogHeadroomDb - 0.5)` | `peakCeilingDb` |
| Automatic Peak Control range | Gentle 1.0, Normal 1.5, Strong 2.0 dB (hard limit 2.0) | `limitsFor`, `kMaxPeakControlDb` |
| Tolerance / share corrected / gain cap | Gentle 3 dB, 50 %, 2 dB; Normal 2 dB, 75 %, 3 dB; Strong 1 dB, 100 %, 4 dB | `limitsFor` |
| Intentional outlier | more than 8 dB from the programme median | `kIntentionalOutlierDb` |
| Source treated as clipped | peak at or above -0.05 dBFS | `kClippedPeakDb` |
| Minimum confidence for a correction | 0.6 | `kMinConfidenceForCorrection` |
| Subsonic filter on | more than 1 % of energy under 20 Hz, or DC above 0.002 | `recommend` |

## 4. Known limits

- The recommendation uses integrated loudness, sample peak and DC / subsonic estimates only. It does not measure true peak, and tone and
  glue are available as stages but never proposed (their thresholds are not validated).
- Loudness matching by rendering includes glue and peak control; the "approximate" match (gain only) does not, and says so.
- A calibration is taken as `analogHeadroomDb`: how far 0 dBFS sits below the level where the tape path saturates. Milestone D produces
  that value from a measurement; until then it is whatever the user enters.
- The Prepared path has no latency today; if a stage with latency is added the original path is delayed by it (`setPreparedLatency`).
