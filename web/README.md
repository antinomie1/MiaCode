# MiaCode Web · alpha_syntax

This is a browser host for the actual C++ chart engine on MiaCode's
`alpha_syntax` branch, not the native Qt Quick window compiled unchanged.
The symmetric eight-key preview is an independent Canvas renderer. It is a
timing/geometry aid, not a pixel-identical export or a playability guarantee.

## What works
- Edit or open a local UTF-8 maidata.txt; switch difficulty without deleting
  sibling charts or unknown fields. Download preserves the original text when
  no editing or normalization was requested.
- Native SimaiDocument, SimaiParser (including Alpha commands), syntax diagnostics,
  note timeline, normalization and Muri analysis run inside the WASM worker.
- Preview Tap/Hold/Touch/Slide paths, scrub or play. Select a local audio file to
  use the browser media clock and the chart's `&first` offset. No audio is shipped.
- Documents and media are not uploaded; they are not saved across reloads;
  download your changes before closing the tab.

## Deliberate differences
No native BASS, FFmpeg/video export, Scintilla/Qt Quick desktop UI, bundled
skins/SFX or automatic access to adjacent project files. Alpha commands parse;
full visual effects, custom assets, video, layered scene composition and
desktop parity are **not** implemented in this renderer. Supported audio codecs
depend on the browser. Use HTTPS/localhost with ES module workers and WebAssembly.

## Build
Use Emscripten 4.0.7 and Qt 6.10.3 (desktop host `qtbase` plus
`wasm_singlethread` `qtbase`), Ninja and CMake. In an activated emsdk shell:

    export QT_HOST=/path/to/Qt/6.10.3/gcc_64
    export QT_WASM=/path/to/Qt/6.10.3/wasm_singlethread
    bash web/build.sh build-web build-web/site
    python3 -m http.server -d build-web/site 8000

Run the Playwright browser smoke test against any deployment using
`python web/smoke.py http://localhost:8000/` (install Playwright and Chromium
first; set CHROMIUM_PATH if using the system browser). All runtime URLs are
relative so deployment below a GitHub Pages project prefix works.

## Licenses and sources
MiaCode, the chart port and this host: [GPLv3](./LICENSE).
[Project source and build scripts](https://github.com/antinomie1/MiaCode/tree/alpha_syntax),
[original alpha branch](https://github.com/hedssaz/MiaCode/tree/alpha_syntax).
[Third-party notices](./THIRD_PARTY_NOTICES.md) credit the Alpha contributors
and Majdata-based geometry. The original project's unneeded third-party music,
desktop SDKs, skins and fonts are not included in the web distribution.
Qt 6.10.3 is used under GPLv3: [QtBase corresponding sources](https://download.qt.io/archive/qt/6.10/6.10.3/submodules/),
[QtBase license texts and third-party notices](https://code.qt.io/cgit/qt/qtbase.git/tree/LICENSES?h=v6.10.3).
[Emscripten SDK](https://github.com/emscripten-core/emscripten/tree/4.0.7)
is used to build the application.
