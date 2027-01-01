#!/bin/bash
# Builds the Android app: build-android/DarkProwler.apk. See docs/ANDROID.md.
#   scripts/build-android.sh [abi ...]       arm64-v8a (phones and tablets) if none; x86_64 is for emulators
#
# Needs CMake 3.24, Ninja, a JDK 17 and the Android SDK (ANDROID_HOME) with a platform, build tools and NDK 27 or newer.
# Signing: the public test key in android/, as "com.datharniel.darkprowler.test", so a test build sits beside a real
# one. For a real one: KEYSTORE=key.jks KEYSTORE_PASS=... [KEY_ALIAS=...] scripts/build-android.sh
set -euo pipefail
cd "$(dirname "$0")/.."

sdk="${ANDROID_HOME:?Set ANDROID_HOME to the Android SDK}"
newest() { ls -d "$1"/$2 2>/dev/null | sort -V | tail -1; }
ndk="${ANDROID_NDK:-$(newest "$sdk/ndk" '28.*')}"
ndk="${ndk:-$(newest "$sdk/ndk" '*')}"
tools="$(newest "$sdk/build-tools" '[0-9][0-9].0.[0-9]')"
platform="$(newest "$sdk/platforms" 'android-[0-9][0-9]')/android.jar"
echo "NDK $ndk, build tools $tools, platform $platform"

min_sdk=26
target_sdk=35
[ $# -gt 0 ] || set -- arm64-v8a
out=build-android
version="$(sed -n 's/^set(DSG_VERSION *"\([^"]*\)").*/\1/p' CMakeLists.txt)"
version_code="$(echo "$version" | awk -F. '{ print ($1 * 10000 + $2 * 100 + $3) * 1000 }')"
version_code=$((version_code + ${BUILD_NUMBER:-0}))

# The library, once per processor.
rm -rf "$out/apk"
mkdir -p "$out/apk/lib"

for abi in "$@"; do
    cmake -S . -B "$out/$abi" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI="$abi" -DANDROID_PLATFORM="android-$min_sdk" -DANDROID_STL=c++_static \
        -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DANDROID_WEAK_API_DEFS=ON
    cmake --build "$out/$abi" --target DarkProwler_Standalone
    mkdir -p "$out/apk/lib/$abi"
    "$ndk"/toolchains/llvm/prebuilt/*/bin/llvm-strip --strip-unneeded \
        -o "$out/apk/lib/$abi/libjuce_jni.so" "$(find "$out/$abi" -name libjuce_jni.so | head -1)"
done

# JUCE's Java side: the application, the activity and what loads the library.
java_sources=(
    external/JUCE/modules/juce_core/native/javacore/init
    external/JUCE/modules/juce_core/native/javacore/app
    external/JUCE/modules/juce_gui_basics/native/javaopt/app/com/rmsl/juce/JuceActivity.java)
rm -rf "$out/classes"
mkdir -p "$out/classes"
javac -nowarn -Xlint:none -encoding UTF-8 --release 8 -classpath "$platform" -d "$out/classes" $(find "${java_sources[@]}" -name '*.java')
"$tools/d8" --release --min-api "$min_sdk" --lib "$platform" --output "$out/apk" $(find "$out/classes" -name '*.class')

# The package.
rename=()
if [ -z "${KEYSTORE:-}" ]; then
    KEYSTORE=android/test-key.jks
    KEYSTORE_PASS=darkprowler
    KEY_ALIAS=test
    rename=(--rename-manifest-package com.datharniel.darkprowler.test)
fi
export KEYSTORE_PASS

"$tools/aapt2" compile --dir android/res -o "$out/res.zip"
"$tools/aapt2" link -o "$out/raw.apk" -I "$platform" --manifest android/AndroidManifest.xml "$out/res.zip" \
    --min-sdk-version "$min_sdk" --target-sdk-version "$target_sdk" \
    --version-name "$version" --version-code "$version_code" ${rename[@]+"${rename[@]}"}
(cd "$out/apk" && zip -q -r ../raw.apk classes.dex lib)
"$tools/zipalign" -f -P 16 4 "$out/raw.apk" "$out/aligned.apk"
"$tools/apksigner" sign --ks "$KEYSTORE" --ks-pass env:KEYSTORE_PASS ${KEY_ALIAS:+--ks-key-alias "$KEY_ALIAS"} \
    --min-sdk-version "$min_sdk" --out "$out/DarkProwler.apk" "$out/aligned.apk"
"$tools/apksigner" verify --min-sdk-version "$min_sdk" "$out/DarkProwler.apk"
ls -la "$out/DarkProwler.apk"
