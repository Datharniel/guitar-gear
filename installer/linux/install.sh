#!/bin/sh
# Dark Prowler for Linux: installs the VST3 and the standalone app into your home folder (no root needed).
#   ./install.sh
# Run it again to update. ./uninstall.sh removes it (your presets and tones stay in ~/.config/DarkProwler).
set -eu

here="$(cd "$(dirname "$0")" && pwd)"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
app_dir="$data/DarkProwler"
bin_dir="$HOME/.local/bin"
vst3_dir="$HOME/.vst3"

echo "Installing Dark Prowler..."

# The plugin: ~/.vst3 is where Linux hosts (REAPER, Bitwig, Ardour, Carla) look for VST3 plugins.
mkdir -p "$vst3_dir"
rm -rf "$vst3_dir/DarkProwler.vst3"
cp -R "$here/DarkProwler.vst3" "$vst3_dir/"
echo "  VST3:       $vst3_dir/DarkProwler.vst3"

# The standalone app, with a command in ~/.local/bin and an entry in the applications menu.
mkdir -p "$app_dir" "$bin_dir" "$data/applications"
cp "$here/DarkProwler" "$app_dir/DarkProwler"
cp "$here/DarkProwler.png" "$app_dir/DarkProwler.png"
chmod 755 "$app_dir/DarkProwler"
ln -sf "$app_dir/DarkProwler" "$bin_dir/DarkProwler"
sed -e "s|@APP@|$app_dir/DarkProwler|" -e "s|@ICON@|$app_dir/DarkProwler.png|" "$here/darkprowler.desktop.in" > "$data/applications/darkprowler.desktop"
command -v update-desktop-database > /dev/null 2>&1 && update-desktop-database "$data/applications" > /dev/null 2>&1 || true
echo "  App:        $app_dir/DarkProwler (menu: Dark Prowler; command: DarkProwler)"

# The system libraries the plugin needs: warn about any that are missing.
missing=""
ldconfig="$(command -v ldconfig || echo /sbin/ldconfig)"

if [ -x "$ldconfig" ]; then
    for lib in libasound.so.2 libcurl.so.4 libfreetype.so.6 libfontconfig.so.1; do
        if ! "$ldconfig" -p 2> /dev/null | grep -q "$lib"; then missing="$missing $lib"; fi
    done
fi

if [ -n "$missing" ]; then
    echo
    echo "Missing system libraries:$missing"
    echo "  Ubuntu/Debian: sudo apt install libasound2t64 libcurl4 libfreetype6 libfontconfig1  (older releases: libasound2)"
    echo "  Fedora:        sudo dnf install alsa-lib libcurl freetype fontconfig"
    echo "  Arch:          sudo pacman -S alsa-lib curl freetype2 fontconfig"
fi

echo
echo "Done. Rescan plugins in your DAW. Your presets and tones live in ~/.config/DarkProwler."
case ":$PATH:" in *":$bin_dir:"*) ;; *) echo "(~/.local/bin is not on your PATH: start the app from the menu, or run $app_dir/DarkProwler.)" ;; esac
