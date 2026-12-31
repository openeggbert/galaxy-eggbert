# What the migration leaves to people

The game no longer needs CNA. This is what is missing, what nobody has looked at yet, and where to begin.

## Decisions for the owner

1. **A server for the players.** The game can play through one (Linux and Windows), but none runs for it. Whether
   there is to be a public one, and who runs it, is open. `tools/server/galaxy-server.sh install` sets one up on a
   rented Linux computer ([handbook, chapter 10](../handbook/10-server.md)); nobody has done it yet. **Keep the
   server's source**: its repository on GitHub is archived, the owner has a Git bundle of it (commit `be2f92a`).
2. **The licence question** in [licences.md](../provenance/licences.md) is as open as it was; removing CNA took one
   of its parts away.
3. **The release.** The code is at 0.6.0, with its changelog and release notes. Nothing was pushed or published. What
   is left is the date in `CHANGELOG.md`, bringing the local branch `removecna` to `develop`, a dry run of the workflow
   and the tag ([releasing.md](../releasing.md)).

## With a date

**March 2027**: until then mbedTLS 3.6 gets repairs from its makers. The Linux program uses it for the encryption of
games through a server. Afterwards the game has to go to mbedTLS 4 ([backlog](../handbook/08-backlog.md)). Whoever does not
get to it can leave such games out of a release: `GALAXY_EGGBERT_SERVER_GAMES` in `cmake/Dependencies.cmake`.

## To be tried by a person

| What | Why |
|---|---|
| The game on a real Windows | it only ran in Wine |
| The game on a real phone: speed, touch, sound, turning the phone, a call during play | it only ran on a virtual one, by software |
| The same phone's accelerometer, and whether the game still freezes at times | both were reported from a phone with 0.5.0 and never reproduced; the code below them is new now |
| **Listen**: music, effects, volume, loops (helicopter, jeep, tank) | every run was silent |
| A game through a server on the internet, the players in different places | only tried with a server on the same computer |
| Signing in from a real Windows, also at a server with a false certificate: it must refuse | Wine accepts any certificate |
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
export SDL_AUDIODRIVER=dummy           # no sound
xvfb-run -a -s "-screen 0 1280x720x24" tools/verify_golden_frames.sh build
xvfb-run -a -s "-screen 0 1280x720x24" tools/verify_golden_trace.sh build
```

For anything that touches drawing, also compare with a build from before the change:
`tools/compare_builds.py` and `tools/compare_screens.py` ([testing](../handbook/04-testing.md)).
