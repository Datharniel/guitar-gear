# D's Guitar Gear

A personal guitar amp-sim plugin for macOS. It plays NAM amp captures and cabinet IRs from TONE3000, through a pedalboard of its own, with scenes switched from a MIDI foot controller. It builds as VST3 (for REAPER), AU and a Standalone app.

**Status:** milestone 2: amp captures and cab IRs in four slots each, input gate, tuner, meters and safety limiter, with a provisional interface. See [notes/PROGRESSO.md](notes/PROGRESSO.md).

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

## Safety

Test at low volume. A DSP bug can produce a very loud noise in headphones. The plugin silences invalid audio and clamps the output just below 0 dBFS, but start quiet anyway.

## Documentation

- [notes/PLANO.md](notes/PLANO.md): the plan (Portuguese).
- [notes/ARQUITETURA.md](notes/ARQUITETURA.md): the architecture (Portuguese).
- [notes/research/](notes/research/): notes on each dependency.
- [CLAUDE.md](CLAUDE.md): build commands, conventions and real-time rules.
- [THIRD_PARTY.md](THIRD_PARTY.md): licences.

The full user manual (REAPER setup, MIDI controllers, troubleshooting) arrives in milestone 8.
