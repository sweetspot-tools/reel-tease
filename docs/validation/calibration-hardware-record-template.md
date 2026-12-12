# Calibration: hardware record

- Date:
- Reel Tease version (git tag / commit):
- Operating system and audio backend (ALSA / JACK / PipeWire / WASAPI / ASIO / Core Audio):
- Interface (model, driver version), sample rate, buffer size:
- Output channels, input channels used; input monitoring off on the interface? yes / no
- Deck (model, two-head / three-head), Dolby setting, record level setting:
- Cassette (brand, type I / II / IV, length), new / used:
- Cables and connections (outputs to deck line in; deck line out or tape monitor to inputs):

## Interface check
| Reported latency (samples) | Left gain (dB) | Right gain (dB) | Swap / inversion reported correctly? | Noise floor (dBFS) |
| --- | --- | --- | --- | --- |

## Measurement
- Measurement id and date:
- Flow: three-head monitor / two-head playback.   0 VU alignment recorded? yes (level) / no

| Channel | Gain (dB) | Noise floor (dBFS) | Signal over noise (dB) | Distortion (%) | Saturation from (dBFS) | Clean up to (dBFS) |
| --- | --- | --- | --- | --- | --- | --- |
| Left | | | | | | |
| Right | | | | | | |

- Recommendation shown (summary, warnings, confidence):
- Does the saturation level agree with the deck's meter and with listening? Notes:
- Repeat run: saturation step agrees within one step? yes / no

## Quick Check fault injection
| Fault | Reported by name? | Any pass? | Notes |
| --- | --- | --- | --- |
| 3 dB gain change | | | |
| Swapped channels | | | |
| One cable out | | | |
| Other channel pair | | | |
| Input monitoring on | | | |
| Added noise | | | |
| Clipped return | | | |

- "Proceed anyway" logged in `sessions.jsonl` as both lines? yes / no

## Problems found
