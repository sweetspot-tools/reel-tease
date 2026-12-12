# Tape counter: validation

The counter shown next to each track and in the transport is an **estimate** computed from readings you took on your own deck.
Nothing in it has been compared with a real deck yet.

## How the estimate is made

A cassette deck's counter counts turns of the take-up hub, not seconds. As tape winds onto the hub its radius grows and it turns
more slowly, so the counter runs faster at the start of the tape than at the end. With the tape speed constant it follows

    counter(t) = c0 + A * (sqrt(t + b) - sqrt(b))

Two readings are enough to fit A and b. If the readings do not follow that curve to within one counter unit (another kind of
counter, a slipping belt), the straight lines between the readings are used instead. Beyond the last reading the value is shown in
parentheses, `(~842)`, because it is extrapolated.

## Calibrating a deck (by hand)

1. Put in a cassette of the length you normally use and reset the counter (or note what it shows at the start).
2. Wind or play to known tape times and note the counter: for example 10:00, 30:00 and the end of the side. At least two readings
   after the start are needed; three or more are better. Use fast-forward only if the deck's counter runs the same way in it.
3. In **Calibrate > Presets**, duplicate a deck, enter the readings (`10:00 120`, one per line; minutes or minutes:seconds), the cassette
   length they were taken on, and save. Then **Use for this project**.

A calibration is for one cassette length. If the project's tape is a different length the counter is not shown and the transport
says so; it never guesses.

## Done (automated, no deck)

| Check | Tests |
| --- | --- |
| The model recovers a synthetic hub curve from two or three readings, also with readings rounded to whole counter units | `test_tape_counter.cpp` |
| Counter rises with time; time and counter convert back and forth; extrapolation is flagged | `test_tape_counter.cpp` |
| Invalid readings (one reading, repeated times, counter going backwards, not a number, negative) are refused with a reason | `test_tape_counter.cpp`, `test_presets.cpp` |
| Readings are stored with the deck (user decks only), versioned, kept in project snapshots | `test_presets.cpp` |
| Counter text per track, side start after pre-roll and pauses, no number without calibration or with another cassette length | `test_counter_view.cpp` |
| Typed readings parse and format; the editor saves them as the user's, refuses nonsense, clears them | `test_counter_view.cpp`, `test_calibration_wizard_ui.cpp` |
| The M3U8 export carries counters as comments only when calibrated | `test_m3u_export.cpp` |

## Not done: hardware

1. Compare the estimated start of each track with the real counter on at least two decks and two cassette lengths (C60, C90),
   recording the error at the start, middle and end of a side.
2. Check a calibration taken with two readings against a third, held-out reading.
3. Check what happens when the tape is not rewound exactly or the counter was not reset: the starting value can be entered as a
   reading at time `0:00`.
4. Decide from those errors whether the straight-line fallback and the one-unit tolerance are right. Until then they are provisional.
