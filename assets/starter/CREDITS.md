# Starter tones

Dark Prowler comes with four amp captures and four cab impulse responses, so it sounds like a guitar rig the first time it opens, with no account and no download. They are copied into the `Starter` folder of Dark Prowler's support folder (`~/Library/Application Support/DarkProwler/Starter` on macOS, `%APPDATA%\DarkProwler\Starter` on Windows) and used by the **Starter Rig** preset.

The names say which amp was captured, as their authors named them. Dark Prowler is not affiliated with or endorsed by Fender, Vox, Marshall, Peavey or their owners.

## Amps (Neural Amp Modeler captures)

| File | Captured by |
|---|---|
| `Fender Twin Reverb - Normal Bright.nam` | Tim R |
| `Vox AC15 - Top Boost.nam` | Phillipe P |
| `Marshall JVM - OD1 Green.nam` | Phillipe P |
| `Peavey 5150 - Block Letter.nam` | Helga B |

- **Source:** the NAM_models collection, made by the Neural Amp Modeler community on its Facebook group: https://github.com/pelennor2170/NAM_models (original files `Tim R Fender TwinVerb Norm Bright.nam`, `Phillipe P VOXAC15-TopBoost.nam`, `Phillipe P JVM-OD1-GR-NoDrive-ESR0,015.nam` and `Helga B 5150 BlockLetter - NoBoost.nam`).
- **Licence:** GNU General Public License v3 (`GPL-3.0.txt` next to this file).
- **Changes:** the files were renamed, and a `metadata` block was added to each: a name, the author, the gear, and a `loudness` value measured with the Neural Amp Modeler trainer's method (`nam/models/base.py`, its `loudness_input.wav` burst train, K-weighted, mean of the burst levels in dB, +3 dB), so the plugin's normalisation sets them to the same loudness. The model's weights and configuration are unchanged.

## Cabs (impulse responses)

| File | Original file |
|---|---|
| `Adventure Kid Cab 01.wav` | `AK-SPKRS_001.wav` |
| `Adventure Kid Cab 06.wav` | `AK-SPKRS_006.wav` |
| `Adventure Kid Cab 11.wav` | `AK-SPKRS_011.wav` |
| `Adventure Kid Cab 14.wav` | `AK-SPKRS_014.wav` |

- **Source:** "Speakers & amps" impulse responses (`AK-SPKRS.zip`) by Adventure Kid: https://www.adventurekid.se/akrt/free-reverb-impulse-responses/
- **Licence:** Creative Commons Attribution 4.0 International (https://creativecommons.org/licenses/by/4.0/). Credit: Adventure Kid, www.adventurekid.se.
- **Changes:** renamed only.
