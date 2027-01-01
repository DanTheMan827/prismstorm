# Prism Storm

A neon twin-stick arena shooter written in C++17 with SDL2. It builds as a native binary
(Windows, macOS, Linux) or as WebAssembly with Emscripten. Everything is drawn as glowing vector lines,
and all sound and music is synthesized at runtime, so the game needs no asset files.

## Building

### Native (Linux / macOS / Windows)

You need a C++11/14 compiler (GCC 5+, Clang 3.4+, MSVC 2017+), CMake 3.5 or later, and **SDL2 2.0.18 or
later** (`SDL_RenderGeometry` is required). Older distributions such as Ubuntu 16.04 ship SDL 2.0.4, so build
a current SDL2 from source there. SDL2 is plain C and builds fine with GCC 5:

```sh
# e.g. SDL2 2.30.x source tarball from libsdl.org
./configure --prefix=$HOME/sdl2 && make -j && make install
cmake -B build -DCMAKE_PREFIX_PATH=$HOME/sdl2   # or: PKG_CONFIG_PATH=$HOME/sdl2/lib/pkgconfig cmake -B build
```

```sh
# Debian/Ubuntu: sudo apt install libsdl2-dev cmake g++
# macOS:         brew install sdl2 cmake
# Windows:       vcpkg install sdl2   (then pass -DCMAKE_TOOLCHAIN_FILE=.../vcpkg.cmake)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
./build/prismstorm            # options: --fullscreen  --software
```

### Web (WebAssembly), no Emscripten needed

`web/wasm/build.sh` builds the same C++ sources with plain clang and wasm-ld. It uses a tiny bundled
runtime plus a browser implementation of the SDL calls the game makes: WebGL2 for drawing, Web Audio for
sound, and keyboard, mouse and Gamepad API events for input.

```sh
web/wasm/build.sh                                  # needs clang with the wasm32 target, and wasm-ld
python3 -m http.server -d web/wasm/dist 8080       # open http://localhost:8080
```

### Web (WebAssembly), Emscripten build

```sh
# with the Emscripten SDK activated (source emsdk_env.sh)
emcmake cmake -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web
# serve the folder over HTTP (browsers will not load .wasm from file://)
python3 -m http.server -d build-web 8080   # then open http://localhost:8080/index.html
```

The web build fills the browser window, saves the high score to `localStorage`, and uses the browser
Gamepad API through SDL's controller support. Press any button on the pad once so the browser exposes it.
Audio starts after the first click or key press, which is a browser rule.

## Controls

| Action | Keyboard / Mouse | Controller |
|---|---|---|
| Move | W A S D | Left stick or D-pad |
| Aim + fire | Arrow keys (8 directions), **or** mouse to aim + hold left click to fire | Right stick, **or** face buttons as an aim pad (Y up, A down, X left, B right; two at once for diagonals) |
| Bomb | Space, or right click | L or R (analog triggers count as L / R) |
| Pause / menu | Esc or P | Start (Back also pauses) |
| Menus | Arrows / W S, Enter, Esc | D-pad or stick, A to confirm, B to go back, Start to start a game |
| Mouse autofire toggle | F | |
| Music / Sound | M / N | |
| Fullscreen | F11 or Alt+Enter | |

**Controller mappings:** at startup the game loads SDL controller mappings (SDL_GameControllerDB format) from the
first of these that exists: `$PRISM_CONTROLLERDB`, `controllerdb.txt` next to the executable, `controllerdb.txt` in the
current folder, then the same two places for `gamecontrollerdb.txt`. Pads without a built-in SDL mapping work once
they have a line in that file.

The title and Game Over screens show controller bindings while a controller is connected and was the last device
used, and keyboard/mouse bindings otherwise.

The game switches aim modes automatically: whichever of arrows, mouse or right stick you used last
is the one in control.

## Gameplay

- You start with 3 spare lives and 3 bombs. You get an extra life at 75,000 and an extra bomb at
  100,000, and the gap to the next one grows each time.
- The score multiplier rises with kills (25, 50, 100, 200 and so on, up to ×10) and resets when you die.
- A bomb sends out a shockwave that clears the arena. Dying also clears the arena, but those kills score nothing.
- **Power-ups come from score milestones**, starting at 10,000; the gap grows by 5,000 each time. Each
  milestone puts a pickup in the arena for 12 seconds. The bottom-right corner of the HUD shows the next milestone.
  - Permanent until you die: **C** Cannon up (2 → 3 → 4 → 5 streams, plus a faster fire rate),
    **V** Velocity up (faster shots and fire rate), up to 3 levels each.
  - Timed: **H** Heavy rounds (piercing), **B** Ricochet (bouncing), **=** Flank guns (fire to both sides),
    **<** Tail gun (fires backwards) for 20 s each; **O** Shield (ram enemies) for 10 s.
  - Instant: **+** extra life, **\*** extra bomb, **$** 5,000 points.

| Enemy | Look | Behaviour | Points |
|---|---|---|---|
| Drifter | cyan hexagon | wanders aimlessly | 25 |
| Hunter | magenta arrowhead | homes straight at you | 50 |
| Weaver | lime ring | homes, and side-steps bullets aimed at it | 100 |
| Splitter | amber star | wanders; splits into 3 orbiting **Shards** (50 each) | 100 |
| Spark | small blue-white circle | fast jittery swarmer (the gravity-well burst is made of these) | 10 |
| Leech | crimson rings | gravity well. **Dormant until you shoot it**; then it pulls in enemies, particles, your shots and your ship. Swallowing enemies grows it, and at critical mass it shudders and bursts into a ring of Sparks. Killing it first is worth 150 plus 25 per enemy swallowed | 150+ |
| Eel | gold pentagon with a tail | weaves toward you. Only the head can be hurt; the tail blocks bullets and kills on contact | 100 |
| Kite | red-orange kite | interceptor: steers toward where you're *going*, not where you are | 100 |
| Warden | violet triangle | circles you at range, flashes while it locks on, then lunges | 150 |
| Moth | mint flapping wings | arrives in flocks and flutters erratically toward you | 10 |

Enemies flicker as they warp in and can't hurt you until they are solid. New types unlock as the
run goes on, and there are scripted waves: corner swarms, rings around you, lancer sweeps, spark rushes and hunter lines.

## Code layout

| File | Purpose |
|---|---|
| `src/main.cpp` | SDL setup, fixed 120 Hz simulation loop, Emscripten main loop, fullscreen, resizing |
| `src/game.*` | Simulation: spring-lattice grid, player, bullets, enemies, spawn director, scoring, menus, HUD |
| `src/render.*` | Glow-line renderer: SDL_RenderGeometry triangle strips with additive blending, no textures |
| `src/font.*` | Built-in stroke font |
| `src/audio.*` | Synth engine: band-limited unison oscillators, resonant filters, ping-pong delay, reverb, sidechain pump, sound effects and a generative 140 BPM soundtrack |
| `src/input.*` | Keyboard, mouse and hot-plugged SDL game controllers |
| `web/shell.html` | Full-window page for the web build |

Tuning values sit near the top of `game.h` (arena size, view height), inside `Game::updateDirector`
(spawn rate and unlock times), and in `Game::awardPowerUp` / `addScore` (power-up odds and milestones).
