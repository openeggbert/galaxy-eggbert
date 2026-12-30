# The baseline: the original the new version was compared with

"The original" in these documents is commit `a8b25ab188e082fe5cf61bac80817abad9e19b94` of this
repository (the tip of `develop` on 2026-12-30), built from source with these libraries at these
commits, the ones the released version 0.5.0's workflow pinned:

| Library | Commit | What it was to the game |
|---|---|---|
| CNA (`libcna/cna`) | `011460b7fb39a5288dc96060f35b39b65787bfe0` | the engine: XNA 4.0's API |
| cna-engine | `6737a1cf0895df3e4de73776ad1052e06e49541f` | camera, mesh builder, GPU meshes |
| easy-gl | `b582bd85f646678d1de38473160defed4729f323` | CNA's OpenGL renderer |
| sharp-runtime | `de06c17c1f02e480c69473b42796a7194edd17fb` | `System::` types for CNA |
| meta-gl | `333d777fadbe53613a9c2eead358ffbfe6a2ef33` | easy-gl's OpenGL loader |
| SDL3 (inside CNA) | `86296ac8f01597076979630667472a846b04ce46` | window, input, sound device |
| SDL3_mixer (inside CNA) | `3075d3eda55ce295c6919d330edb2554ff4edb5b` | sound |
| ENet (inside CNA) | `5a9c537fd464b3c6d3c55e1d3bd47588faf71b42` | the local network game |

## The computer

Debian 13, Linux 6.12.111, 16 cores, 30 GB; GCC 14.2.0, CMake 3.31.6. Two OpenGL drivers: Mesa
25.0.7 on an AMD Radeon 780M (radeonsi), and Mesa's software renderer llvmpipe under Xvfb.

## Building it again

The original does not build from the present tree. In a folder of its own (here
`build-probe/baseline/`, which git ignores):

```bash
git worktree add build-probe/baseline/galaxy-eggbert a8b25ab188e082fe5cf61bac80817abad9e19b94
cd build-probe/baseline
# cna, cna-engine, easy-gl, sharp-runtime and meta-gl cloned beside it at the commits above
cd galaxy-eggbert
cmake -S . -B build-cna-opengl3   -G Ninja -DCMAKE_BUILD_TYPE=Release -DCNA_GRAPHICS_RENDERER=OPENGL33
cmake -S . -B build-cna-opengles3 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCNA_GRAPHICS_RENDERER=OPENGLES3
```

`handbook/03-build-and-run.md` of that commit has the details. Remove the worktree with
`git worktree remove` when it is no longer wanted.

## What the original did when it was measured

- Both builds (desktop OpenGL 3.3 and OpenGL ES 3.0) draw the world, take input and play.
- `ctest`: 131 of 131 passed.
- `tools/verify_golden_frames.sh` and `tools/verify_golden_trace.sh`: passed.
- Its pictures are the same from run to run at every quality level, Ultra too, on the graphics card
  and on llvmpipe, once both runs are given the same random numbers
  (`tools/fixed_random_device.cpp`). So a comparison may ask for equality. The web version's Ultra is
  the one exception: there two runs of the original differ (see [visual-parity.md](visual-parity.md)).
- The web version compared with is the released 0.5.0, as it is on galaxyeggbert.com.
