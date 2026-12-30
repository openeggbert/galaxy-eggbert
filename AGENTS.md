# AI.md — Galaxy Eggbert project instructions for AI

These instructions supplement the AI Contribution Policy in `AGENTS.md`. They do not authorize
edits, commits or pushes by themselves; where they seem to differ from the policy, the policy wins.

## Current direction lock

Galaxy Eggbert is a faithful 3D remake of `mobile-eggbert` / *Speedy Blupi*. The sole game target
is `GalaxyEggbert`: C++23 over SDL3, SDL3_mixer, ENet and MetaGL (git submodules in `third_party/`),
without an engine. The owner decided it in December 2026 and it replaced CNA, cna-engine, easy-gl and
sharp-runtime (`docs/migration/`). Do not bring them back, put another engine or an XNA-like layer in
their place, or add a library without the owner's approval.

Earlier states are in git: 0.5.0 on CNA at the tag `v0.5.0`, the one before CNA at `4afd53e`.

Read `CURRENT.md` first for verified current state, `docs/handbook/` for how the project works,
`docs/migration/handover.md` for what the move off CNA left open, `handoff.md` for the log of the work
before it, and `plans/GALAXY_EGGBERT_COMPLETION.md` for the active completion plan
(direction, art fidelity, inventories, milestones); `plan.md` is the historical log and detailed
task inventory. `NEXT.md` is obsolete (frozen history since
2026-10-24); do not add to it. `easy3d.md` is an older migration's analysis, not current build
guidance.

## Faithful-remake rules

- Every gameplay feature must trace to confirmed `mobile-eggbert` behavior. Do not invent
  mechanics from plausibility.
- `../mobile-eggbert` is read-only: never modify it, even temporarily. Copying code/data tables,
  enum values, byte layouts, or sprite-frame tables into this repository requires explicit
  user approval; since 2026-10-25 a standing approval covers small data tables needed for
  fidelity (glyph widths, animation and timing tables), citing the source. Larger code still
  needs asking.
- Reusing approved media assets by their existing paths is allowed where already established.
  Do not add new copied asset sets without approval.
- Preserve real numeric IDs (`ObjectType`, block icons, sound channels); they encode reference
  data.
- The in-game 3D world editor is the one approved exception: editor UX may be invented, but it
  must not introduce new gameplay behavior. Its palette/order and interaction should follow the
  Eggbert 2 editor where specified, with documented Galaxy-only additions such as background
  selection.
- Multiplayer is approved (the owner, 2026-11-10) although `mobile-eggbert` has none: its source of
  truth is Speedy Blupi 2 / Speedy Eggbert 2's network game as `../blupi_recon` reconstructs it (SB1
  where SB2 is silent), the original's evident defects not reproduced. It was developed on the
  `multiplayer` branch and merged into `develop` on the owner's acceptance (2026-11-11); the AI
  policy is introduced after it. Decisions: `plans/audit/owner_questions.md` Q-019, design
  `plans/plan_gemultiplayer.md`.
- Real 3D worlds are hand-authored as original tile-based 3D designs. Mobile Eggbert's maps
  give identity, theme and mechanics only: no 2D-to-3D conversion or extrusion, no 2.5D.
- Models and animations come from the original Ray Dream sources (`../speedyblupi-data`)
  whenever they can be recovered; never a modernized redesign
  (`plans/GALAXY_EGGBERT_COMPLETION.md` §2).

## Repository boundaries

- Do not modify `../mobile-eggbert`, any other repository beside this one, or anything in
  `third_party/`, unless the user explicitly scopes it into the task.
- Keep `InteractionSystem` free of controller, camera, and graphics dependencies.
- Keep engine-independent world data under `include/GalaxyEggbert/` and
  `src/GalaxyEggbert/Worlds/`.
- OpenGL is called in `src/GalaxyEggbert/Render/` only, always through MetaGL; SDL in `Platform/`, `Input/`,
  `Audio/`, `App/` and `Render/Image.cpp`. No branches on the OpenGL variant in game logic.
