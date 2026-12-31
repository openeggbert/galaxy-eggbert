# Galaxy Eggbert handbook for human authors

Galaxy Eggbert is a faithful 3D remake of *Mobile Eggbert* (the C++ port of *Speedy Blupi*, a
2013 Windows Phone game), written in C++23 over SDL3 and OpenGL ES 3.0. This handbook is for a developer who knows
C++ and Python, has never seen this repository, and will make changes by hand.

It is a condensed guide, not a replacement for the rest of the documentation. Every statement was
checked against the source tree, `CMakeLists.txt`, the scripts and the tools as of **2026-11-07**;
chapters 1 to 4 again on **2026-12-30**, after the game had moved off the CNA engine to its own code
([the record of that](../migration/README.md)). Where something could not be checked it says "not
verified". Many older
documents in the repository (`handoff.md`, `plan.md`, `plans/`, the code comments) are long
working logs; use them for history and evidence, and use this handbook to find your way in.

## Reading order

| File | Read it for |
|---|---|
| [01-overview.md](01-overview.md) | what the project is, the rules a contributor must keep, the repository map, a glossary |
| [02-architecture.md](02-architecture.md) | the game host, the engine-independent model, a frame's flow, the registries, rendering, the editor, the autoplay harness |
| [03-build-and-run.md](03-build-and-run.md) | prerequisites, configure/build/run, Windows, Android, web, the build-hygiene rules |
| [04-testing.md](04-testing.md) | ctest suites, golden frames and trace, autoplay scripts, live QA, the checking scripts |
| [05-worlds.md](05-worlds.md) | the `.vwr` format, generating and checking worlds, the authoring rules, the in-game editor |
| [06-assets-and-tools.md](06-assets-and-tools.md) | where models, textures, sounds and music come from and the scripts that produce them |
| [07-contributing.md](07-contributing.md) | coding conventions, commit messages, the ledgers in `plans/audit/`, upstream bugs, release status |
| [08-backlog.md](08-backlog.md) | everything still open at the end of the agent work, who has to act, where the evidence is |
| [09-multiplayer.md](09-multiplayer.md) | the network game: playing it, over the internet by an address, a server or ZeroTier, its code and tests |
| [10-server.md](10-server.md) | the server for internet games (cna-gamer-services-server): installing it on a Linux host, the players' accounts, keeping it |

## First hour

1. Read [01-overview.md](01-overview.md), sections "The rules" and "Repository map".
2. Fetch the libraries (`git submodule update --init --depth 1`) and build
   ([03-build-and-run.md](03-build-and-run.md)).
3. Run `ctest` (under a minute once built).
4. Run the game from its build directory and walk through world 001, then `--mission 999` (the
   showcase) and `--mission 998` (the gallery of every block and object).
5. Skim one generator (`tools/worlds/world012.py`) and its brief (`plans/briefs/world012.md`):
   they show how a world is authored and verified end to end.

## Where the project's own documents fit

| Document | What it is | Trust |
|---|---|---|
| `CURRENT.md` | verified state, limitations, open work | the status source, but parts of its tables are older than its header date (see [07-contributing.md](07-contributing.md)) |
| `handoff.md` | a long log of where work stood and which commands were used | useful evidence; partly historical |
| `plan.md`, `NEXT.md` | historical task inventory and migration write-ups (`NEXT.md` is frozen) | history only |
| `plans/GALAXY_EGGBERT_COMPLETION.md` | the completion plan: direction, art-fidelity policy, defect list D1-D60, milestones | the design intent |
| `plans/GALAXY_EGGBERT_FIDELITY_AUDIT.md`, `plans/audit/` | the fidelity audit and its ledgers | evidence for every fixed difference |
| `plans/briefs/worldNNN.md` | one design brief per campaign world | read before touching that world |
| `World Format.md` | the `.vwr` binary format | accurate for what ships; has a hypothetical "future header" section |
| `mobile-eggbert-reference/` | researched notes on Mobile Eggbert's behaviour | background; check against the reference code |
| `upstream_bugs.md` | defects found in sibling repositories (`UB-NNN`) | live list |
| `AI_POLICY.md` | the project is written by people, without AI | authoritative |
| `AGENTS.md`, `CLAUDE.md` | tell AI tools that they may not change anything here; the project's rules, which stood there until December 2026, are in chapters 1, 3 and 7 | |
| `ANDROID.md`, `WINDOWS.md`, `packaging/README-linux-bundle.md` | platform notes | see [03-build-and-run.md](03-build-and-run.md) |

## Conventions in this handbook

- Paths are relative to the repository root unless they start with `../`, which means a sibling
  repository next to this one.
- Commands are meant to be run from the repository root.
- "Original" or "the reference" means Mobile Eggbert (`../mobile-eggbert`), whose C++ source is the
  authority for gameplay.
