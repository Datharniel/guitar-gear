#!/bin/bash
# Makes the Xcode project for the iPad app and opens it. See docs/IPAD.md.
#   scripts/build-ipad.sh <team id>      the 10 characters of your Apple team
set -euo pipefail
cd "$(dirname "$0")/.."

team="${1:-}"

if [[ ! "$team" =~ ^[A-Z0-9]{10}$ ]]; then
    echo "Usage: scripts/build-ipad.sh <team id> (10 letters and digits, see docs/IPAD.md)"
    exit 1
fi

git submodule update --init --recursive
cmake -S . -B build-ipad -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_ARCHITECTURES=arm64 \
    -DCMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM="$team" -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE=Automatic
open build-ipad/DarkProwler.xcodeproj
