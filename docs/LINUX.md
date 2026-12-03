# Dark Prowler on Linux

A guitar amp simulator: NAM amp captures and cab IRs (from TONE3000 or your own files), a pedalboard, eight scenes per preset, and MIDI foot controller support. This package has the 64-bit (x86_64) Linux build.

## What is in the package

- `DarkProwler.vst3`: the plugin, for REAPER, Bitwig Studio, Ardour, Carla and other Linux hosts.
- `DarkProwler`: the standalone app, for playing without a host.
- `install.sh` and `uninstall.sh`.

## Install

1. Unpack the package: `tar xzf DarkProwler-<version>-Linux-x86_64.tar.gz`
2. Go into its folder: `cd DarkProwler-<version>-Linux-x86_64`
3. Run `./install.sh`. It needs no password: everything goes into your home folder.
   - The plugin goes to `~/.vst3/DarkProwler.vst3`.
   - The app goes to `~/.local/share/DarkProwler`, with a **Dark Prowler** entry in the applications menu and a `DarkProwler` command in `~/.local/bin`.
   - If a system library is missing, the script says which one and how to install it.
4. Open your DAW and rescan plugins. In REAPER: Options > Preferences > Plug-ins > VST > Re-scan.
5. Put the plugin on a track with your guitar input armed and monitoring on. Start at a low volume.

To update, run the new package's `install.sh`. To remove Dark Prowler, run `./uninstall.sh`.

In the standalone app, Options > Audio/MIDI Settings picks the audio interface (ALSA or JACK). For the lowest latency, use JACK or PipeWire's JACK support, or the VST3 inside a DAW.

## Your files

Presets, settings and downloaded tones live in `~/.config/DarkProwler`. `uninstall.sh` leaves that folder alone.

- **TONE3000**: open the TONE3000 page and sign in with your own free TONE3000 account to browse and download amps, cabs, pedals and spaces. Signing in opens your web browser.
- **Factory presets** are in the preset list from the first launch. The Starter Rig, Funk Machine and Dream Machine play on the starter tones that come with the plugin. The others use TONE3000 tones: sign in first, and their amps and cabs download by themselves the first time you load each preset.
- **Presets from a friend**: copy the `.dsgpreset` files into `~/.config/DarkProwler/Presets`.

## Requirements

- A 64-bit (x86_64) distribution from 2024 or later: Ubuntu 24.04, Debian 13, Fedora 40 or newer (the build needs glibc 2.39).
- ALSA, libcurl, FreeType and Fontconfig: present on any desktop distribution.
- A recent CPU. Each NAM capture uses a few percent of one core.

## Licence

Dark Prowler is built with JUCE (AGPLv3), NeuralAmpModelerCore (MIT), Eigen (MPL-2.0), nlohmann/json (MIT), Signalsmith Stretch and Linear (MIT) and the Inter and Metal Mania fonts (SIL OFL 1.1). Under the AGPLv3 you may ask for the complete source code of this build.

Amp and cab tones belong to their creators on TONE3000, under the licence shown on each tone. TONE3000: https://www.tone3000.com
