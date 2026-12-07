# WebAssembly build (experimental)

The SDL2 port compiled with Emscripten, running in a browser tab.

```sh
brew install emscripten        # or the emsdk
make -j modern-web             # out-web/wc1.html, .js, .wasm, .data
make run-modern-web            # serves it on http://localhost:8080/wc1.html
```

The build bundles the game data from `MODERN_RUN_DIR` (default `data/full`)
into `out-web/wc1.data`. Set `WEB_DATA_DIR` to bundle a different install,
for example `WEB_DATA_DIR=data/dos`. That bundle is your own copy of the
game. Don't put it anywhere public.

Command-line options go in the URL:
`wc1.html?args=--enhanced+Origin+s1+m0+l+ignored` starts the first mission
with the enhanced renderer.

## How it works

- **Blocking loops:** the game keeps its own DOS-style loops. `-sASYNCIFY`
  makes each `SDL_Delay` and event pump yield to the browser.
- **Threads:** the ix mixer, the streamer and the `--point-cloud` builder are
  Emscripten pthreads, which need `SharedArrayBuffer`. The page therefore has
  to be served with `Cross-Origin-Opener-Policy: same-origin` and
  `Cross-Origin-Embedder-Policy: require-corp`. `web/serve.py` sends both.
  The SDL audio device is opened on the main thread (`src/port/audio/audio.c`),
  where SDL's Web Audio backend lives.
- **LZO:** miniLZO is built from the LZO 2.10 tarball, which the build
  downloads and checks against its SHA-256.
- **Enhanced renderer:** runs on WebGL2. `CompileGlShader` swaps each
  shader's `#version 150` line for a GLSL ES 3.00 header.
- **Signature mismatches:** a few original call sites pass more arguments
  than the callee takes. x86 ignores the extras, but wasm traps. Those calls
  have an `#ifdef __EMSCRIPTEN__` arm.

## Browser storage

`--point-cloud` keeps its models in IndexedDB (`/game/ship3d` is an IDBFS
mount). The first visit builds them in the background (about 50 s), and
later visits load them. While a build runs, the page stays responsive and
shows its progress if the game has to wait for a model. The page dates the
bundled game files at the epoch so the saved models never look stale. After
rebuilding with different game data, clear the site's storage to rebuild
them.

## Checking it headlessly

`web/drive.mjs` runs the page in a private headless Firefox over WebDriver
BiDi. It prints the console, saves PNGs and can send key presses.
`--profile DIR` keeps the browser profile, and its IndexedDB, between runs,
and `--probe EXPR` prints a JavaScript expression with each screenshot. The
page warns in the console whenever its main thread stalls for more than
400 ms.

```sh
node web/drive.mjs --url "http://localhost:8080/wc1.html" \
    --out out-web/shots --seconds 40 --every 5000 --keys "8000:Escape"
```

## Not done yet

- Saves, the registry and options live in memory and are lost on reload.
  The next step is to mount IDBFS on SDL's pref path as well.
- A way to pick your own game folder in the page instead of bundling it.
- MT-32 ROMs, gamepads and fullscreen are untested.