- Reuse existing engine-independent code and verification tests before re-deriving math or
  reference behavior; see `missing.md`.

## Source layout

- `src/GalaxyEggbert/App/` — the program: `main.cpp` and `GalaxyEggbertGame`, split by topic:
  `GalaxyEggbertGame.cpp` (constructor, vehicles, sounds, cheats), `...Loop.cpp` (the loop and its
  clock), `...Net.cpp` (the network game), `...Load.cpp`, `...Demo.cpp`, `...Missions.cpp`, `...Update.cpp` (UpdateTick and its steps:
  UpdateTickScreens/UpdateScreenPlay, UpdateTickWorld, UpdateTickActions, UpdateTickEvents,
  UpdateTickCamera),
  `...Scene.cpp` (the SceneFrame: what the world draws), `...Draw.cpp` (the frame); shared
  file-local helpers in `GameHelpers.hpp`/`GameInternal.hpp`. The world is drawn by
  `src/GalaxyEggbert/Game/WorldRenderer` from the SceneFrame (renderers.md).
- `src/GalaxyEggbert/{Math,Platform,Render,Input,Audio,Assets,Net}/` — what the game stands on
  (`docs/handbook/02-architecture.md`).
- `include/GalaxyEggbert/`, `src/GalaxyEggbert/Worlds/` — engine-independent world/data model.
- `include/GalaxyEggbert/BlockDefinitionRegistry.hpp` — authoritative backend-independent voxel
  definition table; render/collision/gameplay consumers must not duplicate its classifications.
- `src/GalaxyEggbert/Game/` — canonical game implementation in namespace
  `GalaxyEggbert::Game`; `ObjectDefinitionRegistry` is the authoritative MoveObject type/visual/
  capability table. Keep game-owned names free of the legacy `GE` prefix.
- `src/GalaxyEggbert/Editor/` — shared editor implementation in namespace
  `GalaxyEggbert::Editor`; keep editor-owned names free of the legacy `GE` prefix.
- `include/GalaxyEggbert/Def/` — shared game definitions in namespace `GalaxyEggbert::Def`.
- `tools/` — generators and scripted verification executables.
- `mobile-eggbert-reference/` — researched behavioral/source-of-truth notes.
- `worlds3d/` — hand-authored `.vwr` worlds.
- `Content/`, `textures3d/`, `avatars3d/` — runtime assets.

## Build and verification

The owner normally builds and runs the tests; build only when the owner asks for it. Then use at
most four parallel compile jobs (the owner, 2026-11-12), the shared ccache and the build tree
`build/`. Configure that tree only when it does not exist yet or is broken, as
`docs/handbook/03-build-and-run.md` describes:

```bash
export CCACHE_DIR=/rv/cnaccache CCACHE_BASEDIR=/rv
cmake --build build --target GalaxyEggbert --parallel 4
ctest --test-dir build -j4 --output-on-failure
```

Every test is expected to pass. Run the game from its build directory because runtime asset paths are relative:

```bash
cd build
./GalaxyEggbert
```

For risky rendering/editor changes, add or update a pure-logic verifier when possible and perform
a proportional live/screenshot check. Do not claim visual parity from compilation alone.

## Working practices

- Preserve unrelated user changes in a dirty worktree.
- Keep changes within the authorized scope. Update `CURRENT.md`, `handoff.md` or `plan.md` only
  when the task includes it or their documented ownership requires it.
- The four-job limit applies to every build, including packaging and cross-builds.
- Avoid redundant fresh build trees and compiler caches; SSD write volume matters on this
  workstation.
- Never create, amend or rewrite commits (`AGENTS.md`, *Git commits*); propose a commit message
  instead. Push, publish or merge only when the owner explicitly asks.
- A proposed commit message carries no AI trailer: no `Co-Authored-By: Claude ...`, no "Generated
  with Claude Code" line. Attribution is deliberately disabled in the Claude Code settings; do not
  add it from habit, also not after a context compaction. AI use is disclosed in the pull
  request's *AI assistance* section instead (`.github/PULL_REQUEST_TEMPLATE.md`), as `AGENTS.md`
  requires.
