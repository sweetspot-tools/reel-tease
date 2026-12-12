# Calibration: validation

What has been checked, what has not, and how to repeat it. The calibration measures a chain (interface, deck, cassette); a number
it reports is only as good as the matrix in section 3, and until that is run on real hardware the figures are **not** validated
against any deck.

## 1. Automated, synthetic — done, runs in CI

| Area | Tests | What is checked |
| --- | --- | --- |
| Preset library | `test_presets.cpp` | Round trip, invalid values refused, unknown fields ignored, newer versions refused, factory presets immutable, atomic user storage, import/export, project snapshots |
| Test signals | `test_calibration_protocol.cpp` `[sequence]` | Identity (same options, same samples), levels exact to 0.05 dB, 10 ms ramps, one channel at a time (the other exactly silent), start quiet, stronger tones flagged |
| Safety | `[safety]`, `[protocol]` | Nothing emitted before routing passed and the user confirmed; a pause before any tone above -30 dBFS; the gate holds inside a block; cancel and lost device silence at once; an echo of the probe (feedback loop) or a return 6 dB hotter ends the run; input monitoring refuses to start; input is never copied to the output |
| Loopback | `[loopback]` | Delay, gain and balance recovered; swap, inversion and a missing channel reported; noise floor measured; no sequence in the capture reported as such |
| Three-head return | `test_three_head_session.cpp` | Saturation found at the right step; margin follows; response roll-off visible; swap, inversion and imbalance noted; too much noise gives Inconclusive with no figures |
| Two-head playback | `test_two_head_session.cpp` | Recognised at any start; tape speed error measured and undone up to 3% and refused beyond; truncated capture Inconclusive; another session's sequence refused; hiss refused |
| Records and recommendations | `test_recommendations.cpp` | JSON round trip (64-bit ids), immutability, an interrupted run never replaces a valid measurement, no figures from an invalid measurement, lower bounds say so, the absolute analog level is claimed only from a recorded 0 VU alignment, staleness, feeds the preparation engine |
| Guided wizard | `test_calibration_wizard.cpp`, `test_calibration_wizard_ui.cpp` | Every step, Back/Cancel, device loss, the pause before stronger tones, the cable-change prompt, the 0 VU alignment, three- and two-head runs end to end, full-scale capture refused, offscreen renders |
| Quick check | `test_quick_check.cpp` | Unchanged chain passes; gain shift, channel swap, missing channel, routing mismatch, added noise, clipping, stale or invalid calibration, monitoring on: each reported by name; a capture that cannot be judged is Inconclusive, never a pass; two-head playback; every check and every "proceed anyway" logged |

Timing: the offline analysis runs in about 3-6 s for a full measurement on a development machine (optimised even in Debug builds).

## 2. Loopback validation (interface alone)

Needs only the interface and two cables. Not yet run on real interfaces.

1. Connect outputs 1-2 to inputs 1-2 (left to left). Run **Calibrate > Full calibration**; the interface check must pass.
2. Swap the cables: the check must say "swapped" and not continue.
3. Remove one cable: the check must name the silent channel.
4. Raise the interface's input gain until the probe is more than 6 dB hotter: the run must stop before any stronger tone.
5. Record the interface, buffer size, sample rate and the reported latency in `docs/validation/calibration-hardware-record-template.md`.

## 3. Hardware matrix — NOT done

Each row is one filled-in copy of `docs/validation/calibration-hardware-record-template.md`.

| # | Deck | Cassette | Flow | Done |
| --- | --- | --- | --- | --- |
| 1 | three-head, tape monitor | Type I | send + monitor return | no |
| 2 | three-head, tape monitor | Type II | send + monitor return | no |
| 3 | three-head, tape monitor | Type IV | send + monitor return | no |
| 4 | two-head | Type I | record, rewind, play back | no |
| 5 | two-head | Type II | record, rewind, play back | no |
| 6 | two-head, Dolby B on | Type I | record, rewind, play back (Dolby is metadata only: record what was measured) | no |

For every row: the saturation level found against what the deck's own meter and a listening check suggest; repeat the same
calibration twice and compare (the saturation step should agree within one step); change the record level by 3 dB and confirm
the Quick Check catches it; swap the cables and confirm it catches that.

## 4. Quick Check fault injection on hardware — NOT done

After a valid calibration, with the chain otherwise unchanged: a 3 dB gain change, swapped channels, one cable out, another
interface channel pair, input monitoring on, extra noise (a power supply near a cable), a clipped return. Each must be reported by
name and none may produce a pass. Then go ahead anyway once and confirm the session log (`Reel Tease/logs/sessions.jsonl`) holds
both the check and the "proceed-anyway" line.

## 5. A complete transfer — NOT done

Calibrate; prepare a side (Prepare, with the calibration); record it; play the cassette back and compare the peaks on tape with the
margin the Prepare table predicted. Record the result in `docs/validation/results-template.md`.

## 6. Known limits

- The saturation point is found in 3 dB steps up to -7 dBFS. If nothing saturates, the figure is a lower bound and says so.
- The analog level (volts) is not known unless one guided 0 VU alignment was recorded; the software never infers it.
- Dolby is information only: nothing encodes or decodes it, and a measurement made with Dolby on describes that path.
- Tape speed errors above 3% are refused; wow and flutter are not measured.
- Factory presets are generic: they say nothing about any real device.
- Audio capture through `JuceCalibrationIo` has been exercised only against simulated paths. The device layer (opening input and
  output channels, device loss) is not validated on any real interface.
