#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
: "${QT_WASM:?Set QT_WASM to the Qt wasm_singlethread prefix}"
: "${QT_HOST:?Set QT_HOST to the matching desktop Qt prefix}"
here=$(cd "$(dirname "$0")" && pwd)
build=${1:-"$here/../build-web"}
out=${2:-"$build/site"}
sh "$QT_WASM/bin/qt-cmake" -S "$here" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel "-DQT_HOST_PATH=$QT_HOST"
cmake --build "$build" --parallel "${BUILD_JOBS:-4}"
mkdir -p "$out"
cp "$build/miacode.mjs" "$build/miacode.wasm" "$here"/{index.html,style.css,app.js,worker.js,README.md} "$out/"
cp "$here"/../{LICENSE,THIRD_PARTY_NOTICES.md} "$out/"
touch "$out/.nojekyll"
