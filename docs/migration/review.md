# The review of the finished port (31 December 2026)

When the move off CNA was done, the owner had it read by others: OpenAI's Codex CLI took the whole port in four
parts (it finished three; the fourth, `App/` and `Input/`, broke off at its usage limit), then three separate runs of
Claude Opus took what Codex had not reached or had left open. They only read; they built and ran nothing. Each of their
findings was then looked up in the code here and, where it was a fault, repaired.

"Older" means that 0.5.0 has the same fault. The others came in with the port.

## Repaired

| Fault | Older | How the repair was checked |
|---|---|---|
| Editor: with the right mouse button held, the view spun by itself instead of following the mouse | | `tools/qa_steps/editor_mouse_look.txt` with 0.5.0, before and after: now as 0.5.0 |
| Games through a server: a new player with the number of one who had just left vanished again for the others | | 80 rounds through a server: 7 wrong before, none after |
| Games through a server: when the relay cannot be reached, entering a game went on for ever | | before: still waiting after 40 s; after: `NO_CONNECTION` after 15 s |
| Games through a server: a renewal of the place that got lost was not asked again for half a minute | | asked again after 1 s |
| Games through a server: a relay that never stops sending kept the game from leaving; an absurd lifetime of a sign-in overflowed the clock | | the second by a test, the first by reading |
| Local network: when two asked at once, one player more than there are places got in | | a test |
| The first of two gamepads pulled out and put back: the second kept the control | | by reading; no real gamepad was at hand |
| Setup's frame rate changed after a slow picture: the time still to catch up was counted wrongly | | a test |
| Web: a world saved in the editor while the browser had taken the graphics away got a black thumbnail | | `tools/web_play.mjs`: black before, the world after |
| Android: a window whose size changed while the game was in the background could end the game (never seen) | | on a virtual phone, smaller and larger again: the picture is right |
| Web: the page's grey shone through where something transparent was drawn (about 4 of 255) | | the page's canvas is black again |
| Web, Ultra: after the graphics were lost and came back the page stopped with an error. Found while the next fault was tried out | yes | `tools/web_play.mjs`: stopped before, with 0.5.0 too; goes on after |
| Ultra: after that the picture would have faded in from black | yes | in the same run it is as bright as before |
| Windows: a player whose name has a letter such as `ř` lost settings, progress, demos and own worlds at every end | yes | a test in Wine, and the game itself there in such a folder |
| A full disk cut off or emptied `savedata.txt`; importing a galaxy deleted the old one first; importing or naming a recording could lose it | yes | tests with `/dev/full` |
| A damaged `savedata.txt` or recording with a huge number of lives stopped the game | yes | a test |
| Android: the licences of the libraries were not in the APK | yes | a package was built and has them |
| `BUILD_SHARED_LIBS=ON` built MetaGL and ENet as files that the package did not have | | configured so: all are inside the program |
| `BUILD_TESTING=OFF` took away `GenerateSampleWorld3D` and `DumpBlockDefinitions` | | configured so: both can be built |
| `VerifyGEEditorStorage` deleted the whole `customworlds/` in the folder it was started in | | it works in a folder of its own |
| `compare_builds.py` said PASS when a script failed in both builds; the web tests no longer checked `/save/customworlds` | | both are checked |

After the repairs all tests, the network scenarios and the comparison of all worlds were run again:
[verification.md](verification.md), *Tests*.

## Left as it is

| Finding | Why |
|---|---|
| The music goes on while a world loads for long | it stopped in 0.5.0, which is not better |
| A finger on the warp panel without SDL's imitated mouse | that imitation is on by default, and in 0.5.0 it is the same |
| A tool of the editor stays chosen when the finger is lifted outside | in 0.5.0 the same; no harm |
| `resume.txt` is deleted when a new one cannot be written | meant so: an old one would continue the wrong moment |
| The kept sign-in could be a hard link to another file | whoever can make one in the player's folder can read the file anyway |
| `export_model.py` refuses animations whose joints have different times | meant so: joining them, as before, gave wrong poses |

## What nobody has read

The translations other than Czech, line by line; the server's own code beyond its protocol; the libraries. The
readers also named what they did not settle: parts of a model without a picture and pictures larger than a card allows
(nothing shipped was found to have either), and damaged model files.
