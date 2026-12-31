# 9. The network game (multiplayer)

Galaxy Eggbert's multiplayer is Speedy Blupi 2's network game (the owner's choice of 2026-11-10,
`plans/audit/owner_questions.md` Q-019), as `../blupi_recon` reconstructs it, played in Galaxy's
3D worlds. Two to four players on one local network or over the internet (a server's relay, or
ZeroTier); Linux, Android and Windows (cross-built, tried under wine). Not in the web build (a
browser cannot send the UDP broadcasts the game is found by).

The design and its sources: `plans/plan_gemultiplayer.md`. The rules' differences from the
original: `plans/audit/behavior_differences.md` BD-0120.

## Playing

1. Every player starts Galaxy Eggbert on a machine of the same local network (the same Wi-Fi or
   wired network), the same version (the game compares the multiplayer worlds and the Blupi model:
   a game with other content is not listed).
2. In the menu choose the player (A, B or C: on the network you are "Player A" and so on), then
   **Multiplayer** (in the left panel, right of Setup).
3. One player makes a **New game**: the lobby opens with the mission (#201-#212, SB2's; #213-#217,
   Galaxy's own; the host changes
   it with `<` and `>`; past #217 come his own worlds of the editor, "My world 1" ..., which the
   game sends to the others: they can say Ready once they have it whole). The others see it under *Available games on the network* (the list is
   searched again every few seconds, or at **Update list**), choose it and **Join selected game**.
4. In the lobby each player may change **Colour** (yellow, orange, blue, green: the start and the
   bombs of that colour; colours need not differ) while not ready, and says **Ready ?**. **Send
   message** types a line for the chat zone (the keyboard on the screen, or the real one; Enter
   sends). The host sets **Lives** (10 as the original, or fewer) and a **Time limit** (none as the
   original, or 3 to 30 minutes) while he is not ready. The host's **Start** is open once every
   player present is ready, two at least.
