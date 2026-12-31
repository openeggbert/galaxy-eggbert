# Changelog

All notable changes to Galaxy Eggbert are documented in this file.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project
adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html). While the major version is
0, a minor version may change saved games, world files or controls — see the pre-1.0 note in
[`docs/releasing.md`](docs/releasing.md).

## [Unreleased]

## [0.6.2] — 2026-12-31

<!-- site-headline: rounder models, sharper pictures, and the clay bridge has its clay again -->

The 3D objects and vehicles of 0.6.1 in full detail. Nothing plays differently: worlds, saved games, recordings
and the network game are those of 0.6.1.

### Changed

- The 46 objects and five vehicles taken over in 0.6.1 are finer: rounder forms and sharper pictures (the house's
  flowers, the skateboard's wheels, the grass, the grain of wood and stone), as a rule at least as fine as in 0.6.0.
  The packages are about 20 MB larger.

### Fixed

- The clay bridge has its clay again; in 0.6.1 it was plain brown.

## [0.6.1] — 2026-12-31

<!-- site-headline: the objects and vehicles nearer to the original's pictures -->

Many of the 3D objects and all five vehicles look more like the original's pictures. Nothing plays differently:
worlds, saved games, recordings and the network game are those of 0.6.0.

### Changed

- 46 of the 3D objects are closer to the original's pictures: the statue has its name plate, the wasp its
  stripes, the dynamite its white bands, the bottle its label, the bird its feathers, the palms, the trees
  and the grass their real leaves, and the machines, the fan, the platforms, the houses, the vase and the
  stone bridge their colours and patterns. What is solid did not change.
- The vehicles too: the skateboard's board is of wood, the tank's tracks and the jeep's tyres have their
  relief, the jeep a light radiator, and the colours of all five are nearer to the original's.
- Linux: games through a server are encrypted by mbedTLS 4.1 now, which its makers look after until March 2029.
  Support for the 3.6 of the version before ends in March 2027.

## [0.6.0] — 2026-12-31

<!-- site-headline: the game on its own feet, without the CNA engine -->

The game stands on its own C++23 code instead of the CNA engine: it looks and plays as before, starts
faster and takes less memory. Signing in at a server for internet games is the game's own screen now.
Android's versionCode is 10. Network protocol 5: plays with 0.5.0, 0.4.1, 0.4.0 and 0.3.0.

### Added

- Internet games through a server: when it does not answer or nobody is signed in, games on the local
  network can still be played, and the *Server* button asks again. Clearer words say why the server refused
  ("you are still in another game there", "too many attempts").

### Changed

- The game no longer uses the CNA engine: it is plain C++23 of its own over SDL3 and OpenGL ES 3.0, with
  the same pictures, rules, saved games, recordings and worlds. It plays network games with 0.5.0 and
  older.
- The Windows version is one program file without DLLs. The Linux one asks for OpenGL ES 3.0 and takes
  desktop OpenGL 3.3 when there is none; `GALAXY_GRAPHICS=gl33` chooses the latter.
- The web page follows the size of its window and starts without the black border.
- Changing the frame rate in Setup leaves a window that the player has resized as it is.
- On a touch screen (phones, tablets) the cheats' help shows its words in large letters on more
  pages (eight instead of two); a computer keeps the two pages.
- Internet games through a server: the account and the password are typed on the game's own keyboard
  screen instead of CNA's window. The game stays signed in as before, but asks once more after coming from
  0.5.0.

### Fixed

- Windows: a player whose Windows name has letters such as `ř` or `ß` keeps settings, progress, demos and own
  worlds. They were lost at every end of the game.
- A full disk no longer empties the saved game, and importing a galaxy or a recording onto one leaves
  what was there.
- A damaged saved game or recording with a huge number of lives no longer stops the game.
- Web, Ultra effects: the game goes on after the browser has taken the graphics away for a while. It
  stopped with an error.
- The Android package holds the licences of the libraries.

### Removed

- F9 and F10 no longer lose the graphics context on purpose (a debugging aid of CNA's).

## [0.5.0] — 2026-11-14

<!-- site-headline: twenty-one new cheats, a cheat keyboard and your own demo recordings -->

Twenty-one new cheats, among them `back`, `replay`, `freecam` and `warp`; a keyboard on the screen to
type them on phones, tablets and gamepads; the player's own collection of demo recordings; and a
camera that looks up and down with Blupi. Packages for Windows, Linux, Android and the web on GitHub
(tag `v0.5.0`); Android's versionCode is 9. Network protocol 5: plays with 0.4.1, 0.4.0 and 0.3.0.

### Added

- Rewinding cheats for single-player play: `back` goes five seconds back (type it again to go
  farther), `mark` and `recall` remember a moment and return to it, `restart` goes back to the
  world's start without losing a life, `practice` turns a death into a five-second rewind, and
  `replay` shows the last ten seconds again (a key, click or tap skips it). While the earlier
  moment is rebuilt, "Loading.." shows over the picture.
- Cheats to look around: `freecam` holds the world and flies the camera (arrows or WASD, Ctrl up,
  Shift down, drag to look), `here` puts Blupi on the ground below it, `photo` hides everything
  drawn over the world, `snap` saves a PNG picture into the player folder's `screenshots/`, and
  `step` holds the world and advances it one tick a press of F2.
- Cheats that show what is hidden: `xray` (remaining pickups, the exits and secret walls through
  walls), `hitbox` (the collision boxes the game really uses), `trail` (Blupi's last ten
  seconds), `ids` (each object's number and type), `sounds` (the last sounds and why one was not
  heard), `chunks` (the terrain's chunks), `perf` (a graph of the frames' times) and `cascades`
  (the sun's shadow cascades at High and Ultra).
- `freeze` stops every object while Blupi moves on, and `warp` opens a panel of the worlds to go
  to directly, the player's progress left as it is.
- A keyboard on the screen for the cheats: hold the middle of the play view, or the gamepad's LT,
  for one second; tap its keys or use the arrows / d-pad and A. It has F1, F3, F4-F8, Tab, F2 and
  F12 too. The game keeps running beneath it.
- The cheats' help has two pages (Speedy Blupi and Mobile Eggbert's words, then Galaxy Eggbert's),
  switched with the arrows, LB/RB or its on-screen arrows; a word clicked or tapped there turns
  its cheat on.
- My recordings: the main menu's Demos screen opens your collection of recordings -- play, rename,
  delete, export (a download on the web) or make one a menu demo. Pause > Record records the
  mission again and then saves the recording or discards it. A recording keeps the world it was
  made in, so it still plays after that world has changed.

### Changed

- The camera turns up or down when Blupi keeps looking up or down, as the original scrolls; first
  person tilts the same way.
- The `opendoors` cheat opens the hubs' doors only and gives no key, as in Speedy Blupi 1 and 2;
  the keys cheat is spelled `wellkeys`, as in Speedy Blupi 2 (was `weelkeys`).
- Lightning cells flicker independently, as in the original.
- Releases are built and published by GitHub Actions from a version tag, and both websites and the
  online game update automatically after a final release.

### Fixed

- The start no longer flashes a magnified loading screen for a fraction of a second.
- High's sun shadows: contacts and small self-shadows were cut short; models now receive, cast and
  shadow themselves as they should.

## [0.4.1] — 2026-11-12

The goodbye screen's new address and the Setup's accelerometer only where there is one. Packages for
Windows, Linux, Android and the web on GitHub (tag `v0.4.1`); Android's versionCode is 8. Network
protocol 5: plays with 0.4.0 and 0.3.0.

### Changed

- The goodbye screen gives the game's address as galaxyeggbert.com.
- The Setup shows the Accelerometer option and its sensitivity only on a device that has an
  accelerometer (the owner, 2026-11-12); a saved choice is kept for a device that has one.

## [0.4.0] — 2026-11-12

Twenty languages, and clean text in full screen. Packages for Windows, Linux, Android and the web on
GitHub (tag `v0.4.0`); Android's versionCode is 7. Network protocol 5, as 0.3.0: they play together.

### Added

- The game in Finnish, Danish, Norwegian, Turkish and Greek: twenty languages in all. The font has
  the letters they need (æ ø, Turkish's ğ ı İ ş, the Greek alphabet); the language picker shows twenty
  flags in four rows.

### Fixed

- No more dots under the letters when the game is shown magnified (full screen, a large window): text,
  button icons and flags are sampled inside their cells, and the 2x font's faint halo is gone.

## [0.3.0] — 2026-11-12

Fifteen languages and a picker of flags, a faster editor. Packages for Windows, Linux, Android and
the web on GitHub (tag `v0.3.0`); Android's versionCode is 6. Network protocol 5: 0.3.0 does not
play with 0.2.0.

### Added

- The game in Slovak, Spanish, Italian, Polish, Brazilian Portuguese, Dutch, Hungarian, Romanian,
  Swedish, Russian and Ukrainian: fifteen languages in all. The font has the letters they need, the
  Cyrillic ones too.
- A language picker: the main menu's flag and the Setup's Language button open the fifteen flags with
  their languages' names; a press chooses one.

### Changed

- The network game counts a name's and a chat line's length in letters, not bytes, so that
  Ukrainian's "Гравець A" is not cut: network protocol 5, 0.3.0 cannot play with 0.2.0.
- The network game's buttons draw a long label smaller before they cut it.
- The world editor shows an edit at once in a large world: the background picture is no longer loaded
  again and only the terrain's chunks the edit reaches are rebuilt (world065: 6 ms instead of 76).

### Fixed

- A change of the terrain near lava, lightning or wind (dynamite, the editor) no longer drops their
  animation for one frame.
- Czech: the network game's results put a space after the kill count again ("3 zásahů, 1 smrt").

## [0.2.0] — 2026-11-12

The game in French, German and Czech, and the terrain's hitch on a change gone. Packages for
Windows, Linux, Android and the web on GitHub (tag `v0.2.0`); Android's versionCode is 5.

### Added

- The game in French: the menus, the Setup, the help, the training hints (Mobile Eggbert's own
  French), the editor and the network game. The language follows the system's; the Setup's new
  Language button (top right) switches English and French and is saved (BD-0126).
- The game in German and Czech too; the Language button goes through the four. The font has the
  letters they need, and capitals keep their accents (French's too). The network game carries names
  with accents ("Hráč A"): it cannot be played with 0.1.x (network protocol 4).
- The flag of the game's language in the main menu, right of Help: it opens the Setup, its Language
  button pulsing.

### Fixed

- A hitch when the terrain changes (dynamite cutting a saw, a drip or a fan): the terrain is kept in
  chunks and only the few a change reaches are built again, about 5 ms instead of 60-70 (150 with
  the Ultra effects) in a large world on a desktop (OR-0074).

## [0.1.3] — 2026-11-11

The 1.5x speed moves to F4. Packages for Windows, Linux, Android and the web on GitHub (tag
`v0.1.3`); Android's versionCode is 4.

### Fixed

- The 1.5x speed is on F4 now. On F9 (0.1.2) it also set off CNA's debug simulation of a lost
  graphics context: on the web the game stayed black until F10 (UB-013).

## [0.1.2] — 2026-11-11

A 1.5x game speed. Packages for Windows, Linux, Android and the web on GitHub (tag `v0.1.2`);
Android's versionCode is 3.

### Added

- A 1.5x game speed on F9, between F5's normal and F6's 2x (BD-0125).

## [0.1.1] — 2026-11-11

Fixes for sounds that a player of 0.1.0 reported repeating and slowing the game, nicknames for the
players, and the yellow Blupi in a new editor world. Packages for Windows, Linux, Android and the
web on GitHub (tag `v0.1.1`); Android's versionCode is 2.

### Added

- Nicknames for players A, B and C: the main Setup's Nickname. A nickname replaces "Player A" in the
  menu and is the player's name in the network game (BD-0123).

### Fixed

- A death played its sound again and again while Blupi lay in the lava, the saw or the trap, and
  the saw and the trap spawned their effects every tick (hundreds per death), which also slowed the
  game; the large creature caught a dying Blupi again and again (BD-0121).
- A new world in the 3D editor has the yellow Blupi again, as in Speedy Blupi's editor: at the edge
  of the board, facing the chest and the exit (BD-0124).
- Small explosions in quick succession cut each other off and stuttered; they now overlap as in
  the original (BD-0122).

## [0.1.0] — 2026-11-11

The first release: packages for Windows (x86-64), Linux (x86-64), Android (arm64) and the web
browser on GitHub (tag `v0.1.0`). The packages built on 2026-11-10 as "1.0.0-rc1" were built before
the numbering was decided and were never published; 0.1.0 replaces that number.

### Added

- The whole campaign of *Speedy Blupi* in 3D: the main hub, twelve worlds with their missions and
  the bonus world, with the original's objects, enemies, vehicles and rules.
- Three players with their own progress, and each player's own galaxy: a world system built in the
  3D editor, played from the menu's Galaxy button; named, exported, imported and deleted.
- The 3D world editor: blocks, objects, paths, Blupi's starts, backgrounds and music, on the
  keyboard and mouse, a gamepad or a touch screen.
- Demos: ten in the main menu, the player's own recordings (named, exported, imported).
- Multiplayer after Speedy Blupi 2's network game: 2-4 players on a local network (or a virtual one),
  its rules and worlds 201-212 with Galaxy's own 213-217, a lobby with chat (Windows, Linux,
  Android; not the web).
- Optional 3D effects (off, low, medium, high, Ultra), 2x textures, frame rates up to 240 fps,
  full screen, gamepad and touch controls, the original cheats.
- Packages for Windows (x86-64), Linux (x86-64) and the web browser (`tools/release/`), and an
  Android (arm64) APK.
- Versioning: the version is kept in `VERSION.txt` and shown left of Play on the main menu, with
  the build's date and time under it ([`docs/releasing.md`](docs/releasing.md)).

### Fixed

- A `.vwr` world that is broken or hostile (a shared galaxy, a file put into the custom worlds) is
  refused before it can make the game ask for gigabytes of memory.
- Saving a world in the editor is atomic: a full disk or a crash during the save keeps the file as
  it was, and the editor says "NOT SAVED" instead of ending the game.
- The game no longer ends on its first frame when its folder cannot be written (installed for all
  users, `/opt`, Program Files): the two diagnostic screenshots it saves there are skipped.
- The web build has no Multiplayer entry and no network code (the page's program 35 MB -> 8 MB).

[Unreleased]: https://github.com/openeggbert/galaxy-eggbert/compare/v0.6.1...develop
[0.6.1]: https://github.com/openeggbert/galaxy-eggbert/compare/v0.6.0...v0.6.1
[0.6.0]: https://github.com/openeggbert/galaxy-eggbert/compare/v0.5.0...v0.6.0
[0.5.0]: https://github.com/openeggbert/galaxy-eggbert/compare/v0.4.1...v0.5.0
[0.4.1]: https://github.com/openeggbert/galaxy-eggbert/compare/v0.4.0...v0.4.1
[0.4.0]: https://github.com/openeggbert/galaxy-eggbert/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/openeggbert/galaxy-eggbert/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/openeggbert/galaxy-eggbert/compare/v0.1.3...v0.2.0
[0.1.3]: https://github.com/openeggbert/galaxy-eggbert/compare/v0.1.2...v0.1.3
[0.1.2]: https://github.com/openeggbert/galaxy-eggbert/compare/v0.1.1...v0.1.2
[0.1.1]: https://github.com/openeggbert/galaxy-eggbert/compare/v0.1.0...v0.1.1
[0.1.0]: https://github.com/openeggbert/galaxy-eggbert/releases/tag/v0.1.0
