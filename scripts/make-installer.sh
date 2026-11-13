#!/bin/bash
# The macOS installer (milestone 12): a .pkg with the VST3, the AU and the standalone app, made with the
# pkgbuild and productbuild that come with macOS. Not signed by Apple (the player's choice: no Apple Developer
# Program), so the first time macOS asks: right-click the .pkg > Open, or System Settings > Privacy &
# Security > Open Anyway.
#
# Everything installs into the user's home folder (the same places a build from source uses), so there is
# never a second copy for REAPER to find, and no administrator password.
#
#   scripts/make-installer.sh            build (Release) and package
#   scripts/make-installer.sh --no-build package what build/ already holds
#
# Result: build/installer/DarkProwler-<version>-macOS.pkg

set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"

build=1
[[ "${1:-}" == "--no-build" ]] && build=0

version="$(sed -n 's/^set(DSG_VERSION *"\([^"]*\)").*/\1/p' CMakeLists.txt)"
[[ -n "$version" ]] || { echo "Could not read DSG_VERSION from CMakeLists.txt"; exit 1; }

artefacts="build/DarkProwler_artefacts/Release"
out="build/installer"

if [[ $build == 1 ]]; then
    echo "==> Building $version (Release)"
    cmake -S . -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release > /dev/null
    cmake --build build -j 10 --target DarkProwler_VST3 DarkProwler_AU DarkProwler_Standalone
fi

for bundle in "VST3/DarkProwler.vst3" "AU/DarkProwler.component" "Standalone/DarkProwler.app"; do
    [[ -d "$artefacts/$bundle" ]] || { echo "Missing $artefacts/$bundle: build first"; exit 1; }
done

rm -rf "$out"
mkdir -p "$out/pkgs" "$out/stage"

# One component package per part. Bundles are made non-relocatable: otherwise Installer may put an update
# wherever it finds another copy with the same bundle ID (a build folder, for example) instead of here.
component() # name, bundle in the artefacts, install location (relative to the home folder), scripts folder or ""
{
    local name="$1" bundle="$2" location="$3" scripts="$4"
    local stage="$out/stage/$name"
    mkdir -p "$stage"
    ditto "$artefacts/$bundle" "$stage/$(basename "$bundle")"

    pkgbuild --analyze --root "$stage" "$out/$name.plist" > /dev/null
    plutil -replace 0.BundleIsRelocatable -bool NO "$out/$name.plist"
    plutil -replace 0.BundleOverwriteAction -string upgrade "$out/$name.plist"
    plutil -replace 0.BundleIsVersionChecked -bool NO "$out/$name.plist" # every build is 0.x: always replace

    local id="com.datharniel.darkprowler.$(echo "$name" | tr '[:upper:]' '[:lower:]')"
    local args=(--root "$stage" --component-plist "$out/$name.plist" --identifier "$id" --version "$version"
                --install-location "$location")
    [[ -n "$scripts" ]] && args+=(--scripts "$scripts")
    pkgbuild "${args[@]}" "$out/pkgs/DarkProwler-$name.pkg" > /dev/null
}

echo "==> Packaging"
component VST3 "VST3/DarkProwler.vst3" "/Library/Audio/Plug-Ins/VST3" "installer/macos/scripts"
component AU "AU/DarkProwler.component" "/Library/Audio/Plug-Ins/Components" "installer/macos/scripts-au"
component App "Standalone/DarkProwler.app" "/Applications" "installer/macos/scripts"

sed "s/@VERSION@/$version/g" installer/macos/distribution.xml.in > "$out/distribution.xml"

pkg="$out/DarkProwler-$version-macOS.pkg"
productbuild --distribution "$out/distribution.xml" --package-path "$out/pkgs" --resources installer/macos/resources "$pkg" > /dev/null
rm -rf "$out/stage"

echo "==> $pkg ($(du -h "$pkg" | cut -f1))"
