# Dark Prowler

By **Daniel Andrade** ([Datharniel](https://github.com/Datharniel)). Free and open source: see [Credits and licences](#credits-and-licences).

A guitar amp simulator plugin: NAM amp captures and cabinet IRs (from [TONE3000](https://www.tone3000.com) or your own files), a pedalboard of 29 pedals, eight scenes per preset, and any MIDI foot controller. VST3, AU and a Standalone app on macOS; VST3 and Standalone on Windows and Linux.

![The Rig page: the Starter Rig's Peavey 5150 capture on stage, the signal chain above it](docs/screenshots/01-rig-amp.jpg)

| | |
|---|---|
| ![The pedalboard with Stalk, Snarl, Meow and Sphinx](docs/screenshots/02-pedalboard.jpg) | ![The effects after the cab: chorus, delay and reverb](docs/screenshots/03-effects.jpg) |
| Pedals before the amp | Effects after the cab |
| ![The cab and its controls](docs/screenshots/04-cab.jpg) | ![Presets, MIDI mappings and the MIDI monitor](docs/screenshots/05-presets-midi.jpg) |
| The cab | Presets and MIDI |
| ![The drum machine](docs/screenshots/06-drums.jpg) | ![FretMap: chords and scales on the neck](docs/screenshots/07-fretmap.jpg) |
| Drums | FretMap |
| ![The tuner](docs/screenshots/08-tuner.jpg) | ![The light theme](docs/screenshots/09-light-theme.jpg) |
| Tuner | Light theme |

> **Safety:** start every session at a low volume. A wrong setting or a bug can be very loud in headphones. The plugin silences invalid audio and clamps its output just below 0 dBFS, but start quiet anyway.

**Contents:**
1. [Install](#install)
2. [First run](#first-run)
3. [The interface](#the-interface)
4. [Pedals](#pedals)
5. [Presets and scenes](#presets-and-scenes)
6. [TONE3000](#tone3000)
7. [MIDI foot controllers](#midi-foot-controllers)
8. [In REAPER](#in-reaper)
9. [Troubleshooting](#troubleshooting)
10. [Building from source](#building-from-source)
11. [Credits and licences](#credits-and-licences)

## Install

Download the installers from the repository's **Releases** page (right side of the GitHub page): `DarkProwler-<version>-macOS.pkg`, `DarkProwler-<version>-Windows-setup.exe` and `DarkProwler-<version>-Linux-x86_64.tar.gz`. A release is built on GitHub when a version tag is pushed (`git tag v0.1.0 && git push origin v0.1.0`, matching `DSG_VERSION` in `CMakeLists.txt`; `.github/workflows/release.yml`).

### macOS (Apple Silicon)

Run `DarkProwler-<version>-macOS.pkg` (from a release, or made locally with `scripts/make-installer.sh`, see [Building from source](#building-from-source)).

1. It is not signed by Apple, so the first time macOS refuses to open it. Right-click the `.pkg` > **Open** > **Open**, or open System Settings > Privacy & Security and click **Open Anyway**.
2. Follow the steps. **Customize** lets you leave out the VST3, the AU or the app.
3. No administrator password: everything goes into your home folder, the same places a build from source uses.

| Format | Where |
|---|---|
| VST3 | `~/Library/Audio/Plug-Ins/VST3/DarkProwler.vst3` |
| AU | `~/Library/Audio/Plug-Ins/Components/DarkProwler.component` |
| Standalone app | `~/Applications/DarkProwler.app` |

To uninstall, delete those three. Your presets and tones are in `~/Library/Application Support/DarkProwler`; installing, updating or uninstalling never touches them.

### Windows (64-bit)

Run `DarkProwler-<version>-Windows-setup.exe` from a release (or from the **DarkProwler-Windows-setup** download of a **Windows build** run in the Actions tab).

1. It is not signed: if SmartScreen warns about an unknown publisher, click **More info** > **Run anyway**.
2. It asks for administrator rights, because the VST3 goes where every Windows host looks: `C:\Program Files\Common Files\VST3`. The app goes to `C:\Program Files\DarkProwler`, with a Start menu shortcut.
3. Uninstall from Settings > Apps. Your files in `%APPDATA%\DarkProwler` stay.

The same run also has a plain zip, for copying by hand ([docs/WINDOWS.md](docs/WINDOWS.md)).

### Linux (x86_64)

Unpack `DarkProwler-<version>-Linux-x86_64.tar.gz` from a release (or from the **DarkProwler-Linux** download of a **Linux build** run in the Actions tab), go into its folder and run `./install.sh`. It needs Ubuntu 24.04, Debian 13, Fedora 40 or newer.

1. Everything goes into your home folder, no root: the VST3 into `~/.vst3`, the app into `~/.local/share/DarkProwler`, with a menu entry and a `DarkProwler` command in `~/.local/bin`.
2. If a system library is missing (ALSA, libcurl, FreeType, Fontconfig), the script says which one and how to install it.
3. `./uninstall.sh` removes it. Your files in `~/.config/DarkProwler` stay.

More in [docs/LINUX.md](docs/LINUX.md).

## First run

1. **Standalone:** open the app, then Options > Audio/MIDI Settings. Choose your audio interface, 48 kHz, and a buffer of 128 samples (64 if your computer keeps up). The audio input is never muted at launch: the guitar is the input.
2. **Settings > Input > Guitar on:** the input your guitar is plugged into (Input 1, Input 2 or both).
3. Play: the **Starter Rig** opens with four amps and their cabs already loaded (the [starter tones](#starter-tones)), and eight scenes: Distortion, Clean, Ambient Clean, Crunch, Chime, Lead, Funk and Swells. No account and no download needed. The other presets download their amps once you sign in to TONE3000 (free).
4. Set **Input** in the header so the input meter peaks around the middle. Set **Output** for your listening level.
5. For more amps, load your own `.nam` captures and IR `.wav` files into the slots, or find thousands on the TONE3000 page (free account). If the Starter Rig's amps were removed, a short setup asks for an amp.

### Starter tones

Four amp captures and four cab IRs come with the plugin, under open licences, and go into the `Starter` folder of the support folder the first time it opens (a tone you delete there stays deleted):

| Slot | Amp | Cab |
|---|---|---|
| A | Peavey 5150, Block Letter (captured by Helga B) | Adventure Kid Cab 14 |
| B | Fender Twin Reverb, Normal channel with Bright (Tim R) | Adventure Kid Cab 01 |
| C | Vox AC15, Top Boost (Phillipe P) | Adventure Kid Cab 11 |
| D | Marshall JVM, OD1 Green (Phillipe P) | Adventure Kid Cab 06 |

The amps come from the community collection [NAM_models](https://github.com/pelennor2170/NAM_models) (GPL v3); the cabs are [Adventure Kid](https://www.adventurekid.se/akrt/free-reverb-impulse-responses/) speaker IRs (CC BY 4.0). Credits, changes and licence: `Starter/CREDITS.md` (in the source: [assets/starter/CREDITS.md](assets/starter/CREDITS.md)).

## The interface

### Header (always visible)

- **Input** knob and meter.
- **Gate:** on/off and **Threshold**. When on, it starts open and closes after its release, so the first note is never cut.
- **Tuner:** the button turns the tuner on, which mutes the output unless *Mute while tuning* is off in Settings. The big tuner covers the pages; click anywhere on it to close it.
- **The small screen next to Tuner** always shows the note you are playing and how far off it is, without muting anything. Click it to open the big tuner.
- **Metronome:** the tempo screen (drag, scroll or double-click to change it), **Click** and **TAP**. See *Settings page*.
- **Drums** starts and stops the drum machine; **Fill** plays a fill (its light is on while a fill is coming). See *Drums page*.
- **Preset bar** (beside the page tabs):
  - `<` and `>` step through presets;
  - the name opens the list (load, save as new, open the folder);
  - **SAVE** turns pink when something is unsaved.
- **Output** knob and meter; CPU, sample rate and latency.
- **Less on screen:** the small key with an up arrow at the right end of the page keys, the scenes and the chain folds that bar down to a thin strip that still shows the page and preset, the active scene, or the pedals that are on; the page below grows into the room. Click the strip to bring the bar back. Dark Prowler remembers which bars you folded. With the page keys folded, the strip's green light blinks when you are away from the Rig.
- **Full screen:** in the app, the window's green title-bar button (the drawing scales to fit). In a host, drag the window's corner, or set the size in Settings.

### Scenes

The eight footswitches under the tabs:
- **Click** a scene to select it.
- **Double-click** it to rename it.
- **Drag** it sideways to move it to another position (the others shift). MIDI that selects scene 3 keeps selecting the third position. Save to keep the new order.
- **Right-click** it to:
  - learn MIDI;
  - copy it to another scene, or move it left or right;
  - choose what the expression pedal controls in that scene.

### Rig page

- **The chain strip:** IN, the pedals before the amp, AMP, CAB, the pedals after the cab, OUT.
  - Click a block to show it below.
  - Drag a pedal to reorder it or to move it across the amp; drop it on *DROP TO REMOVE* to take it off the board.
  - **+** adds a pedal.
- **Amp:** four slots (A to D) on the left; the amp head on the right.
  - On the head:
    - drag a knob up or down, or hold Shift and drag for fine steps;
    - double-click a knob to reset it;
    - right-click a knob for MIDI Learn;
    - **A to D** pick the slot;
    - **Norm** normalises each capture to the same loudness;
    - **Power** switches the amp off and on (per scene, like a pedal): off, the guitar and your pedals go straight to the cab. For a Copycat amp capture on the pedalboard, or a scene with only an acoustic IR.
  - In the slot list: **Load...** opens a file (or drop one on the slot), **T3K** finds one on TONE3000, **Clear** empties the slot.
- **Cab:** four IR slots, the 4x12 cabinet, and its control box with High-Pass, Low-Pass, Level and Cab on/off. Turn the cab off for amp captures that include their own cab.
- **Pre and Post:** the pedals at full size on a pedalboard. Everything on them is playable:
  - stomp the switch to turn a pedal on or off;
  - drag the knobs;
  - click a toggle switch to step through its options;
  - drag a treadle up or down;
  - right-click any control for MIDI Learn, or the pedal itself to move or remove it.

### Presets page

Your presets on the left. MIDI on the right: the settings, the learned mappings and a **MIDI monitor** showing every message the plugin receives.

### Drums page

**Purrcussion**, a drum machine to practise with. It plays on the metronome's tempo (REAPER's beats when *Follow host tempo* is on and REAPER plays), added to the output like the metronome, and is always stopped when the plugin opens.

- **The screen:** the pattern and its style, the tempo, the bar and the swing, a dot for each beat (lit as it plays) and **FILL** when a fill is coming. **Click the screen** to choose a pattern; **Prev** and **Next** step through them.
- **Patterns:** Metal (Thrash Beat, Double Bass, Blast Beat, Gallop, Breakdown, Metalcore), Rock (Rock Beat, Ride Rock, Four on the Floor, Half-Time, Punk), Blues (Shuffle, Slow Blues 12/8, Texas Shuffle, Boogie), then yours.
- **Start** starts and stops (the same as **Drums** in the header). On its own it starts on the first beat of the bar; following REAPER, it waits for the next step.
- **Fill** plays the fill bar from the next step to the end of the bar, then a crash on the next bar's first beat. Pressed in the last beat of a bar, the whole next bar is the fill.
- Right-click **Start** or **Fill** (here or in the header) to learn a footswitch. They work in every preset.
- **Level:** the drums' volume. **Swing:** every second 8th or 16th comes later: 50% is straight, 67% a triplet feel, 75% dotted. Only on the 8ths and 16ths grids.
- **Beats** (1 to 8 per bar) and **Grid** (8ths, triplets, 16ths, 16th triplets). Changing them keeps every hit at its time, as close as the new grid allows.
- **The grid:** one lane per drum: crash, china, ride, open hi-hat, hi-hat, three toms, snare, kick. The light beside a name flashes on every hit; click the name to hear the drum.
  - Click a pad to add or remove a hit; drag across pads to paint.
  - Shift-click: an accent (a white bar on the pad). Alt-click: a ghost note (a dot). Right-click goes through hit, accent and ghost.
  - The step playing glows, and its light above the grid is lit.
  - A closed hi-hat cuts the open one, as a real foot on the pedal would.
- **Groove bar / Fill bar:** which bar you edit. The groove repeats; Fill plays the fill bar.
- **Save** keeps the changes to one of your patterns; on a factory pattern it asks for a name (**Save as**). **More:** clear the bar, copy the groove to the fill bar (a quick start for a fill) or back, revert to the saved pattern, delete your pattern.
- Your patterns are shared by the app and every plugin instance (`DrumPatterns.json` in the support folder). The pattern playing, edited or not, is saved with the REAPER project and the app.
- **Kit:** the strip between *Fill bar* and *Save*. Click it to choose:
  - **Purrcussion (synthesized):** no samples; it sounds like a drum machine.
  - **A recorded kit** from the `DrumKits` folder (see below). It loads in the background in a few seconds (the strip shows how far); the synthesized kit plays until it is ready. Drums the kit has no recordings of (some kits have no china) stay synthesized. Each hit picks one of the kit's recordings by how hard it is played, never the same one twice in a row. Kits with two kick drums play fast kicks (double bass) on both, as with a double pedal.
  - The strip shows the kit's name, author, licence and how much memory it uses. Your choice is remembered for new instances; a REAPER project keeps its own.
- **Recorded kits:** free kits from [DrumGizmo.org](https://drumgizmo.org/wiki/doku.php?id=kits), licensed CC BY 4.0 (free for any use, including released music, with the credit *Drum samples provided by DrumGizmo.org*). The CrocellKit and the MuldjordKit are metal and rock kits.
  1. Download a kit's zip from its page.
  2. Unzip it into `DrumKits` in the support folder (kit menu > *Show the drum kits folder*), so the kit has its own folder there (for example `DrumKits/CrocellKit/`).
  3. Choose it in the kit menu.

### FretMap page

**FretMap**, a fretboard study tool (the FretMap web app, rebuilt inside the plugin). The key with the small slice of neck, after *Drums*. The whole neck is always on screen; every note is a light on it, coloured by its job: **pink** the root, **amber** the 3rd, **violet** the 5th, **blue** the 7th, **silver** the rest. Hover a note to see its name, interval, string and fret; click it to hear it.

- **Mode keys:** *Chords*, *Scales*, *Arpeggios*, *Name a chord*, *Practice*.
- **Tuning screen:** click it for the instrument (6-, 7-, 8- and 9-string guitar, 4-, 5- and 6-string bass) and the tuning (standard, drop and open tunings, then yours); scroll over it for the next tuning. **Edit** opens the tuning editor: each string a semitone up or down (click its note to hear it), add or remove a low or high string, **Save as** to keep it (`FretMap.json` in the support folder, shared by every instance), **Delete** a saved one. **Lefty** mirrors the neck.
- **Root** keys, and the **chord or scale screen**: click it for the list by family, scroll over it or use the arrows to step. **Labels:** note names or intervals. **Spelling:** flats or sharps. **Neck:** 12 to 27 frets.
- **Chords** (38 types, from triads, power and sus chords to 7ths, 6/9, 9ths, 11ths, 13ths and altered dominants)**:** every playable shape of the chord in this tuning, as small charts under the neck, with fingers and barres. Click a chart to see it on the neck and hear it strummed; **Strum** plays it again. **Fingers** puts finger numbers on the neck, **All notes** shows (faded) every other place the chord's notes live, **Inversions** adds shapes with another note in the bass, **5-fret stretch** allows wider shapes. The panel says how the chord is built and which scales fit over it (click one).
- **Scales** (17, from the pentatonics and the modes to harmonic minor, Phrygian dominant, double harmonic and Hungarian minor) and **Arpeggios:** under the neck, *Whole neck*, *Part* (a fret range), *One string*, *CAGED* (five boxes; needs standard intervals) or *3 per string* (scales of 6 notes or more); the arrows and the screen beside them pick the box, the string or the range. **Play** runs up and back down what is shown. The panels show the steps and intervals, the chords of the key (triads or 7th chords; click one to see its shapes), and what fits what.
- **Name a chord:** click the neck to put one note on each string (beside the nut: an open string; click again to take it off). The screen names the chord, inversions included; the panel lists the other possible names.
- **Practice:** the scale lights up one note per beat of the plugin's own **Click** or **Drums** (the keys in the panel are the same as in the header, and the tempo is the header's), 1, 2, 3 or 4 notes per beat; **Play notes** plays them too, **Restart** goes back to the first note. Pick a CAGED or 3-per-string box to practise one position. The **speed trainer** raises the tempo by a step every few bars up to a top speed (not while the tempo follows REAPER).
- **Sound:** a recorded acoustic guitar (the same as in the Earmap web app), each note in tune in any tuning. Very low bass and very high notes are the nearest recording played slower or faster.
- **Level** (bottom right of the neck): the volume of the notes FretMap plays. They are added to the output like the metronome and the drums, before the limiter.
- Everything on the page is saved with the REAPER project and the app, and new instances start where you last left it.

### TONE3000 page

Browse, sign in and download. See [TONE3000](#tone3000).

### Settings page

- **Appearance:** Dark or Light theme; window size from 75% to 200%.
- **Input:** the guitar's input channel.
- **Amp oversampling:** Off, 2x or 4x. High-gain captures add false notes (aliasing) to high notes and bends; oversampling removes most of them (the starter 5150 at the 24th fret of the high E: 12 dB less at 2x, over 40 dB less at 4x). 2x doubles the amp's CPU and 4x multiplies it by four, so start with 2x; clean amps don't need it. Saved with the project, not with presets; Copycat and captures with an LSTM play as usual.
- **Input calibration:** set *Interface level* to your interface's input level at 0 dBFS, in dBu (see its manual), so captures react like the real amp.
- **Tuner and tempo:** A4 reference, *Mute while tuning*, *Follow host tempo*, and the **Tempo** knob.
- **Metronome:** on/off (always off when the plugin opens), Level, and Accent (a higher click every 2 to 7 beats). The light flashes on every click. In the header, beside the tuner: a screen with the tempo and a dot for each beat of the bar, **Click** (on/off) and **TAP**. Change the tempo on the screen: drag up or down (Shift: fine), scroll, or double-click and type it. While it follows REAPER's tempo the screen says HOST. Right-click the screen for level, accent and *Follow host tempo*.
  - With *Follow host tempo* on and REAPER playing, it clicks on REAPER's beats (accents on its bars); otherwise on its own at the Tempo.
  - In REAPER the click is part of the plugin's output, so it gets recorded if you record the track's output. REAPER's own metronome is usually the better choice there.
  - Right-click it to learn a footswitch.
  - Click **Tap** on the beat. Right-click it to learn a footswitch for it.
- **MIDI devices:** in the standalone app, *Pair Bluetooth MIDI...*.
- **About:** the version, the author's credit, the licence (GNU AGPLv3, no warranty) and what the plugin is built with. Its links open in your web browser: the source code, the licence, [THIRD_PARTY.md](THIRD_PARTY.md) and TONE3000.

## Pedals

Before the amp the pedals are mono; after the cab they are stereo. Any pedal can sit in either zone.

**Up to three of each pedal.** Two overdrives in a row, a delay before the amp and another after the cab, two Copycats with different captures: each copy has its own settings in every scene.
- **+** in the chain lists the pedals not on the board first; the next copy of one already there (*Purr Drive 2*, *Purr Drive 3*) is under *Another copy of a pedal on the board*.
- Slink, Shadow and Tail Chaser: one of each.
- Right-click a pedal > **Duplicate** puts the next copy right after it, with the same settings (and the same capture or room, for Copycat and Alley). Change it from there.
- In REAPER the copies have their own parameters (*Overdrive 2 Drive*, ...), at the end of the list. Tap tempo sets every delay on *Free*.

| Pedal | Type | Controls | Notes |
|---|---|---|---|
| Velvet Paw | Compressor | Sustain, Attack, Level, Blend | |
| Pounce Boost | Boost | Gain (to +20 dB), Tone | clean |
| Purr Drive | Overdrive | Drive, Tone, Level | as a tight boost before a high-gain amp: Drive low, Level up |
| Claw | Distortion | Gain, Tone, Level | |
| Hairball | Fuzz | Fuzz, Tone, Level | |
| Prowl Wah | Wah | Position, Q, Mode, Sensitivity | Expression or Auto (follows your picking) |
| Hush | Gate | Threshold, Release, Hold, Range | listens to the clean guitar, wherever it sits; Hold: how long it stays open after you stop (up it for staccato gaps); Range: how far down it closes (100 dB is silence, 20 to 40 dB only tames the hum) |
| Pride Chorus | Chorus | Rate, Depth, Mix | |
| Rosette | Phaser | Rate, Depth, Feedback, Stages | |
| Whisker | Flanger | Rate, Depth, Feedback, Manual | |
| Tail Swish | Tremolo | Rate, Depth, Wave, Pan | |
| Nine Lives | Vibrato | Rate, Depth | |
| Echo Den | Digital Delay | Time, Sync, Feedback, Mix, Filter, Ping-Pong | trails |
| Scratch Tape | Tape Delay | Time, Sync, Feedback, Mix, Wow, Saturation | trails |
| Savanna | Reverb | Mode, Decay, Pre-Delay, Damping, Mix, Infinite | Room, Hall, Plate, Shimmer (the tail climbs an octave at a time), Spring, Reverse (the reverb swells up backwards; Decay sets the length of each swell), Flerb (a hall through a slow flanger), Echo (repeats a quarter note apart at the tempo; Decay sets how long they last); trails. **Infinite** holds what is ringing for as long as it is on, and you play over it (not stored in scenes; learned to a footswitch, it is on while the footswitch is held down, when the controller sends a message as it comes up: CC 127 then 0, or notes; right-click the mapping > *How the message is read* to make it toggle instead) |
| Stripes | Graphic EQ | 100 Hz to 6.4 kHz (±12 dB), Level | |
| Tiptoe | Volume | Volume | for the expression pedal |
| Litter | Octaver | Oct Down, Oct Up, Dry | tracks single notes down to a low E1, no latency |
| Yowl | Pitch shifter (whammy) | Position, Interval, Mix | heel down = your guitar; toe down = the interval (+2 octaves to −2 octaves) |
| Copycat | NAM capture | Gain, Level | runs a NAM capture of a pedal; its screen shows the capture |
| Alley | Space | Mix, Level | the room your guitar plays in: a room IR (stereo, up to 8 s); trails |
| Slink | Drop tune | Semitones (0 to −12), Mix | the whole guitar tuned down, chords included; put it first, on the clean guitar. Pick attacks come 2 to 6 ms late; at −12 chords get a little grainy |
| Shadow | Stereo doubler | Time (1 to 30 ms), Wander, Lows, Left | one guitar becomes two: one side is a copy a little late that drifts like a second take; below Lows both sides stay the same; Left puts the copy on the left. After the cab, in stereo (on a mono output it does nothing) |
| Tail Chaser | Looper | Level | up to 60 s; one per board; see below |
| Sphinx | Transparent overdrive (after the Klon Centaur) | Gain, Treble, Output | one Gain knob turns the drive up and the clean down (some clean always stays); a clean boost at the bottom |
| Old Tom | Analog delay (after the Deluxe Memory Man) | Delay (30 to 550 ms), Feedback, Blend, Depth, Rate, Square, Sync | repeats darker the longer the delay; Feedback runs away at the top; Rate: Chorus, Medium or Vibrato; Square jumps between two delay times; Sync snaps the delay to the note value nearest the Delay knob at the tempo (a sixteenth to a dotted quarter); trails |
| Snarl | Envelope filter (after the Q-Tron and Mu-Tron III) | Gain, Peak, Mode, Hi, Down, Boost | plays harder, opens further; LP, BP, HP or Mix (band-pass with the dry guitar); Boost drives the filter for the "chewy" sound |
| Meow | Envelope filter (after the Keeley Neutrino) | Gain, Peak, Level, Filter, Hi, Down | an optocoupler's response: smoother, follows loud notes more, and lets go slowly |
| Stalk | Attack and decay swells (after the EHX Attack Decay) | Attack, Decay, Sensitivity, Blend, Volume, Gain, Tone, Poly, Fuzz, Loop | each note fades in over Attack and away over Decay, like tape backwards; Poly: four bands, so a new note in another register swells on its own (notes in the same band share one swell); Fuzz before the swells; Loop: the swell starts again by itself (short times: a tremolo; long ones: a slow pulse) |

- **Trails:** delays, reverb and Alley keep ringing when switched off or when the scene changes.
- **Tail Chaser (looper):**
  - Put it anywhere: before the amp it records your clean guitar (mono), and the loop goes through the amp you choose later; after the cab it records the finished sound in stereo.
  - **One footswitch does it all** (on screen, or one button of your controller):
    - **tap:** record, then play; again to overdub, again to stop overdubbing. From stopped: play from the start;
    - **two quick taps:** stop (right after starting a recording: nothing is kept);
    - **hold for a second:** while playing or overdubbing, undo the last overdub (hold again: redo); when stopped, clear the loop. Holds need a controller that sends a message when you let go (CC 127 then 0, or notes); taps and double taps work with any.
    - A tap while playing waits 0.4 s to know it is not a double tap or a hold, then what you played from the tap on goes into the loop, where you played it.
  - **STOP**, **UNDO** and **CLEAR** buttons for the mouse (they can be learned too).
  - The screen shows what it is doing and the time. Up to 60 s; a tap shorter than 0.05 s records nothing.
  - The loop keeps playing when you change scene (the looper is not part of scenes; Level belongs to the preset).
  - **MIDI:** right-click the footswitch > *Learn MIDI*, then press the controller's button. Those mappings work in every preset. If one press counts as two (some controllers send two messages), right-click the mapping in the MIDI list > *How the message is read* > *Above 0 = on*.
  - The loop is lost if the sample rate changes or the plugin closes; it is never saved.
- **Tempo:** delays set to a note value (Sync) follow the host's tempo when *Follow host tempo* is on, otherwise the Tempo knob. **Tap** sets the tempo, and the time of delays set to *Free*.
- **Expression pedal:** learn it once (see [MIDI foot controllers](#midi-foot-controllers)), then right-click a scene > *Expression pedal controls*. Wah Position, Volume and Whammy Position are at the top; any knob of the chain is in the list.
- **Copycat:**
  - Click its screen: load a `.nam`, find a pedal on TONE3000, or clear it.
  - Or drop a `.nam` file on the pedal.
  - Pedal tones loaded from the TONE3000 page go into it, and it is put on the board for you.
- **Alley:**
  - Click its screen: load a room IR (`.wav`, `.aif`, `.flac`), find a *space* on TONE3000, or clear it.
  - Or drop a file on the pedal.
- **Yowl and Litter** are made for single notes. On chords, Yowl warbles like a hardware whammy, and Litter fades out; to tune chords down, use Slink. Yowl's shifted sound trails your playing by a few milliseconds (about 6 ms on high notes, up to 25 ms on a low E1), as hardware whammies do.
- **Latency:**
  - Overdrive, Distortion and Fuzz are oversampled and add about 3 samples each, only when a scene of the preset uses them.
  - Slink adds 2 ms, only when a scene of the preset uses it.
  - Amp oversampling (Settings) adds 3 to 4 samples.
  - Everything else, Alley included, adds none at 48 kHz.
  - The header shows the total.

## Presets and scenes

- **A preset is a complete rig.** It holds:
  - the pedalboard (which pedals, where, in which order);
  - the files in the amp and cab slots, and in each Copycat and Alley (with their TONE3000 ids, when they came from there);
  - the eight scenes;
  - input gain, output volume, normalisation and tempo.
- **A scene** stores the gate, the amp slot and knobs, the cab slot and filters, every pedal and every copy of a pedal (on/off and all its controls), and the expression pedal's target.
- **SAVE** saves the active scene and the preset. Changing scene discards unsaved changes to the scene you leave.
- **Files:** presets are readable JSON files (`.dsgpreset`):
  - macOS: `~/Library/Application Support/DarkProwler/Presets`
  - Windows: `%APPDATA%\DarkProwler\Presets`
  - Linux: `~/.config/DarkProwler/Presets`
- **Numbers:** each preset has a number, used by Program Change when MIDI selects presets.
- **Missing files:** a preset whose files are missing still loads; those slots show *Missing*. Files that came from TONE3000 download again by themselves when you are signed in.
- **MIDI mappings:** footswitches on knobs and pedal switches belong to the preset you learn them in; scene buttons, preset steps, the tuner, Tap and the expression pedal work in every preset (`Settings.json` in the support folder, one level above `Presets`). See [MIDI foot controllers](#midi-foot-controllers).

### Factory presets

The plugin installs these into the preset folder the first time it opens, and it never changes a preset of yours:

- A factory preset you never changed moves on with the versions: 1.2.0 replaces presets 1 to 7 of earlier versions with the A2 ones below.
- One you changed (a knob, a tone, a name, a footswitch learned in it) is yours and stays as it is. The new one goes beside it, as for example *Classic Rock A2*, with the next free number.
- One you deleted stays deleted.

| # | Preset | Scenes | Tones (TONE3000, by their creators) |
|---|---|---|---|
| 0 | Starter Rig | Distortion, Clean, Ambient Clean, Crunch, Chime, Lead, Funk (Meow), Swells (Stalk, Old Tom) | the [starter tones](#starter-tones) (no TONE3000 needed) |
| 1 | Modern Metal 8-String | Rhythm, Chug, Lead, Clean, Ambient Clean, Heavy Ambient (Shadow), Crunch, Atmos Lead | EVH 5150 Stealth, red and blue channels (jpisoutoftune), 90s Mesa Dual Rectifier with an 808 (Mad Hatter Amp Lab), Roland JC-120 (TONE3000) |
| 2 | Modern Metal 6-String | the same, voiced for a 6-string in drop tunings | Peavey 5150 Block Letter, boosted, Friedman BE-100 and Two-Rock SSS (AmalgamAudio), EVH 5150 Stealth, green channel with an SD-1 (jpisoutoftune) |
| 3 | Classic Rock | Crunch, Lead, Clean, Jangle, Rhythm Boost, Solo Echo | 1967 Marshall JTM-100, 1975 Marshall JMP 2203 and 1964 Vox AC30 Top Boost (AmalgamAudio), 1977 Fender Super Reverb (TONE3000) |
| 4 | Hard Rock | Rhythm, Lead, Clean, Jubilee, Wah Solo (expression pedal on the wah), Big Rhythm (Shadow) | Marshall JCM800 with a 1960 V30 (flaviospanker), Friedman BE-100 and 1987 Marshall Silver Jubilee (AmalgamAudio), Fender '65 Deluxe Reverb reissue (gindabestari) |
| 5 | Blues | Clean Blues, Edge, Lead (Sphinx), Two-Rock, Slapback, Trem Clean | 1957 Fender Tweed Bassman, 1965 Fender Super Reverb and Two-Rock SSS (AmalgamAudio), Fender '65 Deluxe Reverb reissue (gindabestari) |
| 6 | Funk Machine | Quack (Meow), Chewy (Snarl, Boost and Down), Thump, Phase Funk, Sphinx Crunch, Dirty Funk, Wah Lead, Slap Clean (Old Tom) | 1977 Fender Super Reverb and Roland JC-120 (TONE3000), 1964 Vox AC30 Top Boost and 1967 Marshall JTM-100 (AmalgamAudio) |
| 7 | Dream Machine | Swell Pad (Stalk), Backwards (Savanna Reverse), Flerb, Old Tom, Poly Clouds (Stalk Poly, Shimmer), Violin Fuzz, Pulse (Stalk Loop, Echo), Sphinx Lead | Two-Rock SSS and 1987 Marshall Silver Jubilee (AmalgamAudio), Roland JC-120 (TONE3000), 1994 Matchless C-30 (SIGNAL THEORY AUDIO) |
| 8 | A2 High Gain | Recto Rhythm, 5150 Chug, Satan, Down a Tone and Down Two Tones (Slink), Wide Rhythm (Shadow), Lead, Glass Clean | Mesa Dual Rectifier Rev F with an OD808 (AmalgamAudio), Peavey 5150 with a Maxon into a Mesa 4x12 (jpisoutoftune), Randall Satan 50 (olaenglund), Roland JC-120 (TONE3000) |
| 9 | A2 Rock | 800 Crunch, 2203 Lead, AC30 Chime, Super Edge, Half Step Down (Slink), Two Guitars (Shadow), Surf Trem, Solo Echo | Marshall JCM800 with a 1960 V30 (flaviospanker), 1975 Marshall JMP 2203, 1964 Vox AC30 Top Boost and 1965 Fender Super Reverb (AmalgamAudio) |
| 10 | A2 Cleans | Boutique, Deluxe Spring, Super Country, Jazz Chorus, Pushed (Sphinx), Wide Clean (Shadow), Trem Ballad, Ambient | Two-Rock SSS (AmalgamAudio), Fender '65 Deluxe Reverb reissue (gindabestari), 1977 Fender Super Reverb and Roland JC-120 (TONE3000) |

Presets 1 to 10 use some of TONE3000's most downloaded A2 captures (1 January 2027). Each is a whole rig, cab and microphones included, so the cab is off in their scenes (its high and low cuts still work). A preset's number moves up if one of yours already uses it.

Factory presets name their TONE3000 tones and models, and hold no file paths, so they work on any computer:
- a tone already in your TONE3000 library plays at once;
- any other tone shows as *Missing* and downloads by itself once you are signed in to TONE3000 (TONE3000 page > *Connect...*).

The scenes of one amp are levelled to within about 1 dB of each other, with leads about 1.5 dB above. Different amps are matched by the loudness in their captures. Set the overall level with Output.

## TONE3000

Amps, cabs, pedals and spaces come from [TONE3000](https://www.tone3000.com). Powered by TONE3000.

- **Connect:** TONE3000 page > *Connect...* opens tone3000.com in your browser; sign in there (a free account works). The standalone app and each host sign in once; the login is kept in a private file in the support folder. *Disconnect* deletes it.
- **Browse:**
  1. Choose the type at the top (Amps, Amps + cab, Cabs, Pedals, Spaces).
  2. Click *Browse TONE3000...* (or the **T3K** button of a slot, or *Find ... on TONE3000* on the Copycat's or Alley's screen) to open the catalogue in your browser, already filtered.
  3. Pick a tone, come back, choose a model and click *Download and load*.
- **Your lists:** favorites, created, downloaded, trending and latest, with each tone's creator and licence.
- **Downloaded models** live in the `TONE3000` folder inside the support folder. If a tone became private or was deleted, the slot offers *Find* to let TONE3000 suggest a replacement.
- Without internet, the plugin keeps playing whatever is on disk.
- **Building it yourself:** the plugin needs a TONE3000 publishable key (`t3k_pub_...`, from tone3000.com > Settings > API Keys). Copy `.env.example` to `.env`, put the key in it and rebuild. Never use the secret key (`t3k_cs_...`).

## MIDI foot controllers

Any controller works: the plugin learns what it sends (Program Change, Control Change or notes, on any channel).

- **Default:** Program Change 0 to 7 selects scenes 1 to 8. In the MIDI panel (Presets page) you can make Program Change select presets instead, and count programs from 1.
- **MIDI Learn:**
  1. Right-click a knob, a switch, a pedal control, a scene, **Tap**, or the drums' **Start** or **Fill**, and choose *Learn MIDI*.
  2. Press the footswitch.
  3. Right-click again to choose how the message is read (every message; above 0 = on; toggle on every message; toggle on press) or to remove it.
- **Expression pedal** (for example plugged into the Chocolate):
  1. Presets page > **Expression pedal...** > *Learn MIDI*, then rock the pedal from heel to toe a couple of times. (Also in a scene's right-click menu > *Expression pedal controls*.) Learning a pedal or a knob waits for a controller that has sent three different values, so a footswitch (which only ever sends two) is never taken by mistake.
  2. That is all: every scene starts on **Auto**, where the pedal moves the foot pedal that is on in that scene (Prowl Wah, Yowl or Tiptoe; the first in the chain if several are on). Switch the wah on in one scene and the whammy in another, and the pedal follows as you change scenes, or as you stomp them on and off.
  3. To choose yourself: right-click a scene > *Expression pedal controls* > any knob, or *None*. *Use this scene's choice in every scene* copies it to all eight.
  - The wah follows the pedal only with its Mode on *Expression* (on *Auto* it follows your picking).
  4. If the pedal does not sweep the whole range (the MIDI monitor on the Presets page shows, say, 0 to 53 instead of 0 to 127), or heel and toe are the wrong way round: **Expression pedal...** > *Calibrate heel and toe...*. Rock it heel down and press *Set heel*, then toe down and press *Set toe*: its travel now moves the whole range. *Reset to 0-127* undoes it; learning the pedal again also starts over. Calibrate first and fix what you can on the controller: a pedal that sends only a handful of values still moves in steps.
  - The treadle stays where your foot left it when the scene changes, and moving it does not mark the scene as changed.
  - Right-clicking the wah's treadle and learning it also works, but then it moves the wah in every scene and nothing else.
- **Which presets a footswitch works in:**
  - learned on a knob or a pedal switch: **this preset only**. Another preset can use the same footswitch for something else. It is written to the preset file at once (your other unsaved changes stay unsaved);
  - learned on a scene, *Next/Previous preset*, the tuner, **Tap**, the drums' **Start** and **Fill**, the looper or the expression pedal: **every preset**, so you can always step to the next preset;
  - the MIDI list on the Presets page says which: *this preset* or *all presets*. Right-click a knob or switch mapping > *Only in this preset* to change it;
  - **Copy to presets...** gives other presets (one, or all of them) this preset's own mappings, replacing theirs. *Save as* keeps them in the new preset.
- **MIDI monitor:** if nothing happens, look at the monitor on the Presets page. It shows what really arrives.
- **Standalone:** every MIDI input opens automatically, including devices that connect later. For Bluetooth, use *Pair Bluetooth MIDI...* in Settings. On macOS you can also pair in Audio MIDI Setup > Window > Show MIDI Studio > Configure Bluetooth (not in System Settings > Bluetooth).

### M-Vave Chocolate

- Pick the mode in M-Vave's **CubeSuite** app. Mode numbers differ between models and sources, so trust the pedal's display and the MIDI monitor.
- **Standalone or AU:** *Program Change* mode works with the defaults (A to D = scenes 1 to 4; the E and F combinations change banks).
- **VST3 (REAPER):**
  1. Hosts do not pass Program Change to VST3 plugins, so use a *Control Change* mode.
  2. Learn each footswitch on a scene with right-click > *Learn MIDI*.
  3. If a footswitch sends 127 on press and 0 on release, choose *Toggle on press* (or *Every message* for scene buttons), so the release does nothing.
- Some modes send group-change messages on the E and F combinations. The MIDI monitor shows them; they do nothing unless you learn them.

## In REAPER

### Plugin and guitar track

1. REAPER > Settings > Plug-ins > VST: make sure the VST3 folder is listed, then *Re-scan*. The plugin appears as **VST3: Dark Prowler** (and **AU: Dark Prowler** on macOS).
2. Settings > Audio > Device: your interface, *Request sample rate* 48000, *Request block size* 128.
3. Insert a track, add the plugin, set the track's input to **Input: Mono** on your guitar channel, record-arm it and keep monitoring on.

### The foot controller (a REAPER track records either audio or MIDI, so the controller needs its own track)

1. Settings > Audio > MIDI Devices: right-click the controller, *Enable input*.
2. Insert a second track. Set its input to **Input: MIDI** > your controller > *All channels*; record-arm it with monitoring on.
3. On that track, click *Route* > *Add new send* > the guitar track. Set the send to **MIDI only**.
4. Press a footswitch: the plugin's MIDI monitor shows the message.
5. **Alternative (no second track):** REAPER's own Learn on the plugin's **Scene** parameter: plugin window > *Param* > *Learn*, press the footswitch, and use *Toggle* mode if the footswitch sends press and release.

### Projects

The project saves the whole rig: the preset, the scene, every knob and the files in the slots. Reopening it gives the same sound, as long as the files are still there. Missing TONE3000 files download again by themselves.

## Troubleshooting

| Problem | What to check |
|---|---|
| No sound | **Guitar on** in Settings (the right input?); the input meter moves?; the **Tuner** is not on (it mutes); the track is armed with monitoring; the amp slot has a capture; Output is not at minimum |
| Sound only on one side, or the guitar in both input channels | Settings > Input > Guitar on: Input 1 or Input 2, not both |
| Crackles or dropouts | Raise the buffer (128 to 256); the CPU in the header; each NAM capture costs a few percent, and A2 or "lite" captures cost much less; Settings > *Amp oversampling* off or 2x |
| A slot says *Missing* | The file moved or was deleted. Load it again, or sign in to TONE3000 so it downloads again |
| *Could not load* on a slot | The file is not a NAM capture (`.nam`) or an IR (`.wav`, `.aif`, `.flac`); the message says why |
| Footswitch does nothing | The MIDI monitor (Presets page): nothing there? In REAPER, see the MIDI send steps above; in VST3, use Control Change, not Program Change |
| Scene changes back on release | Right-click the scene > the mapping > *Toggle on press* or *Every message* |
| *Invalid audio was silenced* in the header | A capture or pedal produced invalid audio; the plugin muted it and reloaded the capture. If it repeats with one capture, try another |
| TONE3000 page cannot connect | Internet; the browser sign-in finished; *Disconnect* and *Connect...* again. Windows: allow the app through the firewall if asked (the sign-in returns to the plugin on 127.0.0.1) |
| The plugin is not in REAPER | *Re-scan* (Settings > Plug-ins > VST). macOS AU: run `killall -9 AudioComponentRegistrar` and restart REAPER |
| Windows: "unknown publisher" | The build is not signed: *More info* > *Run anyway* |

## Moving to a new computer

Everything you made or downloaded lives in one folder, the **support folder**:
- macOS: `~/Library/Application Support/DarkProwler` (in Finder: Go > Go to Folder..., then paste that path);
- Windows: `%APPDATA%\DarkProwler`;
- Linux: `~/.config/DarkProwler`.

It holds your presets (`Presets`), MIDI mappings and settings (`Settings.json`), the interface size, theme and folded bars (`Interface.json`), the app's audio settings (`DarkProwler.settings`), your drum patterns (`DrumPatterns.json`), your FretMap tunings and choices (`FretMap.json`), the recorded drum kits (`DrumKits`) and the models downloaded from TONE3000 (`TONE3000`).

1. Close the app and REAPER on the old computer.
2. Copy the whole `DarkProwler` folder to an external drive (or let Apple's Migration Assistant move it with everything else).
3. On the new computer, run the installer (`DarkProwler-<version>-macOS.pkg`, see [Install](#install)), then put the folder in the same place.
4. Open the app. If TONE3000 asks you to sign in again, do so; a model that is missing downloads again by itself.
- REAPER projects keep the plugin's settings inside the project file: copy your projects as usual.
- Amp captures, IRs and pedal captures you load by hand from another folder (for example Downloads) are copied into `Imported` in the support folder and used from there, so they move with it. The originals stay where they were. Presets made before this are gathered the same way when the app or the plugin starts (macOS may ask once whether the app may open your Downloads folder: allow it).

## Building from source

### macOS

You need an Apple Silicon Mac, the Xcode Command Line Tools, CMake 3.24 or newer and Git. The full check also needs [pluginval](https://github.com/Tracktion/pluginval) 1.0.4 in `/Applications`.

```sh
git clone --recurse-submodules https://github.com/Datharniel/guitar-gear.git
cd guitar-gear
scripts/check.sh            # build, unit tests, CPU benchmark, pluginval (VST3 + AU) and auval
scripts/check.sh --quick    # build and unit tests only
scripts/make-installer.sh   # build, then build/installer/DarkProwler-<version>-macOS.pkg
```

On GitHub, every push and pull request runs the unit tests on Linux (`.github/workflows/tests.yml`).

### Windows

On GitHub: **Actions > Windows build > Run workflow**. It builds the VST3 and the Standalone app with Visual Studio 2022, runs the unit tests and pluginval, makes the installer with Inno Setup 6 (`installer/windows/DarkProwler.iss`), and attaches the installer and a zip to the run.

To enable TONE3000 in that build, add the publishable key as a repository secret named `T3K_PUBLISHABLE_KEY`.

On a Windows PC:

```sh
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target DarkProwler_VST3 DarkProwler_Standalone
```

### Linux

On GitHub: **Actions > Linux build > Run workflow** (`.github/workflows/linux.yml`, Ubuntu 24.04). It builds the VST3 and the Standalone app, runs the unit tests and pluginval, and attaches `DarkProwler-<version>-Linux-x86_64.tar.gz` (`scripts/make-linux-package.sh`, with `installer/linux/install.sh`) to the run. The same secrets as the Windows build.

On a Linux PC (the packages are listed in `linux.yml`; libcurl gives JUCE HTTPS for TONE3000 and the drum kits):

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target DarkProwler_VST3 DarkProwler_Standalone
scripts/make-linux-package.sh
```

### Documentation for developers

- The code layout, conventions and the real-time rules are described in the source files themselves; start with `src/plugin/PluginProcessor.h` and `CMakeLists.txt`.
- `external/dark-common` is code shared with the other Dark apps (the pedals, all but Copycat and Alley, with their DSP blocks and their controls, and the pedalboard that runs them; the tuner, `Biquad`, the MIDI footswitch handling (MidiEvent, MidiSource, the switch modes, the expression pedal's calibration), the footswitch names Dark Pride reads from Settings.json (`dark::prowler`), OutputGuard, TapTempo, SpscQueue and the support folder's location), so a fix in one app is a fix in all. Fix it there, with a test in its `tests/` (they run in `dsg_tests`), push it, then here `git -C external/dark-common pull origin main` and commit the submodule. A change to a pedal changes Dark Prowler's sound and saved projects: keep the IDs, their order and ranges, and compare `dsg_render` output before and after.

## Credits and licences

Dark Prowler is made by Daniel Andrade (Datharniel), Copyright © 2026. It is free software under the GNU Affero General Public License v3 ([LICENSE.md](LICENSE.md)), with two additional terms in [NOTICE.md](NOTICE.md): copies and modified versions must keep the credit "Dark Prowler by Daniel Andrade (Datharniel)" with a link to this repository, and modified versions must say that they are modified.

You may use, share and change it for free. Whoever shares a build, even for money, must also offer its complete source code under the same licence. To use the code in a closed-source or commercial product instead, ask for a commercial licence (see [NOTICE.md](NOTICE.md)).

Built with JUCE (AGPLv3), NeuralAmpModelerCore, Eigen, nlohmann/json, AudioDSPTools, TONE3000's NAM A2 Engine and parts of its plugin (Slink, Shadow), Signalsmith Stretch and Linear, and the Inter and Metal Mania typefaces. See [THIRD_PARTY.md](THIRD_PARTY.md) for every licence and what it requires.

Giving a build to anyone is distribution. Because of JUCE's AGPLv3, whoever gets a build may ask for its complete source code.

The starter tones: amp captures by Tim R, Phillipe P and Helga B from the NAM_models collection (GPL v3), and speaker IRs by Adventure Kid, www.adventurekid.se (CC BY 4.0); see [assets/starter/CREDITS.md](assets/starter/CREDITS.md).

Powered by [TONE3000](https://www.tone3000.com): browsing and downloads use each player's own TONE3000 account. Every tone from TONE3000 belongs to its creator, under the licence shown with it. The pedals, the amp, the cab and the artwork are our own designs.
