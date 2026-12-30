# 3. Build and run

In short, on a Linux computer with the packages below:

```bash
git clone https://github.com/openeggbert/galaxy-eggbert.git
cd galaxy-eggbert
git submodule update --init            # the libraries, into third_party/
cmake --preset linux
cmake --build --preset linux
ctest --preset linux
cd build && ./GalaxyEggbert
```

This was run on 2026-12-30 from a fresh clone on Debian 13 with nothing beside it. What was tried
for the other platforms is said at each of them and in
[docs/migration/verification.md](../migration/verification.md).

## What is needed

**Compiler and tools**: CMake 3.25 or newer, Ninja, a C++23 compiler (GCC 14 is what is used; Clang is
not verified), git; ccache if you like, by
`-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache`.

**Libraries**: none to install. MetaGL, SDL3, SDL3_mixer and ENet are git submodules, each at the
commit that was tested, and are built with the game. `-DGALAXY_EGGBERT_SYSTEM_SDL=ON` takes the
system's SDL3 and SDL3_mixer instead, for a distribution's packager.

**System packages**: SDL needs the headers of whatever it should support (X11, Wayland, PulseAudio,
PipeWire, ALSA). Debian 13 and Ubuntu, the list CI uses:

```bash
sudo apt-get install -y --no-install-recommends \
  build-essential cmake ninja-build pkg-config ccache python3 python3-numpy python3-pil \
  libasound2-dev libpulse-dev libpipewire-0.3-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev \
  libxfixes-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev \
  libdrm-dev libgbm-dev libgl1-mesa-dev libgles2-mesa-dev libegl1-mesa-dev \
  libdbus-1-dev libudev-dev libwayland-dev wayland-protocols libdecor-0-dev \
  xvfb xauth libgl1-mesa-dri
```

A header SDL does not find is a feature left out quietly: a build without the Wayland ones still
works, through X11.

**GoogleTest** is the one thing CMake downloads (v1.14.0, only when the tests are built). Without a
network: `-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=<checkout>`, or `-DBUILD_TESTING=OFF`.

**Optional**: `../mobile-eggbert` beside this repository (two tests read its `worlds/`; without it
they are listed as disabled); Python's `numpy` and `Pillow` (asset tools, picture comparisons);
`xvfb-run`, `xdotool`, ImageMagick (live QA scripts); ffmpeg (music); Blender (one terrain step);
MinGW-w64 and Wine (Windows); the Emscripten SDK (web); the Android SDK, NDK r29 and a JDK 17 or 21
(Android).

## Presets and options

`CMakePresets.json` has one preset a platform. Each has a build folder of its own:

| Preset | Folder | For |
|---|---|---|
| `linux` | `build/` | Linux, OpenGL ES 3.0 first |
| `linux-gl33` | `build-gl33/` | Linux, desktop OpenGL 3.3 first |
| `linux-asan` | `build-asan/` | AddressSanitizer and UndefinedBehaviorSanitizer |
| `windows` | `build-windows/` | Windows, built on Linux with MinGW-w64 |
| `web` | `build-web/` | the web page, with Emscripten |

| Option | Default | |
|---|---|---|
| `GALAXY_EGGBERT_GRAPHICS` | `GLES3` (Windows `GL33`, web `WEBGL2`) | which OpenGL is asked for first. An impossible choice stops CMake with the possible ones |
| `GALAXY_EGGBERT_ENABLE_CHEATS` | `ON` | the typed cheats and the cheat menu (below) |
| `GALAXY_EGGBERT_SYSTEM_SDL` | `OFF` | the system's SDL3 and SDL3_mixer |
| `GALAXY_EGGBERT_SANITIZE` | `OFF` | what `linux-asan` sets |
| `BUILD_TESTING` | `ON` | the tests |

**Which OpenGL.** The game draws the same with each, by the same code. A native program holds both:
it asks for the preferred one and takes the other when the computer does not have it.
`GALAXY_GRAPHICS=gles3` or `GALAXY_GRAPHICS=gl33` in the environment asks for one and nothing else, so
one build is enough to try both. The log's second line says what it got.

