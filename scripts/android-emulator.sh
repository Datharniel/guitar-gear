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
    adb logcat -d -b events | grep -E "wm_(relaunch|destroy|finish)" | tail -8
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
tap 0.345 0.45; shot 10-audio-settings
tap 0.97 0.90
tap 0.365 $page; shot 11-presets
adb shell input swipe $(at 0.75 0.9) $(at 0.75 0.3) 400; sleep 2
adb shell input swipe $(at 0.75 0.9) $(at 0.75 0.3) 400; sleep 2; shot 12-presets-scrolled
# Add a file...: pick one in Android's own file picker. This one is no preset, and the page has to say so by name.
echo "not a preset" > "$out/Picked by hand.dsgpreset"
adb push "$out/Picked by hand.dsgpreset" "/sdcard/Download/Picked by hand.dsgpreset" > /dev/null
adb shell am broadcast -a android.intent.action.MEDIA_SCANNER_SCAN_FILE -d file:///sdcard/Download > /dev/null
tap 0.332 0.90 6; shot 13-file-picker
adb shell dumpsys window displays | grep -oE 'mCurrentFocus=.*' | head -1
place() { # the middle of the first thing on the screen with this text
    adb shell uiautomator dump /sdcard/ui.xml > /dev/null 2>&1
    adb exec-out cat /sdcard/ui.xml | python3 -c "
import re, sys
m = re.search(r'text=\"[^\"]*' + re.escape(sys.argv[1]) + r'[^\"]*\"[^>]*bounds=\"\[(\d+),(\d+)\]\[(\d+),(\d+)\]\"', sys.stdin.read())
print((int(m[1]) + int(m[3])) // 2, (int(m[2]) + int(m[4])) // 2) if m else None" "$1"
}
at_file="$(place 'Picked by hand')"
if [ -n "$at_file" ] && [ "$at_file" != None ]; then
    adb shell input tap $at_file; sleep 5; shot 13b-file-picked
    echo "Picked the file at $at_file"
else
    echo "The file is not on the picker's first page"
    adb shell input keyevent KEYCODE_BACK; sleep 4
fi
running || failed "touching it"
tap 0.12 $page

# What a phone changes by itself while the app is open: none of it may close the app.
change() { echo "Changing: $*"; adb shell "$@" > /dev/null; sleep 4; running || failed "$*"; }
change cmd uimode night yes
change cmd uimode night no
change settings put system font_scale 1.15
change settings put system font_scale 1.0
change settings put secure theme_customization_overlay_packages "'{\"android.theme.customization.system_palette\":\"B40000\",\"android.theme.customization.accent_color\":\"B40000\",\"android.theme.customization.color_source\":\"preset\"}'"
change wm density 480
change wm density reset
sleep 6
adb logcat -d -b events | grep -E "wm_relaunch" | grep "$package" && failed "its activity was made again"

for round in 2 3 4 5; do
    adb shell input keyevent KEYCODE_HOME; sleep 2
    open; sleep 5
    running || failed "coming back ($round)"
    adb shell am force-stop "$package"; sleep 1
    open; sleep 12
    running || failed "launch $round"
done

shot 14-last
adb shell run-as "$package" true 2>/dev/null
adb logcat -d -b crash > "$out/crash.txt"
grep -q "$package" "$out/crash.txt" && failed "a crash in the log"
adb shell dumpsys media.audio_flinger 2>/dev/null | grep -iE "prowler|FastTrack|underrun" | head -5
echo "--- Opened five times, still running"
