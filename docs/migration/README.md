# The migration to native C++23 (December 2026)

Until 0.5.0 Galaxy Eggbert was written against CNA, a C++ reimplementation of Microsoft's XNA 4.0
API. In December 2026 the game was moved off it: it is now plain C++23 over SDL3 and OpenGL ES 3.0,
with MetaGL as the typed OpenGL loader. These files say what was done, what was checked and what is
still open.

| File | What it answers |
|---|---|
| [baseline.md](baseline.md) | What exactly was the original everything was compared with, and how is it built again? |
| [architecture.md](architecture.md) | Why does the new code look the way it does? |
| [dependency-migration.md](dependency-migration.md) | What did each removed library do for the game, and what does it now? What is gone? |
| [verification.md](verification.md) | What was run, on what, with which result? What was not run? |
| [visual-parity.md](visual-parity.md) | How were the pictures compared, and where do they differ? |
| [review.md](review.md) | What did others find when they read the finished port, and what became of it? |
| [handover.md](handover.md) | What remains, and where does a person start? |
| [apple-via-angle.md](apple-via-angle.md) | What would a macOS or iOS version need? (Nothing of it exists.) |

How the game works today is in the [handbook](../handbook/README.md), not here: these files are a
record and are not kept up to date with later changes.