5. The match: ten lives each (or the host's number), everyone at the start of his colour (a world
   without that colour's start: the yellow one). Crates, goals and enemy Blupis
   are taken out of the world. Each team has its personal bombs: beside one of your colour the action
   key takes it back (five at most), and lays it again elsewhere; another colour's bomb kills at a
   touch (unless shielded). Tank and helicopter shots kill the other players. A player in a cloud
   (the charge) electrocutes whoever he touches, and his cloud is gone. You hear the others' sounds
   near you and see their shields, powers and clouds; one hidden by the drink is not seen at all.
   Each other player's name is over his head, in his colour. A death starts again where you last
   stood safely. Dying with no life in reserve you are knocked out; the last player still present
   wins ("Congratulations, you won, you're the only survivor!"). With a time limit its clock is top
   left (it stops while anyone pauses); when it runs out, the one with the most lives left wins,
   then the most kills, then the fewest deaths (a tie shares the first place). Who got whom shows
   among the notices ("Ann got Ben !"). **Enter** types a chat line over the play (Enter sends,
   Escape gives it up; your Blupi stands meanwhile, the game goes on); on a touch screen Pause's
   **Message** opens the screen's keyboard for it.
   Knocked out, **left / right** (or a touch at the screen's left or right edge) on the lost screen
   watch the others still playing; **Space** goes back to the results.
6. Pause (Escape) stops everyone's game until it goes on. Pause's **Menu** leaves the game (the
   others are told). The win and lost screens show the match's results (place, kills, deaths);
   leaving them takes you back to the game's lobby for another match (the others still playing are
   marked "playing"; the host starts again when all are back and ready). When the host leaves, or
   nothing comes from him for 6 seconds, the game ends for everyone; another player silent that long
   is taken as having left. One whose game dropped (the network, a crash) starts it again, chooses
   the same player and joins the game, still listed: the host takes him back at his place with the
   lives he had left and the world as it is now.

## Playing over the internet: the host's address

**Host address** (top right of the list) searches one host directly besides the local network:
type its IP address or name (the keyboard on the screen has `.` and `:`), OK keeps it (in the user
folder's `multiplayer.txt`); empty means the local network only. The host's game is then listed
like a local one. Over the internet the host's router must forward **UDP 61190** (the search) and
**UDP 61191** (the game) to the host's machine; type the router's public address. With a virtual
network (ZeroTier below) type the host's ZeroTier address instead: no forwarding needed.

## Playing over the internet: a server

On Linux and Windows; not on Android and not in the browser. With a **cna-gamer-services-server** on the internet
(someone runs it and makes each player's account: [10-server.md](10-server.md)), nothing has to be forwarded:
every packet goes through the server.

1. **Server** (top left of the list) asks for the server's name or address (`:port` when it is not 47831). OK keeps it
   (in `multiplayer.txt` of the player's folder); **it counts from the game's next start**.
2. From then on the multiplayer list asks for the account's name and then for its password (shown as stars). The
   account's gamertag is the player's name in the games. A wrong password can be typed again.
3. The same button then switches between the **Internet games** (the server's list) and the **Local games**. Making,
   joining and playing are as on the local network.

Whoever cancels the question plays on the local network only; the button then says *Sign in at the server*. When the
server does not answer, the button shows its address again: OK tries once more.

The game stays signed in: `server-signin` in the player's folder holds a key for the next start, never the password.
It is good for 30 days without playing. To sign in as someone else, delete that file.

| The game says | It means |
|---|---|
| the server does not know this name and password | type them again; the account's name is written in small letters |
| the server does not answer | no internet, a wrong address, or the server does not run |
| the server's certificate is not valid | it is not the server it claims to be, or its administrator let the certificate run out. The game does not go on; there is no switch for it |
| you are still in another game there | the game ended without saying goodbye; the server forgets it within a minute and a half |
| too many attempts | the server allows ten sign-ins a minute from one address |
| the connection was lost | the server was not reachable for longer than a match can wait (a few seconds are bridged) |

## Playing over the internet: ZeroTier

The game finds its games by a broadcast on the local network, so over the internet the players
need a virtual network that carries broadcasts. ZeroTier does (a free account at
<https://my.zerotier.com> is enough for a few machines):

1. One player creates a network in ZeroTier Central and notes its 16-digit network ID. In the
   network's settings leave **Multicast Recipient Limit** at its default (32) or higher, and
   **Enable Broadcast (ff:ff:ff:ff:ff:ff)** on (the default).
2. Every player installs ZeroTier One (Linux: `curl -s https://install.zerotier.com | sudo bash`;
   Android: the ZeroTier One app) and joins the network (`sudo zerotier-cli join <network ID>`, or
   the app's +).
3. The network's owner authorises each member in ZeroTier Central (the Auth checkbox).
4. Every player checks that the ZeroTier interface has an address (`zerotier-cli listnetworks`,
   or the app shows it) and that the machines answer each other (`ping` the others' ZeroTier
   addresses).
5. Then play as on a local network. Should a game not appear in the list, type the host's ZeroTier
   address as the **Host address**. On Linux the broadcast can also be routed through ZeroTier with
   `sudo ip route add 255.255.255.255/32 dev <zerotier interface>` (the interface's name begins
   with `zt`), or turn the machine's other network off while playing.

The game itself sends nothing to the internet; ZeroTier carries the same packets the local network
would (UDP: the search on port 61190, the game on port 61191, or one the host's system picks when 61191
is taken).

## For developers

- Code: `src/GalaxyEggbert/Net/` (`GameSession` what every network game is; `LanSession` the one on the local
  network, `LanSearch` finding games there; `OnlineSession` the one through a server, below;
  `LanProtocol` the packets below the game's messages, the same as in the released versions, so old and new
  play together; `NetProtocol` the messages and their checks,
  `NetLobby`, `NetRules` SB2's rules and texts, `NetReplication` what a step changed in the world
  and who made which object),
  `src/GalaxyEggbert/App/NetSession.*` (what the game asks of a session), `GalaxyEggbertGameNet.cpp` (the screens, the match), `NetGame.hpp` (its state).
- A game through a server is the same ENet as on the local network, but its datagrams travel in WebSocket messages
  through the server's relay (`RelayLink`). Around it: `ServerProtocol` (the requests and answers as JSON, no
  network), `ServerConnection` (the only file that knows libcurl), `ServerClient` (signing in and asking, on a thread
  of its own, because an answer takes its time), `KeptSignIn` (the file). `OnlineUnavailable.cpp` stands for all of
  them on Android and the web.
- Worlds: `tools/worlds/world201.py`-`world217.py` (213-217 Galaxy's own) with `tools/worlds/arena.py` (its `check()`:
  every start and object on solid ground, run as each world is written); briefs in
  `plans/briefs/world201.md`-`world217.md`; `tools/autoplay/net/start_*.txt` starts a match in one
  (`NET_WORLD`).
- Tests: `VerifyNetProtocol` (CTest: messages, damaged packets, the lobby, the rules, a
  two-machine replication round). `tools/net_two_players.sh <build> <host script> <join script>`
  runs two instances on one machine (each under its own Xvfb) through the screens
  (`GALAXY_NET_TEST=host|join`) and the match (`--autoplay`, real time); scenarios in
  `tools/autoplay/net/`: `bomb` (with `NET_LIVES=1`), `laid`, `shot`, `vehicle`, `cloud` (with
  `NET_WORLD=205`), `rematch` (with `NET_WORLD=205 NET_LIVES=0`). `NET_LOSS=0.2 NET_LATENCY=150`
  makes the network a bad one (simulated loss and latency); `GALAXY_NET_ADDRESS` sets the
  host's address.
- `tools/net_players.sh <build> <host script> <join script>...` (Q-022) runs two to four (Ann the
  host, Ben, Cid, Dan): `NET_EXPECT=<file>` lines `Name: regex` each to be found in that player's
  log, and when the scripts write world hashes (autoplay's `hash`) every player's must be the same.
  `NET_SECONDS` sets a time limit in seconds, `NET_CUSTOM=<file.vwr>` makes the host play it as a
  world of his editor (sent to the others), `NET_REJOIN="<seconds> <script>"` starts the last
  player again that long after (his log `<name>2.log`). Scenarios: `three_*` (`NET_LIVES=0`: a pause holds
  everyone, one leaves), `four_*` (`NET_LIVES=0`: kills, notices, a chat line by `say`), `time_*`
  (`NET_SECONDS=40`), `watch_*` (`NET_LIVES=0`: the spectator), `custom_*`
  (`NET_CUSTOM=$PWD/worlds3d/world011.vwr`), `rejoin_*` (`NET_TIMEOUT=360 NET_REJOIN="70
  tools/autoplay/net/rejoin_cid2.txt"`: Cid's game ends, he starts again and is taken back), `soak_*` (`NET_TIMEOUT=780`: ten minutes at random,
  the four worlds hashed at the end), each with its `.expect`. Autoplay's network commands and
  conditions: `pause`, `wander`, `hash`, `say`, `netpause`, `netplayers`.
- `tools/net_internet.sh <build> <server build> <host script> <join script>...` starts a disposable
  cna-gamer-services-server on 127.0.0.1 (plain HTTP, `--insecure-loopback`; built out of its
  repository, e.g. in `build-probe/gss`), makes the title and the accounts ann ... dan, and runs
  `tools/net_players.sh` with `NET_SERVER`: everyone signs in and plays over the relay. `NET_TLS=1` encrypts as on the
  internet, with a certificate made for the run; `NET_RESTART="20 2"` stops the server after 20 seconds for 2;
  `NET_SERVER_PORT` and `NET_RUNS=<folder>` let two runs go side by side.
- `NET_WINDOWS=<windows build> NET_WINDOWS_PLAYERS="Ben ..."` runs those players' Windows build in Wine
  (`WINDOWS.md`), `NET_OTHER=<build> NET_OTHER_PLAYERS="Ben ..."` those of another version, such as 0.5.0.
- For tests by hand: `GALAXY_NET_SERVER=<address>`, `GALAXY_NET_ACCOUNT=<name>:<password>` (a test server's accounts
  only: others can read a program's variables), `GALAXY_NET_INTERNET=1` begins with the internet games,
  `GALAXY_NET_CERTIFICATES=<file>` names the authorities to trust instead of the system's.
- Robustness: `FuzzNetProtocol` (CTest) sends random and damaged packets through the decoder and
  the replication; `tools/fuzz_net_sanitized.sh [packets] [seed]` runs it under ASan and UBSan.
- Logs: the game prints `multiplayer:` lines (who joined, the match, the others seen, every world
  change sent or received, the first sounds and lifts of a match, the results).
