#!/bin/bash
# Opens a simulator build of the iPad app in an iPad simulator and checks that it stays open and shows its interface
# (used by .github/workflows/ipad.yml; works on any Mac with Xcode).
#   scripts/ipad-simulator.sh <DarkProwler.app> <output folder>
set -uo pipefail
app="$1"; out="$2"; id=com.datharniel.darkprowler
mkdir -p "$out"

runtime="$(xcrun simctl list runtimes | grep -o 'com.apple.CoreSimulator.SimRuntime.iOS[^ ]*' | tail -1)"
device=""
# The iPad 9 (1080 x 810 points, the smallest screen), or the next one this iPadOS still runs on.
for name in "iPad (9th generation)" "iPad (8th generation)" "iPad (10th generation)" "iPad (A16)"; do
    device="$(xcrun simctl create darkprowler "$name" "$runtime" 2>/dev/null)" && { echo "Simulator: $name, $runtime"; break; }
done
[ -n "$device" ] || { echo "No iPad simulator for $runtime"; exit 1; }

xcrun simctl boot "$device"
xcrun simctl bootstatus "$device" -b > "$out/boot.txt"
xcrun simctl install "$device" "$app" || exit 1
xcrun simctl privacy "$device" grant microphone "$id"
xcrun simctl launch --console-pty "$device" "$id" > "$out/console.txt" 2>&1 &
sleep 60
xcrun simctl io "$device" screenshot "$out/rig.png" 2>/dev/null

echo "--- What the app printed"; head -c 4000 "$out/console.txt"
echo "--- Its files"
data="$(xcrun simctl get_app_container "$device" "$id" data)"
(cd "$data" && find Documents Library -maxdepth 3 | sort | head -60) | tee "$out/files.txt"
echo "--- Text on the screen"
swift "$(dirname "$0")/screen-text.swift" "$out/rig.png" | tee "$out/screen.txt"

failed() {
    echo "--- NOT RUNNING ($1)"
    for report in $(ls -t ~/Library/Logs/DiagnosticReports/DarkProwler* 2>/dev/null | head -1); do
        cp "$report" "$out/"
        python3 "$(dirname "$0")/crash-summary.py" "$report"
    done
    xcrun simctl spawn "$device" log show --last 3m --style compact --predicate 'process == "DarkProwler" OR eventMessage CONTAINS "darkprowler"' 2>/dev/null \
        | grep -iE 'error|fault|crash|terminat|exception|exit|denied' | tail -40 | cut -c1-400
    exit 1
}
running() { xcrun simctl spawn "$device" launchctl list | grep -q "$id"; }

running || failed "first launch"

# Closed and opened again, which also brings back what it saved.
for round in 2 3 4 5; do
    xcrun simctl terminate "$device" "$id"
    sleep 3
    /usr/bin/time -p xcrun simctl launch "$device" "$id"
    sleep 15
    running || failed "launch $round"
done

echo "--- Still open after five launches"
ls ~/Library/Logs/DiagnosticReports/DarkProwler* 2>/dev/null && failed "a crash report"
grep -q "Presets" "$out/screen.txt" || { echo "The interface is not on the screen"; exit 1; }
