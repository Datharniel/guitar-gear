# Dark Prowler on the iPad

The same engine, pedals, presets and pages as on the computer, in an app for iPadOS 15 or later. The app also carries an AUv3, so hosts such as AUM and GarageBand can load it as an effect. It is new: treat it as a test version.

## Put it on your iPad

You need a Mac with Xcode (free, from the App Store), CMake 3.24 or newer, and an Apple account. A free account works: the app then opens for 7 days, and building again renews it.

1. Xcode > Settings > Accounts: add your Apple account.
2. Find your team ID, 10 letters and digits. In Terminal, `defaults read com.apple.dt.Xcode IDEProvisioningTeams | grep teamID` usually shows it once Xcode knows the account.
3. For TONE3000, put the publishable key in `.env` (see the README). Without it everything else works.
4. `scripts/build-ipad.sh <team id>` makes the project and opens it in Xcode.
5. Connect the iPad with its cable and tap **Trust**. On the iPad, turn on Settings > Privacy & Security > **Developer Mode** (it restarts).
6. In Xcode, choose the scheme **DarkProwler_Standalone** and your iPad at the top, set the scheme's build configuration to **Release** (Product > Scheme > Edit Scheme > Run: a Debug build is too slow to play through), and press **Run**.
7. The first time, the iPad asks you to trust the developer: Settings > General > VPN & Device Management.

## Connect the guitar

- Use an audio interface. iPads with USB-C (iPad 10 and later) take a class-compliant one directly. iPads with Lightning (iPad 9 and earlier) need Apple's Lightning to USB 3 Camera Adapter, with the charger connected if the interface draws its power from the iPad.
- Use headphones or the interface's outputs. With only the built-in microphone and speaker the app starts muted, or it would howl; a bar at the top says so.
- Settings > **Audio settings...** has the sample rate and buffer size.

## What is different from the computer

- **Touch and hold** is the right-click: MIDI Learn, a scene's menu, a pedal's menu. The looper's footswitch keeps its own hold (undo, clear), so it has no menu by touch.
- **Files:** the presets, tones and drum kits are in the Files app, On My iPad > Dark Prowler. Copy presets from the Mac's support folder into `Presets` there, and the folders their tones are in (`Imported`, `TONE3000`) next to it.
- **TONE3000** signs in through Safari: when it says you can go back, return to the app yourself.
- **The AUv3** has its own presets and tones (iPadOS keeps them apart from the app's), and TONE3000 can only be connected in the app.
- Drum kits over 4 GB cannot be unpacked on the iPad.

## For developers

`cmake -S . -B build-ipad -G Xcode -DCMAKE_SYSTEM_NAME=iOS` (add `-DCMAKE_OSX_SYSROOT=iphonesimulator` for the simulator). `.github/workflows/ipad.yml` builds both without signing and opens the app in a simulator. What differs from the desktop is in `src/plugin/Platform.cpp`, `src/ui/LongPress.cpp`, `src/plugin/IpadAudioRoute.mm`, `src/plugin/StandaloneApp.cpp` and `CMakeLists.txt` (`DSG_IPAD`).
