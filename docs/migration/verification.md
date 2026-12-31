# What was run, and with which result

State of 2026-12-31, version 0.6.0. "The original" is described in [baseline.md](baseline.md), the pictures in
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
| Android, OpenGL ES 3.0 | PASS, debug APK (arm64-v8a, x86_64) | PASS, virtual phone, Android 15, x86_64, on 2026-12-30, before the games through a server were written. 0.6.0 itself was only built: no virtual phone could run at the time | **a real phone: NOT RUN**; a signed release |
| ANGLE | uses the Linux program | PASS on Linux, see [below](#angle) | Windows |
| macOS, iOS | not built, on purpose | | [apple-via-angle.md](apple-via-angle.md) |

## Tests

| What | Result |
|---|---|
| `ctest`, Linux, Release | PASS, 194 of 194 |
| `ctest`, Linux, address and undefined-behaviour sanitizers | PASS, 194 of 194. GCC warns ten times there, inside its own `std::regex` |
| `ctest`, Linux, clang 19, Debug | PASS, 168 of 168 (on 2026-12-30, before the games through a server), no warning in the game's code |
| `ctest`, Windows program in Wine | PASS; one is skipped there by itself (it needs a full disk) |
| `ctest`, web, in Node | PASS, 37 of 37 |
| The original's own `ctest` | PASS, 131 of 131 |
| `tools/verify_golden_frames.sh`, `verify_golden_trace.sh` | PASS, 0 pixels different |
| Whole worlds after the last change of the program (the setting `-fPIC` taken away, a default value) | repeated with OpenGL ES 3.0: High 78 of 78 the same, Medium 76, with world 41 as before and one spot in world 60 ([visual-parity.md](visual-parity.md)) |
| After the repairs of the [review](review.md): all worlds, High, OpenGL ES 3.0, against the program before them | 78 of 78 the same: movement, sounds, and the pictures (one every 600 steps) |
| The network scenarios after them, local and through a server, among themselves and with 0.5.0 as host or guest | PASS, 42 of 42 |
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
| Internet play through a server | PASS with a server on the same computer, see [below](#games-through-a-server) |
| The network game's screens: the list, both addresses, signed in at a server | PASS, 0 pixels different |
| Models: converting tools without CNA against CNA's converter | PASS, 127 models, 2 145 files, no byte different. Blupi's own used the faster of the two icon searches |

## Games through a server

Against cna-gamer-services-server, commit `be2f92a`, built from its source and run on the same computer
(`tools/net_internet.sh`). There are 13 scenarios, for two to four players: bombs, shots, vehicles, the cloud, a rematch, a
time limit, a spectator, a world of the host's own, a player who comes back, a bad network and others.

| Who played | Result |
|---|---|
| New version only | PASS, 13 of 13 |
| New host, 0.5.0 among the guests | PASS, 13 of 13 |
| 0.5.0 as the host, new guests | PASS, 13 of 13 |
| Windows guests in Wine, Linux host | PASS, 4 of 4 tried (bomb, four, watch, rejoin) |
| Windows host in Wine, 0.5.0 as the guest | PASS, 1 of 1 (bomb) |
| Under the address and undefined-behaviour sanitizers | PASS, 3 of 3 tried (bomb, four, custom), nothing found in the game |

| What went wrong on purpose | Result |
|---|---|
| Encrypted, with a certificate the player trusts | PASS on Linux and, with the reserve below, in Wine |
| A certificate nobody vouches for; one for another name | refused on Linux. **Wine accepts both**, so nothing is known about Windows |
| The server stopped for 2 seconds during a match of four | PASS, the match went on |
| A tenth of the server's answers lost, the relay cut every 4 to 12 seconds, four players | PASS, twice |
| A quarter of them lost, the relay cut every 6 to 18 seconds | PASS, three times. Before the last repairs it failed two times of three: a lost answer to joining, and more sign-ins in a minute than the server allows. The second can still happen; the game says so and one tries again |
| Wrong password, no server at the start, the server gone during a match, leaving the game without the server | as described in the [handbook](../handbook/09-multiplayer.md) |
| A damaged file with the kept sign-in | the password is asked again |

The scenarios on the local network were repeated afterwards, because both kinds of game share their code now: new with
new 13 of 13; three each with 0.5.0 as a guest and as the host, and one with Windows: PASS.

## The web

Menu, play, keyboard, finger, stick, pause, music, resizing, a lost and restored WebGL context, the save after
a reload, the editor's save, a world's export and import: PASS. 60 pictures a second. The package of 0.6.0 was unpacked
and played once more.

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

The menu and its demos in real time, 135 seconds, every picture drawn, with the card and OpenGL 3.3. The game shows
60 pictures a second, one every 16.7 ms:

| Level | Version | Middle | 99 % within | 99.9 % within | Longest | Pictures later than 20 ms |
|---|---|---|---|---|---|---|
| High | original | 16.7 ms | 19.0 ms | 25.0 ms | 82 ms | 24 of 7 967 |
| High | new | 16.7 ms | 17.7 ms | 24.4 ms | 76 ms | 9 of 8 022 |
| Ultra | original | 16.8 ms | 18.7 ms | 22.3 ms | 286 ms | 19 of 7 857 |
| Ultra | new | 16.7 ms | 17.6 ms | 25.1 ms | 241 ms | 9 of 7 991 |

The longest is the loading of a world, in Ultra mostly the light from around it (`BakeGlobalIllumination`). The
next ones, about 26 ms, are the moments when a treasure is taken and the whole world is searched for doors to open.

World 34 played as fast as it goes (`tools/measure_builds.py`, the middle of three rounds), OpenGL 3.3; world 11 and
OpenGL ES 3.0 give the same picture:

| Level | Version | First picture after | A picture, middle | 99 % within | Most memory |
|---|---|---|---|---|---|
| Off | original | 1.8 s | 3.4 ms | 10.6 ms | 605 MB |
| Off | new | 1.2 s | 1.7 ms | 8.8 ms | 180 MB |
| High | original | 2.1 s | 7.3 ms | 15.2 ms | 643 MB |
| High | new | 1.3 s | 3.5 ms | 14.6 ms | 233 MB |
| Ultra | original | 3.4 s | 13.4 ms | 25.2 ms | 1 295 MB |
| Ultra | new | 2.4 s | 11.2 ms | 23.4 ms | 286 MB |

In this fast play the new version loads the last world more slowly (0.31 against 0.19 s in Ultra). The card is
busier then (96 against 83 %) and the processor's clock lower; in real time, above, it is not so. The computer
was not quite idle, so take the numbers as a comparison of the two versions, not as exact values.

## No old library is left

| Where | Result |
|---|---|
| `.gitmodules`, `cmake/`, `CMakeLists.txt`, presets, workflows | MetaGL, SDL, SDL_mixer, ENet, curl and mbedTLS (with its TF-PSA-Crypto) only |
| Build commands of Linux, Windows and the web | none names CNA, cna-engine, easy-gl or sharp-runtime |
| The Linux program's shared libraries | libc, libm, libstdc++, libgcc_s |
| The Windows program's | Windows' own only |
| Source code | the names appear in comments that say where a value or a file format comes from |
| A fresh clone with its submodules, no other repository beside it | PASS: configured, built, all tests (two more need `../mobile-eggbert`), packaged; the unpacked package plays |

`tools/server/galaxy-server.sh`, `tools/net_internet.sh` and `Net/Server*` speak of cna-gamer-services-server: that is
the other side of the line, a program of its own, whose code is not in the game.

## The release

On 2026-12-31 the workflows ran on GitHub, first without publishing, then for the tag `v0.6.0`: the tests (194 of 194),
the four packages and their checks passed. The Linux, Windows (in Wine) and web packages from there were started, the APK
has the certificate of the releases before it.

After it mbedTLS went from 3.6.8 to 4.1.2. Tried with both, through the game's own connection: certificates with EC and
RSA keys, TLS 1.2 and 1.3, one with an intermediate (all accepted); the intermediate missing, self-signed, of an unknown
authority, for another name, expired, not valid yet (all refused); on the internet `letsencrypt.org` (accepted) and the
false ones of `badssl.com` (refused). Five of the network scenarios were played through an encrypted server.

## Not run

- A real Windows, a real phone, a real gamepad and a real touch screen.
- Cards other than the one above.
- Two computers in one local network: the network scenarios ran on one.
- A game through a server on the internet; players on different networks.
- That the Windows program refuses a server with a false certificate: Wine takes any.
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
| Every feature and asset kept | holds; internet play through a server tried on one computer only (*open*) | above, *Games through a server*; no asset was changed |
| The same behaviour, shown by tests | holds | traces, sounds and ends of all worlds; the tests |
| The same pictures at every level, differences explained | holds, but for rare spots of a few pixels on the card, seen with both versions and not explained for certain | [visual-parity.md](visual-parity.md) |
| Saves, worlds, recordings, network games | holds | above, *The game against the original* |
| Linux and the web built and run | holds | *Platforms* |
| Windows and Android: their state told as it is | Wine and a virtual phone only; real ones *open* | *Platforms*, *Not run* |
| ANGLE possible, not required | holds on Linux | *ANGLE* |
| No build for Apple's systems | holds | [apple-via-angle.md](apple-via-angle.md) |
| No test left out or changed to pass | holds | *Tests*; the pictures in `tests/golden/` are the original's |
| Documents for a person | written; no person has used them yet (*open*) | [the handbook](../handbook/README.md) |
| A policy for development without AI | holds, in force from 1 February 2027 (the owner's decision of 2026-12-31) | [AI_POLICY.md](../../AI_POLICY.md) |
| Nothing published, no history rewritten, no other repository changed | holds | the local branch `removecna` |
