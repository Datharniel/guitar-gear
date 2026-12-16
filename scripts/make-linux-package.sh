#!/bin/sh
# The Linux package: build/installer/DarkProwler-<version>-Linux-x86_64.tar.gz, with the VST3, the standalone
# app, its icon, install.sh / uninstall.sh and a README. Run after building DarkProwler_VST3 and
# DarkProwler_Standalone in build/ (Release).
#   scripts/make-linux-package.sh
set -eu

root="$(cd "$(dirname "$0")/.." && pwd)"
version="$(sed -n 's/^set(DSG_VERSION *"\([^"]*\)").*/\1/p' "$root/CMakeLists.txt")"
artefacts="$root/build/DarkProwler_artefacts/Release"
name="DarkProwler-$version-Linux-x86_64"
stage="$root/build/installer/$name"

[ -d "$artefacts/VST3/DarkProwler.vst3" ] || { echo "No VST3 in $artefacts: build DarkProwler_VST3 first."; exit 1; }
[ -x "$artefacts/Standalone/DarkProwler" ] || { echo "No standalone app in $artefacts: build DarkProwler_Standalone first."; exit 1; }

rm -rf "$stage"
mkdir -p "$stage"
cp -R "$artefacts/VST3/DarkProwler.vst3" "$stage/"
cp "$artefacts/Standalone/DarkProwler" "$stage/"
strip --strip-unneeded "$stage/DarkProwler" "$stage/DarkProwler.vst3/Contents/x86_64-linux/DarkProwler.so"
cp "$root/assets/icon/DarkProwler-1024.png" "$stage/DarkProwler.png"
cp "$root/installer/linux/install.sh" "$root/installer/linux/uninstall.sh" "$root/installer/linux/darkprowler.desktop.in" "$stage/"
cp "$root/docs/LINUX.md" "$stage/README-Linux.md"
cp "$root/LICENSE.md" "$root/NOTICE.md" "$root/THIRD_PARTY.md" "$stage/"
chmod 755 "$stage/install.sh" "$stage/uninstall.sh" "$stage/DarkProwler"

tar -C "$root/build/installer" -czf "$root/build/installer/$name.tar.gz" "$name"
echo "Wrote build/installer/$name.tar.gz"
