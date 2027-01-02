# Dark Prowler on Windows

A guitar amp simulator: NAM amp captures and cab IRs (from TONE3000 or your own files), a pedalboard, eight scenes per preset, and MIDI foot controller support. This zip has the 64-bit Windows build.

## What is in the zip

- `DarkProwler.vst3`: the plugin, for REAPER, Ableton Live, Cubase, Studio One, FL Studio and most other hosts.
- `DarkProwler.exe`: the standalone app, for playing without a host.

## Install

1. Close your DAW.
2. Copy the whole `DarkProwler.vst3` folder into `C:\Program Files\Common Files\VST3`. Windows asks for administrator permission; allow it.
3. Open your DAW and rescan plugins. In REAPER: Options > Preferences > Plug-ins > VST > Re-scan.
4. Put the plugin on a track with your guitar input armed and monitoring on. Start at a low volume.

The standalone app runs from any folder. The first time, Windows SmartScreen may warn that the app is from an unknown publisher, because it is not signed. Click "More info", then "Run anyway". In the app, use Options > Audio/MIDI Settings to pick your audio interface.

For the lowest latency, use the VST3 inside a DAW with your interface's ASIO driver (REAPER: Options > Preferences > Audio > Device > ASIO). The standalone app offers the Windows audio drivers (WASAPI) only.

## Your files

Presets, settings and downloaded tones live in `%APPDATA%\DarkProwler` (paste that into the Explorer address bar).

- **TONE3000**: open the TONE3000 page and sign in with your own free TONE3000 account to browse and download amps, cabs, pedals and spaces.
- **Factory presets** are in the preset list from the first launch. The Starter Rig plays on the starter tones that come with the plugin. The others use TONE3000 tones: sign in first, and their amps download by themselves the first time you load each preset.
- **Presets from a friend**: copy the `.dsgpreset` files into `%APPDATA%\DarkProwler\Presets`.
  - Amps and cabs that came from TONE3000 download again by themselves when you are signed in.
  - Files the preset's author loaded from their own disk show as missing. Load your own files into those slots.

## Requirements

- Windows 10 or 11, 64-bit.
- A recent CPU. Each NAM capture uses a few percent of one core.

## Licence

Dark Prowler is built with JUCE (AGPLv3), NeuralAmpModelerCore (MIT), Eigen (MPL-2.0), nlohmann/json (MIT), Signalsmith Stretch and Linear (MIT) and the Inter font (SIL OFL 1.1). Under the AGPLv3 you may ask for the complete source code of this build.

Amp and cab tones belong to their creators on TONE3000, under the licence shown on each tone. TONE3000: https://www.tone3000.com
