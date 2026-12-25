#!/usr/bin/env bash
# Runs pluginval on a VST3 for the Linux build, at strictness 10.
#
#   scripts/pluginval-linux.sh <pluginval> <plugin.vst3>
#
# pluginval 1.0.4 sometimes crashes by itself while it closes a plugin on Linux: its JUCE (8.0.3) can use the
# run loop's event handlers after they are freed (fixed in JUCE 9). About 1 start in 60, whatever our version.
# So one crash is forgiven, by running everything once more, but only a segmentation fault after the last test
# ended with no failure. Anything else fails the build: a failed test, a crash during the tests, a second crash.
set -uo pipefail

pluginval="$1"
plugin="$2"
log="$(mktemp)"
trap 'rm -f "$log"' EXIT

validate()
{
    "$pluginval" --strictness-level 10 --timeout-ms 120000 --output-dir pluginval-logs --validate "$plugin" 2>&1 | tee "$log"
    return "${PIPESTATUS[0]}"
}

crashed_while_closing()
{
    [[ "$1" -eq 139 ]] \
        && grep -q "Completed tests in pluginval / Fuzz parameters" "$log" \
        && ! grep -qE "FAILED|!!! Test .* failed" "$log"
}

validate
status=$?

if crashed_while_closing "$status"; then
    echo "::warning::pluginval crashed while closing, after every test had passed (its own bug on Linux): running it once more."
    validate
    status=$?
fi

exit "$status"
