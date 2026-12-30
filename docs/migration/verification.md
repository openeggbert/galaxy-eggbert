# What was run, and with which result

State of 2026-12-30. "The original" is described in [baseline.md](baseline.md), the pictures in
[visual-parity.md](visual-parity.md). Everything ran on one computer: Debian 13, AMD Radeon 780M, Mesa
25.0.7, GCC 14.2.0. **PASS**: run, and the result was as expected. **NOT RUN**: nobody tried it.
**BLOCKED**: it cannot be done here.

## Platforms

| Platform | Built | Played | Not tried |
|---|---|---|---|
| Linux, OpenGL 3.3 core | PASS | PASS, on the card and on llvmpipe | cards of other makers |
| Linux, OpenGL ES 3.0 | PASS | PASS, the same | the same |
| Windows, OpenGL 3.3 | PASS, on Linux with MinGW | PASS, in Wine | **a real Windows: NOT RUN.** OpenGL ES: Wine does not offer it |
| Web, WebGL 2 | PASS, Emscripten 7.0.5 | PASS, Chrome 155 | Firefox, Safari, phones |
| Android, OpenGL ES 3.0 | PASS, debug APK (arm64-v8a, x86_64) | PASS, virtual phone, Android 15, x86_64 | **a real phone: NOT RUN**; a signed release |
| ANGLE | uses the Linux program | PASS on Linux, see [below](#angle) | Windows |
| macOS, iOS | not built, on purpose | | [apple-via-angle.md](apple-via-angle.md) |

## Tests

| What | Result |
|---|---|
| `ctest`, Linux, Release | PASS, 170 of 170 |
| `ctest`, Linux, address and undefined-behaviour sanitizers | PASS, 168 of 168, and the two network tests added afterwards |
| `ctest`, Linux, clang 19, Debug | PASS, 168 of 168 (before those two), no warning in the game's code |
| `ctest`, Windows program in Wine | PASS, 167 of 168; one is skipped there by itself (it needs a full disk) |
| `ctest`, web, in Node | PASS, 37 of 37 |
| The original's own `ctest` | PASS, 131 of 131 |
| `tools/verify_golden_frames.sh`, `verify_golden_trace.sh` | PASS, 0 pixels different |
| Compiler warnings in the game's own code | none on Linux, Windows and the web |

No test of the original was switched off. Those that tested CNA itself went with it.

## The game against the original

| What | Result |
|---|---|
| All 78 worlds played by their scripts, 5 levels, two OpenGL variants: end, trace, sounds, pictures | see [visual-parity.md](visual-parity.md) |
| All 78 worlds under the sanitizers, with the driver's error reports on | PASS: no memory error, no undefined behaviour, no OpenGL error. It had found one integer overflow, also in the original; repaired |
| Menus, Setup, HUD, pause, cheats, editor | PASS, see [visual-parity.md](visual-parity.md) |
| Whole screen (F11) and back, twice, on a screen of 1280x720 | PASS, both OpenGL variants, 0 pixels different, with the small window manager in `tools/`; a real desktop's was not tried |
| A demo recorded by both from the same input (`tools/record_demo.sh`) | PASS, the same but for the build, the time and the random seed |
| Files of 0.5.0 (saves, settings, custom worlds) read and written | PASS, by tests and by hand |
| An interrupted mission is continued | PASS on Linux and Android. On the web leaving for another tab writes nothing, as in 0.5.0 |
| Network game on one computer, 13 scenarios: new with new, new with original, Windows with Linux | PASS |
| Nonsense sent to a network game by a stranger, and to a guest by a host | PASS, under the sanitizers too: the others play on |
| Internet play through a server | **missing**, see [handover.md](handover.md) |
| Models: converting tools without CNA against CNA's converter | PASS, 127 models, 2 145 files, no byte different. Blupi's own used the faster of the two icon searches |

## The web

Menu, play, keyboard, finger, stick, pause, music, resizing, a lost and restored WebGL context, the save after
a reload, the editor's save, a world's export and import: PASS. 60 pictures a second.

## Android

On the virtual phone: menu, a mission by touch, the stick, pause by Back, Setup, settings after a restart, to the
background and back, continuing after the system ended the game (1 240 steps the same): PASS. Two faults were
found and repaired there: the files were not found, and the game drew while in the background. The virtual phone
draws by software, about 3 pictures a second, so nothing is known about speed.

## ANGLE

The Linux program with ANGLE's libraries from the Android emulator, on ANGLE's OpenGL, OpenGL ES and Vulkan
(SwiftShader) back ends, five levels: PASS, it runs. The pictures are not identical to the driver's own: many
pixels by a few of 255, and 0.05 to 0.7 % of them by more than 8, on edges and in textures. Nothing of ANGLE is
in the packages.

## Speed and memory

Not measured yet: it needs a computer that does nothing else.

## No old library is left

| Where | Result |
|---|---|
| `.gitmodules`, `cmake/`, `CMakeLists.txt`, presets, workflows | MetaGL, SDL, SDL_mixer and ENet only |
| Build commands (Linux 629, Windows 528, web 432) | none names CNA, cna-engine, easy-gl or sharp-runtime |
| The Linux program's shared libraries | libc, libm, libstdc++, libgcc_s |
| The Windows program's | Windows' own only |
| Source code | the names appear in comments that say where a value or a file format comes from |
| A fresh clone with its submodules, no other repository beside it | PASS: configured, built, 166 of 166 tests (before the two; two more need `../mobile-eggbert`), packaged |

`tools/server/galaxy-server.sh` and `tools/net_internet.sh` still speak of CNA's server: they belong to 0.5.0's
internet play and are not part of the game.

## Not run

- A real Windows, a real phone, a real gamepad and a real touch screen.
- Cards other than the one above.
- The GitHub workflows: written, never run on GitHub.
- A signed Android release: it needs the owner's key.
- Two computers in one local network: the network scenarios ran on one.
- Listening. All runs were silent. That the same sounds are asked for at the same moments was compared; how they
  sound was not.

## The order's conditions, one by one

The owner's order of the migration names what has to hold at its end. *Open* means that a person or a decision is
needed.

| Condition | State | Where to see it |
|---|---|---|
| The original kept and built again for comparison | holds | [baseline.md](baseline.md) |
| Native C++23, none of the four old libraries in the build | holds | above, *No old library is left* |
| No XNA or .NET layer under other names | holds | [architecture.md](architecture.md) |
| One renderer for OpenGL ES 3.0, OpenGL 3.3 and WebGL 2 | holds | `src/GalaxyEggbert/Render/`, *Platforms* above |
| MetaGL as a pinned submodule, used by a fresh clone | holds | `.gitmodules`; v0.4.2, `52d12d09` |
| Every feature and asset kept | holds **but for internet play through a server** (*open*) | [handover.md](handover.md); no asset was changed |
| The same behaviour, shown by tests | holds | traces, sounds and ends of all worlds; the tests |
| The same pictures at every level, differences explained | holds | [visual-parity.md](visual-parity.md) |
| Saves, worlds, recordings, network games | holds | above, *The game against the original* |
| Linux and the web built and run | holds | *Platforms* |
| Windows and Android: their state told as it is | Wine and a virtual phone only; real ones *open* | *Platforms*, *Not run* |
| ANGLE possible, not required | holds on Linux | *ANGLE* |
| No build for Apple's systems | holds | [apple-via-angle.md](apple-via-angle.md) |
| No test left out or changed to pass | holds | *Tests*; the pictures in `tests/golden/` are the original's |
| Documents for a person | written; no person has used them yet (*open*) | [the handbook](../handbook/README.md) |
| A policy for development without AI | holds | [AI_POLICY.md](../../AI_POLICY.md) |
| Nothing published, no history rewritten, no other repository changed | holds | the local branch `removecna` |
