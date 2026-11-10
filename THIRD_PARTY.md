# Third-party software

D's Guitar Gear is a personal, non-distributed project. This file keeps the licence notices of everything it builds on. If the plugin is ever distributed, every obligation below applies, and JUCE requires either AGPLv3 compliance or a commercial licence.

## Built into the plugin

| Component | Version | Licence | Source |
|---|---|---|---|
| JUCE | 9.0.5 | AGPLv3, or the commercial JUCE 9 licence | https://github.com/juce-framework/JUCE |
| VST3 SDK (inside JUCE) | 3.8.0 | MIT | https://github.com/steinbergmedia/vst3sdk |
| AudioUnitSDK (inside JUCE) | as shipped with JUCE 9.0.5 | Apache-2.0 | https://github.com/apple/AudioUnitSDK |
| NeuralAmpModelerCore | v0.6.0 | MIT, © 2023 Steven Atkinson | https://github.com/sdatkinson/NeuralAmpModelerCore |
| Eigen | 5.0.1 | MPL-2.0 (some files BSD, Apache-2.0, MINPACK). File-level copyleft: on distribution, say where the source is (gitlab.com/libeigen/eigen) and publish changes to Eigen files | inside NAM Core |
| nlohmann/json | 3.12.0 | MIT, © 2013-2025 Niels Lohmann | inside NAM Core |
| AudioDSPTools (ResamplingContainer, LanczosResampler) | v0.1.1 | MIT, © 2023 Steven Atkinson; iPlug2 zlib-style notice in the headers (altered versions must be marked; we include them unmodified); the Lanczos code derives from Surge's sst-basic-blocks (GPL-3.0-or-later) with an explicit file-only exception allowing MIT/BSD use, quoted in `LanczosResampler.h` | inside NAM Core |
| WDL heapbuf/ptrlist (used by AudioDSPTools) | as shipped | zlib-style, © Cockos | inside AudioDSPTools |
| Inter (Regular, Medium, SemiBold, Bold; static instances from Google Fonts) | 4.x | SIL Open Font License 1.1, © 2020 The Inter Project Authors. Licence text in `assets/fonts/OFL-Inter.txt` | https://github.com/rsms/inter |
| TONE3000 API Integration Guide, JUCE example (`tone-3000/t3k-api`, commit `cc37a11`) | — | MIT, © 2026 TONE3000. `src/t3k/` adapts its OAuth, loopback, HTTP, client and Keychain code | https://github.com/tone-3000/t3k-api |

Coming in later milestones, with their notices added here when they enter the build:

| Component | Licence | Notes |
|---|---|---|
| Signalsmith Stretch 1.4.0 and Signalsmith Linear | MIT | Milestone 7, only if it meets the latency target |

## Used only for building and testing

| Component | Version | Licence |
|---|---|---|
| Catch2 | v3.16.1 | BSL-1.0 |
| pluginval | 1.0.4 | GPLv3 (separate tool, not linked) |

## Tones

Powered by TONE3000 (https://www.tone3000.com). Every tone from TONE3000 has its own author and licence. Tones are never stored in this repository; the plugin shows the author and licence of each tone, and keeps only the models the user chose (in `~/Library/Application Support/DsGuitarGear/TONE3000`).

## Licence texts

The full licence texts are in each dependency's folder under `external/` (for example `external/JUCE/LICENSE.md`, `external/Catch2/LICENSE.txt`, `external/NeuralAmpModelerCore/LICENSE`, `external/NeuralAmpModelerCore/Dependencies/eigen/COPYING.MPL2`).
