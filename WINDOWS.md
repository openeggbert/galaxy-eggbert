# Windows

The Windows version is built on Linux with MinGW-w64 (Debian: `g++-mingw-w64-x86-64`), one program
file without DLLs of its own:

```bash
git submodule update --init --depth 1
cmake --preset windows
cmake --build --preset windows
```

`build-windows/` then holds `GalaxyEggbert.exe` beside its data folders. The program contains SDL3,
SDL3_mixer, ENet, libcurl and the C++ runtime; it needs only the DLLs every Windows has and a graphics driver
with OpenGL 3.3. A player's files are in `%LOCALAPPDATA%\Galaxy Eggbert`.

## The package

```bash
tools/release/make_windows_zip.sh build-windows build-probe/release
```

makes `GalaxyEggbert-<version>-windows-x86_64.zip` (the program, the data, the licences,
`packaging/README-windows-bundle.md` as `README.md`; about 140 MB) and refuses a program that needs a DLL
from outside Windows. A console window is hidden; the log goes to the console the game was started from.

## Trying it with Wine

```bash
export WINEPREFIX=$PWD/build-probe/wine WINEDEBUG=-all SDL_AUDIODRIVER=dummy
ctest --test-dir build-windows -j4                       # CMake starts the .exe files through Wine
cd build-windows && SDL_VIDEODRIVER=windows xvfb-run -a wine ./GalaxyEggbert.exe --mission 11
```

A network game between a Windows player in Wine and Linux ones on the same computer:
`NET_WINDOWS=<this build> NET_WINDOWS_PLAYERS="Ann ..." tools/net_players.sh ...`
([handbook, chapter 9](docs/handbook/09-multiplayer.md)).

## What was tried, what was not

Tried with Wine 10 and Mesa's software renderer, 2026-12-30: the tests, the golden pictures at all effect
levels (every pixel as on Linux), network games with Linux players both ways, the package.

Games through a server ([chapter 10](docs/handbook/10-server.md)) use Windows' own encryption and its list of
trusted authorities. **Wine accepts any certificate**, also a false one: do not sign in at a server on the internet
with the Windows program in Wine; the Linux program checks. That a real Windows refuses a false one is what its
documentation says and nobody has tried here.

**Never tried on a real Windows**: a graphics driver of AMD, Intel or NVIDIA, sound, a gamepad, the
firewall's question at the first network game, a build made on Windows itself. OpenGL ES 3.0 (through
ANGLE's DLLs) is possible by design and untried; Wine does not offer it.
