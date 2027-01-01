#!/bin/bash
# Installs the app in a running Android emulator, opens it five times, touches it, and keeps screenshots and the log
# (used by .github/workflows/android.yml).
#   scripts/android-emulator.sh <app.apk> <output folder> <activity's package>
set -uo pipefail
apk="$1"; out="$2"; package="$3"
mkdir -p "$out"

shot() { adb exec-out screencap -p > "$out/$1.png"; }
failed() {
    echo "--- FAILED: $1"
    shot failed
    adb logcat -d -b crash | tail -80
    adb logcat -d | grep -iE "juce|prowler|oboe|AndroidRuntime" | tail -60
    exit 1
}
running() { [ -n "$(adb shell pidof "$package" | tr -d '\r')" ]; }
open() { adb shell am start -W -n "$package/android.app.Activity" | grep -E 'Status|TotalTime'; }

adb install -g "$apk" || exit 1
adb logcat -c
adb shell settings put global window_animation_scale 0
adb shell settings put secure immersive_mode_confirmations confirmed
open
sleep 40
running || failed "first launch"
shot 1-rig
size="$(adb shell wm size | grep -oE '[0-9]+x[0-9]+' | tail -1)"
echo "Screen: $size, density $(adb shell wm density | grep -oE '[0-9]+' | tail -1)"
adb shell dumpsys window displays | grep -oE 'mCurrentFocus=.*' | head -1

# In landscape the width is the longer side. The places are fractions of the screen.
short="${size%x*}"; long="${size#*x}"
at() { echo "$(python3 -c "print(round($1 * $long), round($2 * $short))")"; }

tap() { adb shell input tap $(at "$1" "$2"); sleep "${3:-3}"; }
hold() { local p; p="$(at "$1" "$2")"; adb shell input swipe $p $p 1000; sleep 3; }

# With the "input is muted" bar at the top, as the emulator has only a microphone and a speaker.
page=0.256
hold 0.24 0.34; shot 2-scene-held       # a scene, held: its menu
tap 0.97 0.90                           # anywhere else closes it
tap 0.24 0.34; shot 3-clean             # the same scene, tapped
tap 0.155 0.46; shot 4-pedals           # a pedal in the chain: the board
tap 0.285 $page; shot 5-fretmap
adb shell input swipe $(at 0.5 0.95) $(at 0.5 0.45) 400; sleep 2; shot 6-fretmap-scrolled
tap 0.205 $page; shot 7-drums
tap 0.45 $page; shot 8-tone3000
tap 0.525 $page; shot 9-settings
tap 0.25 0.45; shot 10-settings-tapped  # Audio settings
tap 0.97 0.90
tap 0.365 $page; shot 11-presets
running || failed "touching it"
tap 0.12 $page

for round in 2 3 4 5; do
    adb shell input keyevent KEYCODE_HOME; sleep 2
    open; sleep 5
    running || failed "coming back ($round)"
    adb shell am force-stop "$package"; sleep 1
    open; sleep 12
    running || failed "launch $round"
done

shot 12-last
adb shell run-as "$package" true 2>/dev/null
adb logcat -d -b crash > "$out/crash.txt"
grep -q "$package" "$out/crash.txt" && failed "a crash in the log"
adb shell dumpsys media.audio_flinger 2>/dev/null | grep -iE "prowler|FastTrack|underrun" | head -5
echo "--- Opened five times, still running"
