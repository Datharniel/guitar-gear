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
- Each preset has eight scenes. A scene stores the gate, the amp slot and its knobs, the cab slot and its filters, and every pedal (on/off and all its controls).
- The pedalboard layout (which pedals, where and in which order) belongs to the preset and is saved with **SAVE**.
- Changing scene discards unsaved changes to the scene you leave. When something is unsaved, the **SAVE** button turns pink; it saves the active scene and the preset file.
- MIDI mappings are global, not per preset: `~/Library/Application Support/DsGuitarGear/Settings.json`.

## Pedals

The **Pedals** page (button at the top) shows the pedalboard: the pedals before the amp (mono) and after the cab (stereo).

| Pedal | Type | Controls |
|---|---|---|
| Velvet Paw | Compressor | Sustain, Attack, Level, Blend |
| Pounce Boost | Boost | Gain (up to +20 dB, clean), Tone |
| Purr Drive | Overdrive | Drive, Tone, Level |
| Claw | Distortion | Gain, Tone, Level |
| Hairball | Fuzz | Fuzz, Tone, Level |
| Prowl Wah | Wah | Position, Q, Mode (Expression or Auto), Sensitivity |
| Hush | Gate | Threshold, Release (listens to the clean guitar, wherever it sits) |
| Pride Chorus | Chorus | Rate, Depth, Mix |
| Rosette | Phaser | Rate, Depth, Feedback, Stages |
| Whisker | Flanger | Rate, Depth, Feedback, Manual |
| Tail Swish | Tremolo | Rate, Depth, Wave, Pan |
| Nine Lives | Vibrato | Rate, Depth |
| Echo Den | Digital Delay | Time, Sync, Feedback, Mix, Filter, Ping-Pong |
| Scratch Tape | Tape Delay | Time, Sync, Feedback, Mix, Wow, Saturation |
| Savanna | Reverb | Mode (Room, Hall, Plate), Decay, Pre-Delay, Damping, Mix |
| Stripes | Graphic EQ | 100 Hz to 6.4 kHz (+/-12 dB), Level |
| Tiptoe | Volume | Volume |

- **Move a pedal:** drag it by its name, also from one zone to the other. Right-click a pedal to move it, remove it, or learn MIDI for its on/off switch. *Add pedal...* brings removed pedals back.
- **Delays and reverb** keep their tails when switched off or when the scene changes.
- **Tempo:** delays set to a note value (Sync) follow the host's tempo when *Follow host tempo* is on, otherwise the Tempo knob. *Tap* (or a footswitch learned on it: right-click Tap) sets the tempo, and the time of delays on *Free*.
- **Expression pedal:** right-click a scene > *Expression pedal controls*: Wah Position and Volume are at the top.
- **Latency:** Overdrive, Distortion and Fuzz are oversampled 4x and add about 3 samples (0.06 ms at 48 kHz) each, but only when some scene of the preset switches them on. The latency is shown on the Pedals page.

## TONE3000

Amps, cabs (and later pedal captures and spaces) come from [TONE3000](https://www.tone3000.com). Powered by TONE3000.

- **Set up once:** the plugin needs a TONE3000 publishable key, made at tone3000.com > Settings > API Keys (it starts with `t3k_pub_`). Copy `.env.example` to `.env`, put the key in it and rebuild. `.env` is never committed. Never use the secret key (`t3k_cs_`).
- **Connect:** on the **TONE3000** page, *Connect...* opens tone3000.com in your web browser; sign in there. The plugin in REAPER and the standalone app each sign in once; each keeps its login in a private file (readable only by your user) in `~/Library/Application Support/DsGuitarGear/TONE3000`. *Disconnect* deletes it.
- **Choose a tone:** *Browse TONE3000...* (or the **T3K** button on an amp or cab slot) opens the TONE3000 catalogue in the browser, filtered to what the slot loads. Pick a tone, come back, choose a model and *Download and load*.
- **Your lists:** favorites, created, downloaded, trending and latest, with each tone's creator and licence.
- **Downloaded models** live in `~/Library/Application Support/DsGuitarGear/TONE3000`. Presets remember which TONE3000 tone and model each slot uses: if the file is gone, the plugin downloads it again; if the tone became private or was deleted, the slot's **Find** button lets TONE3000 offer a replacement.
- Without internet the plugin keeps playing whatever is on disk.

## MIDI foot controllers

Any controller works: the plugin learns whatever it sends (Program Change, Control Change or notes, on any channel).

- **Default:** Program Change 0 to 7 selects scenes 1 to 8. In the MIDI panel you can make Program Change select presets instead, and show program numbers from 1.
- **MIDI Learn:** right-click a knob, a switch, a scene or *Tap*, choose *Learn MIDI*, then press the footswitch. Right-click again to choose how the message is read (every message, above 0 = on, toggle on every message, toggle on press) or to remove the mapping.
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
