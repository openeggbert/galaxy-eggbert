# Third-party code and data

What this repository depends on, vendors or embeds, and the licence each carries. Every licence is
tagged with where the statement comes from:

- **[recorded here]**: a file or comment in this repository says it.
- **its `LICENSE`**: read from the file in the submodule.
- **[general knowledge]**: the licence of a well-known project, from the auditor's general knowledge,
  not from any file in the workspace. The owner should verify these before relying on them.

This is not legal advice and does not decide whether the combinations are permitted.

## 1. Summary

As of 2026-12-31, after the game left CNA. The versions and commits are those of the git submodules;
the licence texts of what is inside the program go with every package (`packaging/THIRD_PARTY.txt`).

| Item | Role | How it enters | Licence | Source of the statement |
|---|---|---|---|---|
| **MetaGL** v0.4.2 | OpenGL's functions with types | submodule `third_party/meta-gl`; in the program | MIT, (c) 2026 Robert Vokac; holds Khronos' OpenGL headers (MIT) | its `LICENSE`, `third_party/Khronos/LICENSE-MIT.txt` |
| **SDL3** 3.4.22 | Window, input, sound device, PNG files | submodule `third_party/SDL`; in the program, on Android `libSDL3.so` with its Java part | zlib, (c) Sam Lantinga | its `LICENSE.txt` |
| **SDL3_mixer** 3.2.6 | Sounds and music | submodule `third_party/SDL_mixer`; in the program. Only its WAV reader and stb_vorbis are switched on (`cmake/Dependencies.cmake`) | zlib; stb_vorbis public domain or MIT | its `LICENSE.txt`, the head of `stb_vorbis.h` |
| **ENet** (commit `5a9c537f`) | The network game's connections | submodule `third_party/enet`; in the program, not on the web | MIT, (c) 2002-2024 Lee Salzman | its `LICENSE` |
| **libcurl** 8.24.0 | HTTPS and WebSocket, for games through a server | submodule `third_party/curl`; in the program on Linux and Windows. Everything but HTTP and WebSocket is switched off (`cmake/Curl.cmake`) | curl licence (like MIT), (c) 1996-2026 Daniel Stenberg and contributors | its `COPYING` |
| **mbedTLS** 4.1.2 with **TF-PSA-Crypto** 1.1.2 | libcurl's encryption on Linux; Windows has its own | submodules `third_party/mbedtls` and `third_party/tf-psa-crypto`, and 11 files of the release's archive that are not in its Git (`third_party/mbedtls-generated`); in the Linux program | Apache-2.0 or GPL-2.0-or-later, as one chooses; taken under Apache-2.0 | its `LICENSE` |
| **GoogleTest** 1.14.0 | Unit tests | downloaded by CMake when the tests are built; never shipped | BSD-3-Clause | [general knowledge] |
| Linux system libraries (X11, Wayland, PulseAudio, PipeWire, ALSA and others) | What SDL talks to; loaded when the game runs, not shipped | the list in `.github/workflows/ci.yml` | Various | [recorded here] |
| **Doxygen** | Optional documentation target | `find_package(Doxygen)` | GPL-2.0-or-later (tool only; its output is not shipped) | [general knowledge] |
| **Emscripten** | Web build | `cmake/web/shell.html`, `--preload-file` | MIT / UIUC | [general knowledge] |
| **Gradle 8.12, Android Gradle Plugin 8.7.3, NDK r29, compileSdk 35** | Android build | `android/gradle/wrapper/gradle-wrapper.jar` is committed (a binary); plugin from Google/Maven Central | Apache-2.0 (Gradle, AGP); NDK has its own licences | [general knowledge]; versions [recorded here] |
| **Python packages** `numpy`, `Pillow`; **Blender** `bpy` | Tool scripts only (`numpy` 32 imports, `PIL` 19, `bpy` 1, in `tools/`) | No `requirements.txt` or other manifest exists; versions are not recorded | BSD-3 (numpy); HPND (Pillow); GPL (Blender) | [general knowledge] |
| **ffmpeg (program), fluidsynth (libfluidsynth), xvfb-run, xdotool, ImageMagick (`import`, `convert`), ccache, ninja** | Tool scripts and QA (`render_music.py`, `qa_live.sh`, `verify_golden_frames.sh`) | Host programs, not vendored | Various | [general knowledge] |
| **Comic Relief** (font, Regular) | `tools/make_text_glyphs.py` renders the Cyrillic letters of text.png's glyphs 218-267, and æ Æ ø Ø and the Greek ones of 268-324, from it (2026-11-12) | Not in the repository: `~/deps/fonts/ComicRelief-Regular.ttf` (from `github.com/google/fonts`, `ofl/comicrelief`), or the path in `COMIC_RELIEF` | SIL OFL 1.1, Copyright 2013 The Comic Relief Project Authors; the OFL covers the font, not the pictures drawn with it | [recorded here] |
| **TimGM6mb.sf2** (General MIDI soundfont) | Rendering the music (see section 3) | **Not recorded in the repository.** `render_music.py` defaults to `/usr/share/sounds/sf2/default-GM.sf2`. On the workstation where this audit ran that path resolves (via Debian alternatives) to `TimGM6mb.sf2` from the Debian package `timgm6mb-soundfont`. Whether it was the soundfont actually used for the committed OGG files **cannot be determined from the repository**. | GPL-2 per that package's `copyright` file: "I created some of the samples myself and all others are either public domain or fall under the terms of the GNU General Public License" | observed on the audit machine in `/usr/share/doc/timgm6mb-soundfont/copyright`; not a repository record |

No third-party code is copied into `src/`, `include/` or `tools/`.

## 2. What the game took over from the libraries it left

