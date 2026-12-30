# Original MiaCode for WebAssembly
The root CMake project builds the original MiaCode executable and its QML modules,
Scintilla editor, chart engine and original preview rendering using Qt for WebAssembly.
There is no reimplemented HTML editor. Native BASS audio, desktop FFmpeg subprocesses,
DBus/native file pickers and cross-platform desktop process APIs are not supported
directly by WASM; their platform seams select browser implementations or report
unsupported actions. Local media is user-selected and imported into the in-memory
filesystem. Browser codec and autoplay limitations apply. Browser downloads must be
saved before closing the tab.

## Deployment
Qt Multimedia uses threads in Qt 6.10.3. The app targets `wasm_multithread` using
Emscripten 4.0.7. GitHub Pages cannot configure COOP/COEP directly; the small
same-origin service worker adds the necessary headers before navigation to Qt's own
generated `MiaCode.html`. This requires HTTPS or localhost and a browser supporting
SharedArrayBuffer, service workers and WebGL. The loader does not implement any
editor features; the original Qt program renders its own UI.

Project source: https://github.com/antinomie1/MiaCode/tree/alpha_syntax .
Qt corresponding source: https://download.qt.io/archive/qt/6.10/6.10.3/submodules/ .
See GPLv3 and THIRD_PARTY_NOTICES. No sampled song or track-start music cue is bundled.
