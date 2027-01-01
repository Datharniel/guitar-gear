# Third-party software

Dark Prowler is a personal project. This file keeps the licence notices of everything it builds on. Giving a build to anyone (even a friend) is distribution: every obligation below applies, and JUCE requires either AGPLv3 compliance (the complete source offered to whoever gets the build) or a commercial licence.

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
| Metal Mania (our name in the header, the amp and cab badges and the amp panel; unmodified) | 1.002 | SIL Open Font License 1.1, © 2012 Open Window (Dathan Boardman), Reserved Font Name "Metal Mania". Licence text in `assets/fonts/OFL-MetalMania.txt` | https://github.com/google/fonts/tree/main/ofl/metalmania |
| Signalsmith Stretch | 1.4.0 (`88061fd`) | MIT, © 2022 Geraint Luff / Signalsmith Audio Ltd. Header-only; used for the shimmer reverb | https://github.com/Signalsmith-Audio/signalsmith-stretch |
| Signalsmith Linear | 0.6.6 (`7bb1c8f`) | MIT, © 2025 Signalsmith Audio. Header-only (FFT for Stretch) | https://github.com/Signalsmith-Audio/linear |
| libogg and libvorbis (inside JUCE; they read FretMap's guitar recordings) | as shipped with JUCE 9.0.5 | BSD-3-Clause, © 2002-2020 Xiph.org Foundation. Text below | https://xiph.org |
| NAM A2 Engine (`simd` engine and NAM Core adapter) | 2.1.0 (`3f774b0`) | MIT, © 2026 TONE3000. Unmodified; plays A2 captures | https://github.com/tone-3000/nam-a2-engine |
| TONE3000 plugin: its pitch shifter and Spread | commit `ce03844` | MIT, © 2026 TONE3000. Modified, in dark-common: the Slink and Shadow pedals (`src/dark/pedals/DropTune.cpp`, `Doubler.cpp`; notice in its `NOTICE.md`) | https://github.com/tone-3000/tone3000-plugin |
| TONE3000 API Integration Guide, JUCE example (`tone-3000/t3k-api`, commit `cc37a11`) | — | MIT, © 2026 TONE3000. `src/t3k/` adapts its OAuth, loopback, HTTP, client and Keychain code | https://github.com/tone-3000/t3k-api |

## Used only for building and testing

| Component | Version | Licence |
|---|---|---|
| Catch2 | v3.16.1 | BSL-1.0 |
| pluginval | 1.0.4 | GPLv3 (separate tool, not linked; downloaded by the Windows build workflow) |

## Tones

### Starter tones (built into the plugin)

| Files | Authors | Licence | Source |
|---|---|---|---|
| Four NAM amp captures in `assets/starter/amps` (Fender Twin Reverb, Vox AC15, Marshall JVM, Peavey 5150) | Tim R, Phillipe P, Helga B (NAM community) | GPL-3.0 (text in `assets/starter/GPL-3.0.txt`, compatible with this project's AGPLv3). Modified: renamed, metadata (name, author, gear, measured loudness) added; weights unchanged | https://github.com/pelennor2170/NAM_models |
| Four cab IRs in `assets/starter/cabs` (`AK-SPKRS_001`, `006`, `011`, `014`, renamed) | Adventure Kid (www.adventurekid.se) | CC BY 4.0 | https://www.adventurekid.se/akrt/free-reverb-impulse-responses/ |

The plugin copies them, with `CREDITS.md` and the GPL text, into `Starter` in the support folder. Details: `assets/starter/CREDITS.md`.

### FretMap's guitar (built into the plugin)

| Files | Authors | Licence | Source |
|---|---|---|---|
| Thirteen acoustic guitar notes in `assets/guitar` | University of Iowa Electronic Music Studios (Musical Instrument Samples), as edited in tonejs-instruments by Nicholaus P. Brosowsky | CC BY 3.0 (https://creativecommons.org/licenses/by/3.0/). Modified: trimmed, mono, re-encoded as Ogg Vorbis | https://github.com/nbrosowsky/tonejs-instruments |

Details: `assets/guitar/CREDITS.md`.

### TONE3000

Powered by TONE3000 (https://www.tone3000.com). Every tone from TONE3000 has its own author and licence. TONE3000 tones are never stored in this repository; the plugin shows the author and licence of each tone, and keeps only the models the user chose (in `~/Library/Application Support/DarkProwler/TONE3000`, or `%APPDATA%\DarkProwler\TONE3000` on Windows).

## Licence texts

The full licence texts are in each dependency's folder under `external/` (for example `external/JUCE/LICENSE.md`, `external/Catch2/LICENSE.txt`, `external/NeuralAmpModelerCore/LICENSE`, `external/NeuralAmpModelerCore/Dependencies/eigen/COPYING.MPL2`, `external/signalsmith-stretch/LICENSE.txt`, `external/signalsmith-linear/LICENSE.txt`, `external/nam-a2-engine/LICENSE`, `external/dark-common/NOTICE.md`).

### libogg and libvorbis

```
Copyright (c) 2002-2020 Xiph.org Foundation

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:

- Redistributions of source code must retain the above copyright
notice, this list of conditions and the following disclaimer.

- Redistributions in binary form must reproduce the above copyright
notice, this list of conditions and the following disclaimer in the
documentation and/or other materials provided with the distribution.

- Neither the name of the Xiph.org Foundation nor the names of its
contributors may be used to endorse or promote products derived from
this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION
OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```