Up to 0.5.0 the program linked CNA (Ms-PL, derived in part from FNA, Ms-PL, (c) 2009-2021 Ethan Lee and
the MonoGame Team), cna-engine, easy-gl and sharp-runtime (MIT, (c) 2026 Robert Vokac and contributors).
None of their files is in this repository. So that the game looks the same and plays with 0.5.0, these
files were written, with an AI agent, after reading the libraries' sources, and do what those did:

| File here | Follows |
|---|---|
| `src/GalaxyEggbert/Math/` | CNA's `Matrix`, `Quaternion`, `Vector3`: which products are summed in which order |
| `src/GalaxyEggbert/Render/Material.cpp` | the light, fog and skinning formulas of XNA's `BasicEffect`, `AlphaTestEffect` and `SkinnedEffect` as CNA has them |
| `src/GalaxyEggbert/Render/Camera.*`, `MeshBuilder.*` | cna-engine's camera and mesh builder |
| `src/GalaxyEggbert/Assets/SkinnedModel.cpp`, `tools/rd4_to_gltf/export_model.py` | the file format of CNA's `SkinnedModelEXT` and what its converter writes |
| `src/GalaxyEggbert/Net/LanProtocol.*`, `LanSession.*` | the packets of CNA's local network sessions |
| `src/GalaxyEggbert/Net/ServerProtocol.*`, `RelayLink.*` | the protocol of cna-gamer-services-server, after the description in its repository |

`packaging/THIRD_PARTY.txt` says so to players. Whether any of it is a derived work under the Ms-PL is for
the owner or a lawyer to judge ([licences.md](licences.md), question 6).

## 3. Third-party and external data in the repository

| Item | Where | What the repository records | Licence |
|---|---|---|---|
| Khronos "Fox" model, converted to CNA's skinned format | `avatars3d/blupi_placeholder/` (9 files) | `README.md`: model by PixelMannen (https://opengameart.org/content/fox-and-shiba); rigging and animation by @tomkranis on Sketchfab; glTF conversion by @AsoboStudio and @scurest; source `KhronosGroup/glTF-Sample-Models` `2.0/Fox`; converted by CNA's `convert_avatar.py` (the former engine's) with a synthetic index buffer | Model: CC0 1.0. Rigging and animation: **CC BY 4.0, attribution required** (the README says so). The attribution lives only in that directory's README; the game uses it only as a fallback when `avatars3d/blupi/` is missing. [recorded here] |
| General MIDI soundfont used for the music renders | not in the repository | see section 1 | see section 1 |
| Original game's music (MIDI), sprites, sounds, 3D scenes | see `original-game-material.md` | | |
| `Content/Content.mgcb` (1 137 lines), `Content/icons/*.xml` | `Content/` | First added in the initial commit `ef03c601` (2026-05-12) and `e741cc24`; origin not recorded | not recorded |
| `android` launcher icons, `SpeedyBlupiActivity.java` | `android/` | First added in the initial commit; origin not recorded. Same-named files (`ANDROID.md`, `WINDOWS.md`, `Doxyfile`) exist at the root of `../mobile-eggbert`, which suggests a carry-over, but nothing was compared | not recorded |
| `cmake/web/shell.html` | web build | The page around the game, written anew in December 2026 | this repository's |
| `web/` | project website | Own text; the pages are imported from `openeggbert/galaxyeggbert.openeggbert.com`. `web/LICENSE` is MIT, (c) 2026 Robert Vokac. No third-party scripts or fonts are referenced (a grep for CDN, jQuery, Bootstrap and similar found none) | MIT (the file); see `licences.md` |
| `plans/evidence/` | 89 PNG, 32 JPG, 2 CSV | Screenshots of the game, and `video-timeline.csv` derived from a gameplay video of the original game that is **not** in the repository (path `/rv/big/my-blupi-videos-on-youtube/...` in `plans/briefs/README.md`) | The screenshots contain original sprites |

## 4. Snippets copied from elsewhere that the comments reveal

A grep of `src/`, `include/`, `tools/`, `tests/`, `cmake/` and `CMakeLists.txt` for "copied from",
"adapted from", "based on", "taken from", "ported from", "from the original" and URLs found:

- **No copied third-party code.** The hits are about the original game's data and are listed in
  `original-game-material.md`, or are ordinary English ("based on where the press STARTED").
- The only URL in the build is the GoogleTest archive in `tests/CMakeLists.txt`.
- `REMAKE-ANALYSIS.md:339` says "No copied code/data. P0-2 *validates* transcription; it does not
  license copying tables in." That statement is from 2026-07-20; later explicit approvals are recorded in
  the sources (for example 2026-07-21 for `DecorQuartTable.hpp`) and a standing approval for small data
  tables in CLAUDE.md (2026-10-25). See `original-game-material.md`.
- Source files carry no licence or copyright header (0 of the files in `src/`, `include/`, `tests/`,
  `tools/`, `cmake/`).

## 5. Facts about the tools that handled sources, from the repository's own records

- Ray Dream Studio: `handoff.md` says a VirtualBox VM `xp` with Ray Dream Studio exists and "must
  never get network access". The tool reads the `.rd4`/`.rds` text format directly; the Ray Dream
  program itself is not part of this repository.
- 3D Studio MAX: `plans/audit/manual_review.md` MR-0001 records that the owner offered a `3dsmax3.1.iso`
  and key file, that setup was started and **stopped unaccepted** because the serial was "the generic
  one that circulates with key generators" and the ISO carried a `CRACKS` folder, that nothing was
  installed and the crack "will not be used in any case". The owner closed it on 2026-11-06 (MR-0010):
  the 56 `.max` files are not converted. No model in the repository comes from them.
