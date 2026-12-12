# Third-party components

Reel Tease is distributed under **AGPL-3.0** ([LICENSE](LICENSE)). Submodules in `vendors/` are pinned and unmodified.

| Component | Version | License used | License text |
|---|---|---|---|
| [JUCE](https://juce.com) | 8.0.4 | AGPLv3 (JUCE is dual-licensed AGPLv3 / commercial; the AGPLv3 option is used) | `vendors/JUCE/LICENSE.md` |
| [Catch2](https://github.com/catchorg/Catch2) (tests only) | v3.5.2 | BSL-1.0 | `vendors/Catch2/LICENSE.txt` |

JUCE modules bundle further third-party code (zlib, libpng, FLAC, Ogg Vorbis and others); see "The JUCE Framework Dependencies" in `vendors/JUCE/LICENSE.md`.

## Sweetspot Tools components

| Component | License | Notes |
|---|---|---|
| `vendors/fairy-juce-ui` | AGPL-3.0 | Fairy Tapes look and feel for JUCE, extracted from Swingers. Includes Homemade Apple (Apache-2.0, `vendors/fairy-juce-ui/assets/fonts`). |

## Adapted code

| Source | Authors | License | Used in |
|---|---|---|---|
| Happy Ending LUFS meter (Fairy Tapes) | Sweetspot Tools (same authors) | GPL-3.0, used here under AGPL-3.0 (GPLv3 section 13) | `analysis/LoudnessMeter.*` (adds a momentary reading; API and namespace changed) |
| [libebur128](https://github.com/jiixyj/libebur128) (K-weighting prototype constants only) | Jan Kokemüller | MIT ([LICENSES/libebur128-MIT.txt](LICENSES/libebur128-MIT.txt)) | `analysis/LoudnessMeter.cpp` |
