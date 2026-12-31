# Do the pictures look the same?

The rule was: the same moment of the game, drawn by the original and by the new program with the same
driver and settings, pixel by pixel. What the original is, says [baseline.md](baseline.md).

## How

Three things make two programs show the same moment, without a change in either:

- the same random numbers (`tools/fixed_random_device.cpp`, put before the program),
- the same steps of 1/60 s: autoplay scripts in the worlds, and for menus and the editor a clock that goes on by
  one picture's time a picture (`tools/scripted_player.cpp`),
- the same files: both use this repository's `Content/`, `avatars3d/`, `textures3d/`, `worlds3d/`.

The original was compared with itself first, to know what a difference means. On llvmpipe it is the same from run
to run. On the card too, but for a rare spot: of 24 406 pictures of whole worlds drawn twice, one differed.

| Tool | Compares |
|---|---|
| `tools/verify_golden_frames.sh` | five fixed scenes with the pictures kept in `tests/golden/` |
| `tools/compare_builds.py` | whole worlds, played by `tools/autoplay/`: pictures, trace, sounds, end |
| `tools/compare_screens.py` | menus, HUD, pause, editor, window sizes, by the steps in `tools/screens/` |
| `tools/compare_pictures.py` | two folders of pictures: changed pixels, MAE, RMSE, SSIM, a heat map |

## Results

"Same" means no pixel different, unless the row says otherwise. *Card* is an AMD Radeon 780M, *llvmpipe*
Mesa's software renderer.

| What | Where | Result |
|---|---|---|
| Golden frames, 5 levels | llvmpipe, OpenGL 3.3 and ES 3.0 | same |
| Golden frames, 5 levels | Windows build in Wine, OpenGL 3.3 | same |
| Golden frames, 5 levels | the web version in Chrome against the released 0.5.0 | same; Ultra with a steady clock, see below |
| First three pictures of all 78 worlds, 5 levels | card, OpenGL 3.3 and ES 3.0 | same, 780 of 780 runs |
| All 78 worlds played through, 5 levels, 27 020 pictures | card, OpenGL 3.3 | 386 of 390 runs the same; the four others below. High and Ultra: no pixel different |
| All 78 worlds played through, 5 levels, 27 020 pictures | card, OpenGL ES 3.0 | 388 of 390 runs the same; the two others below. High and Ultra: no pixel different |
| Menus, Setup, HUD, pause, cheats, editor | llvmpipe, OpenGL ES 3.0, Off and Medium | same, 81 pictures |
| Menus, Setup, HUD, pause, cheats | llvmpipe, OpenGL 3.3 | same, 47 pictures |
| Menus, Setup, HUD, cheats in windows of 1280x720 and 1000x1000 | llvmpipe, OpenGL 3.3 | same, but for one pixel by 1 of 255 in one picture |
| Menus and HUD with High at 1280x720, and with the touch controls | llvmpipe, OpenGL 3.3 | same |
| Menus, HUD and cheats with the 2x textures at 1920x1080 | llvmpipe, OpenGL 3.3 | same, but for one pixel by 1 of 255 in one picture |
| Menus and HUD with Ultra at 1280x720 | llvmpipe, OpenGL 3.3 | at most 192 pixels of a picture by 1 or 2 of 255; the original differs from itself there too |
| The whole screen (1280x720) and back, twice | llvmpipe, both OpenGL variants | same |
| Editor | llvmpipe, OpenGL 3.3 | the highlighted cube differs, see below |

The played worlds were compared with an allowance: a picture passes when at most 64 pixels differ, each by
1 of 255. High and Ultra needed none of it. In Off, Low and Medium 102 pixels in 84 of the 27 020 pictures made
use of it, at most 5 in one picture; with OpenGL ES 3.0 the same number as with OpenGL 3.3.

## Where they differ

| Where | How much | Why |
|---|---|---|
| Editor, the cube that marks the aimed block, desktop OpenGL only | up to 366 pixels | The original drew it from triangles in wireframe and so showed their diagonals. OpenGL ES has no wireframe; there the original drew the 12 edges. The new version draws the 12 edges everywhere. |
| World 41, Medium, card, both OpenGL variants | 4 pixels of one picture by 1 or 2 of 255 | The same in every run; most likely rounding, as the shaders are not word for word the original's |
| Spots on the card, Low and Medium only, both OpenGL variants (worlds 46, 60, 70, 105, 113, 199) | 8 in about 96 000 pictures: 2 to 36 neighbouring pixels of one picture, for one picture | A hidden surface shows through a nearer one. Never twice in the same place, never on llvmpipe, and the original has them too, so most likely the card's or its driver's. The original had 2 and the new version 6 in equally many pictures: too few to say whether that is chance |
| The web's Ultra, in ordinary runs | a mean of 7 of 255, as much as two runs of the original differ from each other (5 to 8) | Ultra smooths edges by moving every picture by its own fraction of a pixel, and a browser does not draw equally many each time. With a steady clock and one picture skipped at the start (`STEADY_CLOCK=1 SKIP_PICTURES=1`, `tools/web_play.mjs`) **no pixel differs**: the original draws one picture less before the first step |
| Setup, *Frame rate*, in a window the player made larger or smaller | the window's size | The original put the window back to 800x480 when this was changed; the new version leaves it as it is |
| Multiplayer, signing in at a server | the whole screen | CNA's own window asked there; now it is the game's keyboard screen, as for an address |
| The web page around the game | no black outline; it follows the window's size | A new page (`cmake/web/shell.html`) |
| Linux without `GALAXY_GRAPHICS` | a mean of 0.17 of 255 against OpenGL 3.3 | The program now asks for OpenGL ES 3.0 first. With the same OpenGL the pictures are the same as the original's |
| Main menu | the date of the build | |

The world played by the program was compared too: positions, events, sounds and the end agree in every
run of the table.

## Looking at them again

`tools/compare_screens.py` and `tools/compare_builds.py` write every pair of pictures into
`build-probe/`; [the handbook's chapter on testing](../handbook/04-testing.md) has the commands. What is left of this
comparison is on the owner's computer in `build-probe/evidence/`, which git ignores: every pair of pictures that
differed (`differences/`, with `list.tsv`), `screens/`, `web*/`, `android/`, `angle/`, and the tables, traces and logs of all
runs. The pictures that were the same were deleted on 2026-12-31 (64 GB).
