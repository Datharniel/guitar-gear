#!/bin/sh
# Removes Dark Prowler's plugin and app. Your presets, settings and tones in ~/.config/DarkProwler stay.
set -eu

data="${XDG_DATA_HOME:-$HOME/.local/share}"

rm -rf "$HOME/.vst3/DarkProwler.vst3" "$data/DarkProwler"
rm -f "$HOME/.local/bin/DarkProwler" "$data/applications/darkprowler.desktop"
command -v update-desktop-database > /dev/null 2>&1 && update-desktop-database "$data/applications" > /dev/null 2>&1 || true

echo "Dark Prowler removed. Your files are still in ~/.config/DarkProwler (delete that folder to remove them too)."
