# Galaxy Eggbert — Windows (x86-64)

Start `GalaxyEggbert.exe` from this extracted folder. Keep it beside `Content\`, `worlds3d\`,
`textures3d\` and `avatars3d\`. It needs no other DLLs.

The game draws with OpenGL 3.3: a graphics driver that supports it is needed (any GPU of the last ten
years with its vendor's driver). The network game uses UDP ports 61190 and 61191 on the local network.
The first time, Windows may ask whether to let the game through its firewall: allow it for
private networks to play with others. Games through a server on the internet need no open port.

`LICENSE` applies to Galaxy Eggbert; `THIRD_PARTY.txt` lists what it is built on and where its data
comes from, `RELEASE_NOTES.md` what this release holds. Your saved games are in
`%LOCALAPPDATA%\Galaxy Eggbert` (`--user DIR` chooses another folder).

This build is a cross-build from Linux (MinGW-w64), tried under wine but not yet on Windows itself:
please report anything that does not work.
