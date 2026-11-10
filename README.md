# D's Guitar Gear

A personal guitar amp-sim plugin for macOS. It plays NAM amp captures and cabinet IRs from TONE3000, through a pedalboard of its own, with scenes switched from a MIDI foot controller. It builds as VST3 (for REAPER), AU and a Standalone app.

**Status:** milestone 3: presets, eight scenes per preset, MIDI Learn for any controller, on top of the amp and cab slots, gate, tuner and meters. The interface is still provisional. See [notes/PROGRESSO.md](notes/PROGRESSO.md).

## Build

You need macOS on Apple Silicon, the Xcode Command Line Tools, CMake 3.24 or newer and Git. pluginval (in `/Applications`) is needed for the full check.

```sh
git clone --recurse-submodules https://github.com/Datharniel/guitar-gear.git
cd guitar-gear
scripts/check.sh            # build, unit tests, pluginval and auval
```

After a build:

- the VST3 is in `~/Library/Audio/Plug-Ins/VST3/DsGuitarGear.vst3`;
- the AU is in `~/Library/Audio/Plug-Ins/Components/DsGuitarGear.component`;
- the Standalone app is in `~/Applications/DsGuitarGear.app`.

## Presets and scenes

- Presets are readable JSON files in `~/Library/Application Support/DsGuitarGear/Presets` (the preset list has "Open the preset folder").
- Each preset has eight scenes. A scene stores the gate, the amp slot and its knobs, the cab slot and its filters (and, from milestone 4, the pedals).
- Changing scene discards unsaved changes to the scene you leave. When something is unsaved, the **SAVE** button turns pink; it saves the active scene and the preset file.
- MIDI mappings are global, not per preset: `~/Library/Application Support/DsGuitarGear/Settings.json`.

## MIDI foot controllers

Any controller works: the plugin learns whatever it sends (Program Change, Control Change or notes, on any channel).

- **Default:** Program Change 0 to 7 selects scenes 1 to 8. In the MIDI panel you can make Program Change select presets instead, and show program numbers from 1.
- **MIDI Learn:** right-click a knob, a switch or a scene, choose *Learn MIDI*, then press the footswitch. Right-click again to choose how the message is read (every message, above 0 = on, toggle on every message, toggle on press) or to remove the mapping.
- **MIDI monitor:** the bottom right panel shows every message the plugin receives.
- **Standalone:** MIDI inputs open automatically. Bluetooth controllers: use *Pair Bluetooth MIDI...* in the MIDI panel, or Audio MIDI Setup > Window > Show MIDI Studio > Configure Bluetooth.

### In REAPER

A REAPER track records either audio or MIDI, so the controller goes on a second track:

1. REAPER > Settings > Audio > MIDI Devices: right-click the controller, *Enable input*.
2. Guitar track: the plugin, input *Input: Mono* on your guitar channel, record-armed with monitoring.
3. A second track: input *Input: MIDI* > your controller > *All channels*, record-armed with monitoring.
4. On the second track, *Route* > *Add new send* to the guitar track, MIDI only.

**VST3 and Program Change:** VST3 hosts may not pass Program Change to plugins (REAPER reportedly does not). If the MIDI monitor shows nothing when you press a Program Change footswitch in the VST3 version:

- set the controller to send Control Change or notes and learn them, or
- use the AU version of the plugin in REAPER (AU receives Program Change), or
- use REAPER's own Learn on the plugin's **Scene** parameter (FX window > Param > Learn).

## Safety

Test at low volume. A DSP bug can produce a very loud noise in headphones. The plugin silences invalid audio and clamps the output just below 0 dBFS, but start quiet anyway.

## Documentation

- [notes/PLANO.md](notes/PLANO.md): the plan (Portuguese).
- [notes/ARQUITETURA.md](notes/ARQUITETURA.md): the architecture (Portuguese).
- [notes/research/](notes/research/): notes on each dependency.
- [CLAUDE.md](CLAUDE.md): build commands, conventions and real-time rules.
- [THIRD_PARTY.md](THIRD_PARTY.md): licences.

The full user manual (REAPER setup, MIDI controllers, troubleshooting) arrives in milestone 8.
