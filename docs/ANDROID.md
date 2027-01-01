# Dark Prowler on Android

The same engine, pedals, presets and pages as on the computer, for phones and tablets with Android 8 or later (64-bit). It is new: treat it as a test version.

## Install

1. On the phone, open [the test APK](https://github.com/Datharniel/guitar-gear/raw/android-test/DarkProwler-test.apk).
2. Android asks to allow installing from your browser: allow it, go back and tap **Install**.
3. Open it and allow the microphone: that is how Android calls every audio input, an interface included.

A test build installs as its own app and later test builds update it. Its signing key is public (`android/test-key.jks`), so only install test builds from this repository.

## Connect the guitar

- Use a USB audio interface that needs no driver (class-compliant), with a USB-C cable or adapter. One that draws a lot of power may need its own supply or a powered hub.
- Dark Prowler moves to the interface when you plug it in, with its first two inputs. Settings > **Guitar on** chooses between them.
- Use headphones in the interface, or its outputs. Not Bluetooth: it is always late. With only the phone's own microphone and speaker the app starts muted, or it would howl; a bar at the top says so.
- Settings > **Audio settings...** has the buffer size. It starts small, and grows by itself if the phone cannot keep up.

## What is different from the computer

- **Touch and hold** is the right-click: MIDI Learn, a scene's menu, a pedal's menu. The looper's footswitch keeps its own hold (undo, clear), so it has no menu by touch.
- **On a phone** the scenes show on the Rig page only, and Presets, FretMap and Settings scroll. Fold the bars you do not need with the keys at their right end.
- **Presets:** *Add a file...* copies a `.dsgpreset` in. The tones it uses have to be loaded on the phone as well.
- **TONE3000** signs in through the browser: when it says you can go back, return to the app yourself.
- The sound stops when the app goes to the background.
- There is no plugin version: Android has no common plugin format.
- Drum kits over 4 GB cannot be unpacked.

## Build it

`scripts/build-android.sh` makes `build-android/DarkProwler.apk` with the Android SDK, without Android Studio or Gradle; its first lines say what it needs and how to sign with your own key. `.github/workflows/android.yml` does it on GitHub, runs the app in an emulator and puts the APK on the branch `android-test`. What differs from the desktop is in `android/`, `src/plugin/AndroidAudio.cpp`, `src/plugin/Platform.cpp`, `src/ui/LongPress.cpp`, `src/plugin/StandaloneApp.cpp` and `CMakeLists.txt` (`DSG_ANDROID`).
