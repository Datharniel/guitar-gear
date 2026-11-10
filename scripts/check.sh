#!/usr/bin/env bash
# One command to build everything, run the tests and validate the plugin.
#
#   scripts/check.sh              Release build, tests, pluginval (VST3 + AU) and auval
#   scripts/check.sh --quick      Build and tests only
#
# Environment overrides:
#   BUILD_DIR    build folder (default: build)
#   CONFIG       Release or Debug (default: Release)
#   STRICTNESS   pluginval strictness level (default: 10)

set -euo pipefail

cd "$(dirname "$0")/.."

BUILD_DIR="${BUILD_DIR:-build}"
CONFIG="${CONFIG:-Release}"
STRICTNESS="${STRICTNESS:-10}"
QUICK=0
[[ "${1:-}" == "--quick" ]] && QUICK=1

PRODUCT_NAME="DsGuitarGear"
AU_TYPE="aumf"
AU_SUBTYPE="Dsgg"         # PLUGIN_CODE in CMakeLists.txt
AU_MANUFACTURER="Snad"    # PLUGIN_MANUFACTURER_CODE in CMakeLists.txt
PLUGINVAL="/Applications/pluginval.app/Contents/MacOS/pluginval"

step() { printf '\n\033[1;35m==> %s\033[0m\n' "$*"; }

step "Checking submodules"
git submodule update --init --recursive

step "Configuring ($CONFIG) in $BUILD_DIR"
cmake -S . -B "$BUILD_DIR" -G "Unix Makefiles" -DCMAKE_BUILD_TYPE="$CONFIG"

step "Building"
cmake --build "$BUILD_DIR" -j "$(sysctl -n hw.ncpu)"

step "Running unit tests"
ctest --test-dir "$BUILD_DIR" --output-on-failure

if [[ $QUICK -eq 1 ]]; then
    step "Quick check passed (performance, pluginval and auval skipped)"
    exit 0
fi

step "Performance: reference chain at 48 kHz / 128 samples (target: under 40% of real time)"
# A1 standard WaveNet is the heaviest common capture size.
"$BUILD_DIR/dsg_bench" external/NeuralAmpModelerCore/example_models/wavenet_a1_standard.nam 10 40

VST3_PATH="$HOME/Library/Audio/Plug-Ins/VST3/$PRODUCT_NAME.vst3"
AU_PATH="$HOME/Library/Audio/Plug-Ins/Components/$PRODUCT_NAME.component"
LOG_DIR="$BUILD_DIR/pluginval-logs"
mkdir -p "$LOG_DIR"

if [[ ! -x "$PLUGINVAL" ]]; then
    echo "pluginval not found at $PLUGINVAL" >&2
    exit 1
fi

step "pluginval on the VST3 (strictness $STRICTNESS)"
"$PLUGINVAL" --strictness-level "$STRICTNESS" --timeout-ms 120000 \
    --output-dir "$LOG_DIR" --validate "$VST3_PATH"

step "auval on the AU ($AU_TYPE $AU_SUBTYPE $AU_MANUFACTURER)"
# A freshly copied component is sometimes not registered yet; ask the registry to rescan.
killall -9 AudioComponentRegistrar 2>/dev/null || true
auval -strict -v "$AU_TYPE" "$AU_SUBTYPE" "$AU_MANUFACTURER"

step "pluginval on the AU (strictness $STRICTNESS)"
"$PLUGINVAL" --strictness-level "$STRICTNESS" --timeout-ms 120000 \
    --output-dir "$LOG_DIR" --validate "$AU_PATH"

step "All checks passed"
