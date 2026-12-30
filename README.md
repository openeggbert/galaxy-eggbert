# Galaxy Eggbert

Galaxy Eggbert is a faithful 3D remake of **mobile-eggbert** (a C++ port of the original
*Speedy Blupi*, a Windows Phone game from 2013): the original's rules, characters, sounds and look in
worlds designed for three dimensions, with an editor and a network game.

It is plain C++23 over SDL3 and OpenGL ES 3.0, without an engine: the graphics, sound, input and
network code is the game's own and small enough to read. It runs on Linux, Windows, Android and in a
browser.

| Read | For |
|---|---|
| [CURRENT.md](CURRENT.md) | what works today, on what it was tried, what is open |
| [docs/handbook/](docs/handbook/README.md) | how the project works; start here to change something |
| [CHANGELOG.md](CHANGELOG.md) | what changed for players |
| [docs/migration/](docs/migration/README.md) | how the game left the CNA engine in December 2026, and the proof |
| [docs/provenance/](docs/provenance/README.md) | whose code, pictures and sounds these are, and their licences |

## Build and play (Linux)

```bash
git clone https://github.com/openeggbert/galaxy-eggbert.git
cd galaxy-eggbert
git submodule update --init            # MetaGL, SDL3, SDL3_mixer, ENet: into third_party/
cmake --preset linux
cmake --build --preset linux
ctest --preset linux
cd build && ./GalaxyEggbert            # start it from there: it finds its data beside itself
```

It needs CMake 3.25, Ninja, GCC 14 and the headers of X11, Wayland and the sound systems; the package
list, the other platforms and all options are in
[docs/handbook/03-build-and-run.md](docs/handbook/03-build-and-run.md).

| Platform | Preset | Graphics |
|---|---|---|
| Linux | `linux` | OpenGL ES 3.0 or desktop OpenGL 3.3, the same program |
| Windows | `windows` (built on Linux, MinGW-w64) | desktop OpenGL 3.3 |
| Web | `web` (Emscripten) | WebGL 2 |
| Android | the Gradle project in `android/` | OpenGL ES 3.0 |

What each was tried on, and what was not tried, is in
[docs/migration/verification.md](docs/migration/verification.md).

## Where things are

| Folder | |
|---|---|
| `src/GalaxyEggbert/` | the game: `App/` the program, `Game/` rules and drawing, `Editor/`, `Net/`, `Worlds/`; under them `Math/`, `Render/`, `Platform/`, `Input/`, `Audio/`, `Assets/` |
| `include/GalaxyEggbert/` | the world's data model and the original's enums |
| `third_party/` | the four libraries, git submodules pinned by commit |
| `worlds3d/`, `Content/`, `textures3d/`, `avatars3d/` | the worlds, sheets and sounds, textures, 3D models |
| `tests/`, `tools/` | tests; generators of worlds and models, and the checking scripts |
| `docs/`, `plans/` | the handbook and records; the fidelity audit and plans |

`../mobile-eggbert`, beside this repository, is the read-only reference: whatever Galaxy Eggbert does
like Speedy Blupi is checked against it. It is not needed to build or play.

## Older documents

[NEXT.md](NEXT.md), [plan.md](plan.md), [easy3d.md](easy3d.md) and most of [handoff.md](handoff.md) are logs of
earlier work and name engines the game no longer uses (Simple3D, easy-3d, CNA, cna-engine). They are
kept as history.

## Contributing

Changes are written by people, not by AI: [AI_POLICY.md](AI_POLICY.md). Conventions are in
[docs/handbook/07-contributing.md](docs/handbook/07-contributing.md).

## Licence

GNU General Public License, version 3: [LICENSE](LICENSE). See [docs/provenance/licences.md](docs/provenance/licences.md)
for the game data and the libraries.
