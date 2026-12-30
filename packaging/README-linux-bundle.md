# Galaxy Eggbert — Linux bundle

Run the game from this extracted directory:

```sh
./run-galaxy-eggbert
```

The launcher sets the working directory required by the game's bundled data.
Do not move `GalaxyEggbert` away from `Content/`, `worlds3d/`, `textures3d/`,
or `avatars3d/`.

The game draws with OpenGL ES 3.0, or with OpenGL 3.3 where the driver does not
offer it (`GALAXY_GRAPHICS=gl33` or `gles3` chooses). It uses only the graphics
driver, the sound system and the C and C++ runtime of your distribution.

`LICENSE` applies to Galaxy Eggbert; `THIRD_PARTY.txt` lists what it is built on and
where its data comes from, `RELEASE_NOTES.md` what this release holds. Your saved
games are in `~/.local/share/Galaxy Eggbert` (`--user DIR` chooses another folder).
This archive is a runtime bundle, not the full source
release; the source tree contains the build instructions and GPLv3 license.
