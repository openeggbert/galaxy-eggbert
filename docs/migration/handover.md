# What the migration leaves to people

The game no longer needs CNA. This is what is missing, what nobody has looked at yet, and where to begin.

## Decisions for the owner

1. **Internet play through a server is missing.** 0.5.0 had it by way of CNA: accounts and games over
   HTTPS and WebSocket (`https://<server>/cna/v1`). The game has no HTTPS of its own, so it needs a new library,
   for example libcurl. The owner decided on 2026-12-31 that it is to be finished; the library is still to be
   chosen. The server's source is there now (a Git bundle of the owner's, commit `be2f92a`; it builds and runs).
   Until the client is done the *Server* button is not shown.
   `tools/server/galaxy-server.sh` and `tools/net_internet.sh` are kept for it.
2. **The licence question** in [licences.md](../provenance/licences.md) is as open as it was; removing CNA took one
   of its parts away.
3. **The release.** The next version is 0.6.0, after internet play is done (the owner, 2026-12-31). Nothing was pushed
   or published. The work is on the local branch `removecna`.

## To be tried by a person

| What | Why |
|---|---|
| The game on a real Windows | it only ran in Wine |
| The game on a real phone: speed, touch, sound, turning the phone, a call during play | it only ran on a virtual one, by software |
| The same phone's accelerometer, and whether the game still freezes at times | both were reported from a phone with 0.5.0 and never reproduced; the code below them is new now |
| **Listen**: music, effects, volume, loops (helicopter, jeep, tank) | every run was silent |
| A gamepad, plugged in and out during play | only tested with simulated input |
| The whole screen (F11 or Setup) on a real desktop, on two monitors too | compared only on a virtual screen with a window manager of a few lines |
| Firefox and Safari | only Chrome was used |
| The workflows on GitHub, on a branch, before a release | never run there |

## Known and left as it is

- On the web, leaving for another tab during a mission does not keep the mission, as in 0.5.0.
- A tap shorter than one picture is lost, as in 0.5.0. It matters only at a few pictures a second.
- Without a usable OpenGL the program ends with a message and an abort, not with a window that explains it.
- On the AMD card with Low or Medium, about one picture in twelve thousand has a spot of a few pixels, with 0.5.0 too
  ([visual-parity.md](visual-parity.md), *Where they differ*).
- `src/GalaxyEggbert/Worlds/test_worlds.cpp` is in no build; it was not in the original's either.
- `InteractionSystem.cpp`, `BlupiController.cpp` and the `GalaxyEggbertGame*.cpp` files are long. They were moved
  as they were, so that the behaviour could be compared line by line.

## Where to begin

A good first task: **play the first world on a real Windows with the sound on**, and write down what differs from
0.5.0. It needs no programming and answers the largest open question.

A good first change in the code: the message when there is no usable OpenGL, shown with
`SDL_ShowSimpleMessageBox`. It touches `App/main.cpp` only.

To learn the code, read [the handbook](../handbook/README.md) in order, then follow one picture from
`GalaxyEggbertGame::RunFrame()` in `App/GalaxyEggbertGameLoop.cpp` to `Game/WorldRenderer.cpp`.

## Checking a change

```bash
cmake --build build --parallel 4 && ctest --test-dir build -j4
tools/verify_golden_frames.sh && tools/verify_golden_trace.sh
```

For anything that touches drawing, also compare with a build from before the change:
`tools/compare_builds.py` and `tools/compare_screens.py` ([testing](../handbook/04-testing.md)).