**ANGLE** (OpenGL ES over Direct3D, Vulkan or Metal) needs nothing in the build: put its `libEGL` and
`libGLESv2` where the system's loader finds them first and ask for `gles3`. On Linux, SDL can be told where they
are instead (tried on 2026-12-30, [verification.md](../migration/verification.md#angle)):

```bash
GALAXY_GRAPHICS=gles3 SDL_VIDEO_FORCE_EGL=1 SDL_EGL_LIBRARY=<folder>/libEGL.so \
SDL_OPENGL_LIBRARY=<folder>/libGLESv2.so ./GalaxyEggbert
```

## Build-hygiene rules

These come from `/rv/data/development/github.com/openeggbert/CLAUDE.md` (shared by every project
in that directory) and this repository's `CLAUDE.md`. They exist because many builds share one SSD
and rebuilding is the main source of wear. They are written for the maintainer's workstation; the
principles still apply on yours, and a change that "needs" breaking one needs a reason.

1. **One ccache.** Export before building:
   ```bash
   export CCACHE_DIR=/rv/cnaccache
   export CCACHE_BASEDIR=/rv
   ```
   `/rv/cnaccache` is a symlink to `~/.cache/ccache`, the one 50 GB cache. `CCACHE_BASEDIR` makes
   paths relative so identical translation units hit across different build trees. Never point
   `CCACHE_DIR` at a new directory, never set `CCACHE_MAXSIZE` (it overrides the shared cache's own
   config), never export `CCACHE_HASHDIR` (the cache config already sets `hash_dir = false`). Pass
   the launchers to CMake: `-DCMAKE_CXX_COMPILER_LAUNCHER=ccache -DCMAKE_C_COMPILER_LAUNCHER=ccache`.
   If ccache is missing, say so instead of silently building without it.
2. **Reuse build directories; the list of names is closed**: here the presets' folders above and
   `build-probe/` (throwaway probes and experiments, every task shares it). Never invent another one,
   never suffix a name with a ticket, date or branch. Reconfigure only when a tree is broken or the
   configuration genuinely changed.
3. **Never build or clone in `/tmp`** (or any session scratch directory): it is thrown away and
   rebuilt from nothing every time.
4. **Do not re-clone third-party dependencies.** Keep one checkout under `~/deps/<name>` and point
   CMake at it (`FETCHCONTENT_SOURCE_DIR_<NAME>` or `-D<NAME>_ROOT=...`); prefer
   `FETCHCONTENT_UPDATES_DISCONNECTED=ON`.
5. **At most 4 parallel compile jobs** (the owner's limit; the presets set it). Never a bare
   `--parallel` or `-j$(nproc)`.
6. **Sanitizer builds are expensive** (400-900 MB each): build only the variant the task needs.
7. **Clean up your probe output, never delete somebody else's.** Before removing a directory you did
   not create, check that no process holds it open.

## Linux

```bash
export CCACHE_DIR=/rv/cnaccache CCACHE_BASEDIR=/rv      # the owner's workstation only
cmake --preset linux -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache
cmake --build --preset linux
ctest --preset linux
```

The first build compiles SDL too, some minutes; later ones only what changed. `cmake --build` makes
the game and all tests; `--target GalaxyEggbert` only the game. A Debug build:
`cmake --preset linux -DCMAKE_BUILD_TYPE=Debug` (in the same folder; set it back to `Release` after).

### Run

```bash
cd build
./GalaxyEggbert
./GalaxyEggbert --mission 12          # straight into mission 12 (skips the menus)
./GalaxyEggbert --mission 999 --spawn 34,1,6,0
```

The game reads its data by paths relative to its working directory, so **start it from the build
folder**, where the build puts them (or from an unpacked package).

The player's own files (`savedata.txt`, `resume.txt`: an interrupted mission, `customworlds/`: the editor's
worlds, `demos/`) are in `~/.local/share/Galaxy Eggbert` (`$XDG_DATA_HOME`; Windows:
`%LOCALAPPDATA%\Galaxy Eggbert`). `--user <folder>` or `GALAXY_USER_DIR` chooses another. The scripted
runs (`tools/autoplay.sh`, `tools/qa_live.sh`) and the tests use folders of their own and never touch them.

Press **F1** for controls help (black text on a translucent white panel). It freezes the current
screen; F1 or Esc closes it. **WASD or the arrows** move Blupi: W/Up walks forward, A/D or
Left/Right turns, S/Down turns around and then walks in the new direction. **X or Right Ctrl**
backs up while keeping his facing. Left Ctrl jumps on foot and raises the helicopter; Left Shift lowers it.
**F fires glue in a tank or helicopter; Left Ctrl also fires in the tank.** Right Shift can also raise the helicopter. Space acts/uses/enters/leaves, Left Shift crouches or dives, Right Shift looks up. Crouch + S/Down pulls a crate.
Esc pauses/continues, F3 switches first/third person (third is the default), F11 toggles full screen,
F5/F4/F6 select normal, 1.5x and fast (2x) speed, Tab steps slow motion, F12 opens the cheat menu. Left-click menu
buttons; hold the left mouse button and drag to look around. Walking returns the camera behind him.
The main menu's **Exit** button closes the game. **Help** opens the same panel as F1; [Close]
dismisses it by mouse/touch without activating the menu underneath. Its upper-left **Fullscreen / Window** button
switches display mode and always names the other mode. The first run is windowed; button and F11
changes persist globally as `fullscreen=0/1` in `savedata.txt`, restored at the next startup.

Type **compass** to toggle the lower-right objective aid (off by default). It shows the nearest
active chest's straight-line **3D distance in blocks**, rounded to the nearest integer. After all
chests are collected, or if the level has none, it points to the nearest red exit arrow or golden
key. The second row is `<` or `>` for the shortest turn left/right relative to Blupi's facing.
The third is `^` or `v` when the target is above/below him. There are no X/Y/Z labels; correct
facing shows `|` (within3 degrees), and the same height shows `-` (within0.1 block). A target exactly behind
chooses right, since either half-turn is valid.
It is a direction/distance through space, not a route finder. Touch layouts keep the whole panel
clear of the controls. Recognized cheat prefixes consume their following letter keys until
release, so the S ending `weelkeys` cannot turn Blupi around; a fresh S still works.
Letters are taken from the key-down events, so a press shorter than a frame counts too. Keyboards on
touch devices work the same; no on-screen keyboard opens. No Enter is needed.
Type **help** or **cheats** during play, without Enter, for every supported cheat word and its
explanation. This overlay pauses the game and closes with F1 or Esc. `cheats` is the Mobile Eggbert
MODERN name (`InputPad.cpp:1318`); `help` is Galaxy's requested alias. `killegg` is listed with its
actual behavior: no effect, as in the reference.

Type **debug** to toggle runtime diagnostics during play. Its panel and label/value columns
stay fixed as digits change, including separate XYZ/velocity columns. It shows simulation time, mission/region,
lives, XYZ position and cells, XYZ velocity (blocks/second), heading, animation, movement modes,
speed and input devices. The panel is upper-right on desktop and upper-centre with touch controls.
Type it again to hide it. It also works in an editor play-test; fairplay clears/blocks it.

Type **fairplay** to turn off megablupi, ghost, opendoors, showsecret, compass, debug, quick and zoom,
then block every other cheat word, F12 and the hidden cheat menu. Type **fairplay** again to
permit cheats; their old effects do not switch back on automatically. Lives, bombs, ammunition,
keys, vehicles, powers and earlier world changes are retained. F1 help always works. If Ghost
ends inside a wall, Blupi returns to his last valid position. This lock is retained by mission
resume; a build compiled with cheats OFF cannot enable cheats through fairplay.

Water renders the exterior of connected water cells rather than six overlapping faces per cell.
This keeps the animated surface while making underwater swimming readable in both camera views.
A submerged camera also gets a blue haze and reduced warm colours, fading at the waterline;
the HUD and menus retain their normal colours. A camera above the surface gets no extra tint.

The first connected gamepad controls play (`GamepadInput.hpp`):

| Gamepad control (Xbox names) | Action |
|---|---|
| Left stick / D-pad | Walk and turn; Down turns around and then walks |
| A | Jump / helicopter up; Play or Continue in menus, return from Win/Lost |
| B or X | Action / use / enter / leave |
| Right trigger (RT) | Tank glue shot / helicopter glue drop |
| RB | Back up |
| LB | Crouch / dive; LB + Down pulls a crate |
| Y | Look up |
| Start or Back | Pause / continue; Back/Escape from the main menu exits |

Play's on-screen controls appear only when SDL reports a touch screen, including on
devices with both a keyboard and a touch screen. Desktop mouse clicks in their former areas go
to camera look. The desktop and an SDL virtual gamepad were checked live on 2026-11-08; physical
gamepad/touch-screen verification remains outstanding. Interrupted-mission logs use format v7 to
record touch capability, compass, debug, fairplay and ordered cheat letters; an older/incompatible log falls back to the saved checkpoint.

Tank shots follow its exact heading at any angle; helicopter glue drops vertically, only in flight and off a lift.
Both need ammunition (the green ammo pack; `birdlime` supplies ten when cheats are enabled).
Holding Fire repeats at the original cooldown. Touch devices show a separate **Fire** button
while driving either armed vehicle; entering/leaving remains Action. The tank-only physical Ctrl alias is
mapped before gamepad keys are merged. Helicopter Ctrl, gamepad A and touch Jump all climb.

### 3D editor controls

Ctrl raises the camera, Shift or Z lowers it; Space invokes Place. Shift + NumPad 4/6, 7/9, 8/2 extends an
inclusive 3D selection in X/Y/Z from the initial aimed cell. Place fills it with the selected block,
Remove clears it, Escape cancels it; the whole edit is one Undo. Dimensions appear while selecting.

V cycles the variant of the terrain block you aim at. Short presses are retained even between
updates; each press is one separately undoable change. A tile with no alternative stays as it is.
O (or Tools > Turn) turns the red-selected target. A NumPad-offset coordinate takes precedence;
otherwise it uses the object selected by G, an object/decor in the preview, or the aimed block.
Windows and other cubes with a single textured face turn through all four horizontal sides.
The selected model has a translucent red tint; G selection stays selected when looking elsewhere.
The red outline marks the selected cell, with its coordinates in the status; the cyan outline
marks where Place will add a block. Delete/Backspace, middle click and Tools Remove delete
the red selection; V changes its terrain variant. Each removal is undoable. Shift does not
lower the camera while extending a selection or using touch/gamepad Select 3D.
NumPad coordinates stay fixed while moving the camera or placing blocks. NumPad5 (Tools Reset)
returns to mouse aiming. Delete also clears a selected cuboid as one undoable edit.

Touch: the Move pad flies horizontally; Up/Down changes height; drag the world with another finger
to look. Choose palette entries and Place with their existing buttons. **Tools > Select 3D** replaces
holding Shift; the six X-/X+/Y-/Y+/Z-/Z+ buttons extend the selection, including 3×2×8 cuboids.
Lifts have yellow numbered open cubes: 1 is the path start, 2 its end. Both faces of each wall
remain visible through transparent parts, including the same marker tiles placed in terrain.
Platforms move along their authored paths in the editor, including their waits and return journey;
the numbered endpoints stay fixed and preview movement is not saved into the world.
Tools also exposes Save, Undo/Redo, Cancel, variant/turn, object/end-point/field editing, copy/paste,
box fill, background-related palette access, music, help and Stop. Unsaved-change protection remains.

Gamepad editing: left stick flies, right stick looks, RT rises, LT descends. A places, X removes,
B cancels; D-pad offsets X/Z and LB/RB offsets Y. Y switches between flying and a visible UI cursor;
in cursor mode the sticks/D-pad move it and A clicks palette/Tools controls. Start saves and Back
stops (with the existing unsaved-change guard). Menus/browser use the cursor automatically, so an
entire editing session can start and finish without a keyboard. Virtual SDL gamepad and direct-touch
events were checked live, including a touch-only 3×2×8 selection/fill; real hardware is still untested.

### Building with cheats disabled

Cheats default to enabled. To compile them out of the player's input paths:

```bash
cmake --preset linux -DGALAXY_EGGBERT_ENABLE_CHEATS=OFF
cmake --build --preset linux
```

OFF disables typed words (including help and compass), F12, the hidden gesture/menu and cheat
application. Set the option back to **ON** and rebuild to restore them.

### Running without a screen or sound

The game needs an OpenGL context. `xvfb-run ./GalaxyEggbert` gives it a virtual screen drawn by the
processor. `SDL_VIDEODRIVER=offscreen` uses the graphics card without a window (Linux with EGL).
`SDL_AUDIODRIVER=dummy` keeps it silent; the QA scripts set it.

### The Linux package

`cmake --build build --target package` makes `GalaxyEggbert-<version>-linux-x86_64.tar.gz`: the program,
its data, the licences and a small starting script. The libraries are inside the program; the system
gives the graphics driver and the C and C++ runtimes (glibc 2.38 when built on Debian 13;
`tools/release/make_linux_glibc235.sh` is meant for older ones). `packaging/README-linux-bundle.md` goes
with it. For a release use `tools/release/make_release.sh` ([releasing.md](../releasing.md)).

## Windows

Built on Linux with MinGW-w64 (Debian's `g++-mingw-w64-x86-64`):

```bash
cmake --preset windows
cmake --build --preset windows
```

`build-windows/GalaxyEggbert.exe` is one file: it needs the data folders beside it and no DLL but
Windows' own. It asks for OpenGL 3.3, which every Windows graphics driver has. With Wine installed the
tests run too (`ctest --test-dir build-windows`). `tools/release/make_windows_zip.sh` makes the package.

Tried with Wine 10 on Linux: tests, golden pictures, network games with a Linux player. **Not tried on
real Windows**, nor built there; with MSYS2's MinGW-w64 the same CMake should do. More in `WINDOWS.md`.

## The web page

```bash
source <emsdk>/emsdk_env.sh       # Emscripten 7.0.5 is what was used
cmake --preset web
cmake --build --preset web
cd build-web && python3 -m http.server     # then http://localhost:8000/GalaxyEggbert.html
```

The page is `GalaxyEggbert.html`, `.js`, `.wasm` and `.data`; the last has all data but the music, which lies
beside it in `Content/music/` and is fetched when a world first plays it. It must come from a web
server, not from a `file:` address. The player's files are in the browser (IndexedDB). No network game:
browsers have no UDP. The engine-independent tests run in Node: `ctest --test-dir build-web`.

`node tools/web_play.mjs build-web <out folder> <steps...>` plays it in a Chrome without a window,
takes pictures, loses and restores the WebGL context (its first lines explain the steps).
`tools/release/make_web_zip.sh` makes the package.

## Android

`android/` is a Gradle project around the same CMake build; SDL's Java part comes from
`third_party/SDL`. It needs the Android SDK (platform 35, build tools), NDK 29.0.14206865 and a JDK 17
or 21. Full instructions in `ANDROID.md`.

```bash
cd android
./gradlew assembleDebug                                       # all processors
./gradlew assembleDebug -Pandroid.injected.build.abi=x86_64   # the emulator's only, faster
```

The game is `libmain.so` with `libSDL3.so` beside it. The data goes into the APK and is copied into the
app's own storage at the first start (`src/GalaxyEggbert/App/AndroidAssets.cpp`). Release signing uses
`key.properties` and a keystore, both git-ignored: never commit them.

The debug APK needs no key. Checked on 2026-12-30 on a virtual phone (x86_64, Android 15): the menu, a
mission by touch, the background and back, a mission continued after the system ended the game. Not checked on
a real phone since the move off CNA.

## CI

`.github/workflows/ci.yml` (pushes and pull requests to `develop` and `master`, not for `web/`) checks
out the submodules and the `worlds/` of `mobile-eggbert`, installs the packages above, builds the
`linux` preset and runs `ctest`. `release.yml` (a pushed `vX.Y.Z` tag, or a manual dry run) builds and
checks the Linux, Windows, web and Android packages, publishes the GitHub release and updates both
websites ([releasing.md](../releasing.md)). Golden frames, the trace and the autoplay playthroughs are not in CI: run them
locally ([04-testing.md](04-testing.md)). `pages.yml` deploys `web/` (the project's website) and ignores everything else.
The first two were rewritten in the migration and **have not run on GitHub yet**.
