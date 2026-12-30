#!/usr/bin/env bash
set -euo pipefail
: "${QT_WASM:?Set QT_WASM to a matching Qt wasm_multithread installation}"
: "${QT_HOST:?Set QT_HOST to the matching desktop Qt}"
root=$(cd "$(dirname "$0")/../.." && pwd)
build=${1:-"$root/build-wasm"}
site=${2:-"$build/site"}
sh "$QT_WASM/bin/qt-cmake" -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel \
  "-DQT_HOST_PATH=$QT_HOST" "-DQt6LinguistTools_DIR=$QT_HOST/lib/cmake/Qt6LinguistTools" \
  -DMIACODE_BUILD_BATCH_CLEANER=OFF -DMIACODE_BUILD_DEV_TOOLS=OFF
cmake --build "$build" --target MiaCode --parallel "${BUILD_JOBS:-6}"
mkdir -p "$site"
for file in "$build"/MiaCode.{html,js,wasm,data,worker.js} "$build"/qtloader.js "$build"/qtlogo.svg; do
   if [ -f "$file" ]; then cp "$file" "$site"/; fi
done
[ -s "$site/MiaCode.wasm" ] && [ -s "$site/MiaCode.html" ] && [ -s "$site/MiaCode.js" ]
cp "$root/web/qt/"{index.html,coi.js,README.md} "$site"/
cp "$root/"{LICENSE,THIRD_PARTY_NOTICES.md} "$site"/
touch "$site/.nojekyll"
