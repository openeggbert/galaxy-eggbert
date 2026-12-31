#include <GalaxyEggbert/Game/UserFolder.hpp>
#include <GalaxyEggbert/Game/SaveData.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

// Scripted, non-interactive verification of SaveData (2026-07-13,
// plan.md MENU-067) -- proves Load()/Save() actually round-trip
// soundEnabled correctly, not just "compiles and doesn't crash". Uses the
// class's own real save path (no override exists, by design -- see
// SaveData.hpp), so this tool cleans up after itself before and after
// running.
int main()
{
    using namespace GalaxyEggbert::Game;

    bool allOk = true;
    const auto check = [&allOk](bool cond, const char* what)
    {
        std::cout << (cond ? "PASS" : "FAIL") << ": " << what << std::endl;
        if (!cond) allOk = false;
    };
#if defined(__EMSCRIPTEN__)
    check(UserFolder() == "/save", "the web's saved games are in /save, which the page keeps (cmake/web/shell.html)");
#endif
    SetUserFolder({}); // the test's own folder, on the web too

    std::remove("savedata.txt");

    {
        SaveData data;
        data.Load();
        check(!data.GetFullscreen(), "first run defaults to a window");
        check(data.GetSoundEnabled(), "Load(): defaults soundEnabled to true when no save file exists");
        check(data.GetLives() == 3, "Load(): defaults lives to 3 when no save file exists");
        check(data.GetMissionNumber() == 0, "Load(): defaults missionNumber to 0 when no save file exists");
        check(!data.GetHasProgress(), "Load(): defaults hasProgress to false when no save file exists");
        // The Setup's "3D terrain" is off until turned on (owner 2026-11-04, OR-0061).
        check(!data.GetTerrainRelief(), "Load(): defaults terrainRelief (3D terrain) to off when no save file exists");
    }
    {
        SaveData data;
        data.SetFullscreen(true);
        data.Save();
        SaveData reloaded;
        reloaded.Load();
        check(reloaded.GetFullscreen(), "fullscreen preference survives restart");
        reloaded.SetFullscreen(false);
        reloaded.Save();
        SaveData window;
        window.Load();
        check(!window.GetFullscreen(), "window preference survives restart");
    }
    {
        SaveData data;
        data.SetSoundEnabled(false);
        data.Save();
        SaveData reloaded;
        reloaded.Load();
        check(!reloaded.GetSoundEnabled(), "Save()/Load(): round-trips soundEnabled=false correctly");
    }
    {
        SaveData data;
        data.SetSoundEnabled(true);
        data.Save();
        SaveData reloaded;
        reloaded.Load();
        check(reloaded.GetSoundEnabled(), "Save()/Load(): round-trips soundEnabled=true correctly");
    }
    {
        SaveData data;
        data.SetTerrainRelief(true);
        data.Save();
        SaveData reloaded;
        reloaded.Load();
        check(reloaded.GetTerrainRelief(), "Save()/Load(): round-trips terrainRelief=1 (3D terrain on)");
    }
    {
        // The Setup's other toggles (OR-0010): the original's defaults, and a round trip.
        SaveData fresh;
        check(fresh.GetJumpRight() && fresh.GetAutoZoom() && !fresh.GetAccelActive(),
              "defaults: Jump on the right, automatic zoom on, accelerometer off (GameData::Initialize)");
        SaveData data;
        data.SetJumpRight(false);
        data.SetAutoZoom(false);
        data.SetAccelActive(true);
        data.Save();
        SaveData reloaded;
        reloaded.Load();
        check(!reloaded.GetJumpRight() && !reloaded.GetAutoZoom() && reloaded.GetAccelActive(),
              "Save()/Load(): round-trips the jump side, automatic zoom and accelerometer settings");
        reloaded.Reset();
        check(reloaded.GetJumpRight() && reloaded.GetAutoZoom() && !reloaded.GetAccelActive(),
              "Reset(): the settings back to their defaults (GameData::Reset -> Initialize)");
    }
    {
        // The Setup's volume sliders (2026-11-02): 100 by default, clamped to 0..100, saved.
        SaveData fresh;
        check(fresh.GetEffectsVolume() == 100 && fresh.GetMusicVolume() == 100,
              "defaults: the effects and the music at full volume (the original's loudness)");
        SaveData data;
        data.SetEffectsVolume(35);
        data.SetMusicVolume(140);
        data.Save();
        SaveData reloaded;
        reloaded.Load();
        check(reloaded.GetEffectsVolume() == 35 && reloaded.GetMusicVolume() == 100,
              "Save()/Load(): round-trips the volumes (clamped to 0..100)");
        reloaded.SetMusicVolume(-5);
        check(reloaded.GetMusicVolume() == 0, "a volume below 0 is 0");
        reloaded.Reset();
        check(reloaded.GetEffectsVolume() == 100, "Reset(): the volumes back to full");
    }
    {
        SaveData data;
        data.SetLives(1);
        data.SetMissionNumber(11);
        data.SetHasProgress(true);
        data.Save();
        SaveData reloaded;
        reloaded.Load();
        check(reloaded.GetLives() == 1 && reloaded.GetMissionNumber() == 11 && reloaded.GetHasProgress(),
              "Save()/Load(): round-trips lives/missionNumber/hasProgress correctly (Win/Lost checkpoint fields)");
    }
    {
        // Real per-sublevel door-unlock flags (plan.md hub/mission-
        // progression system, found 2026-07-17, `Decor::AdaptDoors()`'s
        // `m_doors[]`) -- default false, settable/persisted per mission
        // number directly.
        SaveData data;
        check(!data.IsMissionDoorUnlocked(12), "IsMissionDoorUnlocked() defaults to false for a fresh save");
        data.UnlockMissionDoor(12);
        data.UnlockMissionDoor(52);
        check(data.IsMissionDoorUnlocked(12) && data.IsMissionDoorUnlocked(52),
              "UnlockMissionDoor() sets the flag for the exact mission number given");
        check(!data.IsMissionDoorUnlocked(13), "UnlockMissionDoor(12) does not also unlock a neighboring mission");
        data.Save();
        SaveData reloaded;
        reloaded.Load();
        check(reloaded.IsMissionDoorUnlocked(12) && reloaded.IsMissionDoorUnlocked(52) &&
                  !reloaded.IsMissionDoorUnlocked(13),
              "Save()/Load(): round-trips the door-unlock bitset correctly");
    }

    // Phase 3 (2026-07-13, plan.md MENU-006..020): 3 independent gamer
    // slots, selected via GetSelectedGamer()/SetSelectedGamer(), each
    // with its own lives/missionNumber/hasProgress -- GetLives()/
    // SetLives()/etc. above operate on whichever slot is selected.
    {
        SaveData data;
        check(data.GetSelectedGamer() == 0, "Load(): defaults selectedGamer to 0 when no save file exists");
        check(data.GetLivesForGamer(1) == 3 && data.GetLivesForGamer(2) == 3,
              "Load(): every gamer slot defaults lives to 3 when no save file exists");
    }
    {
        SaveData data;
        data.SetSelectedGamer(1);
        data.SetLives(7);
        data.SetMissionNumber(4);
        data.SetHasProgress(true);
        check(data.GetLivesForGamer(0) == 3, "SetLives() on gamer 1 does not affect gamer 0's slot");
        data.Save();
        SaveData reloaded;
        reloaded.Load();
        check(reloaded.GetSelectedGamer() == 1, "Save()/Load(): round-trips selectedGamer correctly");
        reloaded.SetSelectedGamer(1);
        check(reloaded.GetLives() == 7 && reloaded.GetMissionNumber() == 4 && reloaded.GetHasProgress(),
              "Save()/Load(): round-trips gamer-1's own lives/missionNumber/hasProgress correctly");
        check(reloaded.GetLivesForGamer(0) == 3 && !reloaded.GetHasProgressForGamer(0),
              "Save()/Load(): gamer 0's slot is untouched by gamer 1's own data");
    }
    {
        SaveData data;
        data.SetSelectedGamer(2);
        data.SetLives(1);
        data.SetHasProgress(true);
        data.Reset();
        check(data.GetSelectedGamer() == 0 && data.GetLivesForGamer(2) == 3 && !data.GetHasProgressForGamer(2),
              "Reset(): restores selectedGamer and every gamer slot to its default (real gameData.Reset())");
    }

    // Out-of-range selectedGamer guard -- a real, reachable path is a
    // hand-edited or corrupted save file, not just a hypothetical: every
    // GetLives()/SetLives()/etc. accessor indexes gamers_[selectedGamer_]
    // with no bounds check of its own, so an unvalidated value here was a
    // genuine out-of-bounds array access on the very next accessor call,
    // not just a logic bug (found via a fresh code audit, 2026-07-23).
    {
        std::ofstream out("savedata.txt");
        out << "selectedGamer=99\n";
        out.close();
        SaveData data;
        data.Load();
        check(data.GetSelectedGamer() == 0,
              "Load() rejects an out-of-range selectedGamer (99) from a corrupted save file, "
              "keeping the safe default (0) instead of an out-of-bounds index");
        // Confirms the rejection genuinely leaves the object in a usable
        // state -- not just that the getter reports 0, but that indexing
        // through it (GetLives(), which the real Init/Resume/Win-Lost
        // code paths call unconditionally) doesn't touch anything outside
        // the real 3-slot array.
        check(data.GetLives() == 3, "GetLives() is still safe to call after rejecting an invalid selectedGamer");
    }
    {
        std::ofstream out("savedata.txt");
        out << "selectedGamer=-1\n";
        out.close();
        SaveData data;
        data.Load();
        check(data.GetSelectedGamer() == 0,
              "Load() rejects a negative selectedGamer (-1) the same way as an out-of-range positive one");
    }
    {
        // SetSelectedGamer() itself clamps too -- a public setter shouldn't
        // rely on every future caller only ever passing 0/1/2.
        SaveData data;
        data.SetSelectedGamer(99);
        check(data.GetSelectedGamer() == SaveData::kGamerCount - 1,
              "SetSelectedGamer() clamps an out-of-range value to the last real gamer slot");
        data.SetSelectedGamer(-5);
        check(data.GetSelectedGamer() == 0, "SetSelectedGamer() clamps a negative value to gamer slot 0");
    }

    // BD-0119: each gamer's galaxy keeps its own progress, apart from the campaign's.
    {
        SaveData data;
        data.SetSelectedGamer(1);
        data.SetLives(6);
        data.SetMissionNumber(23);
        data.UnlockMissionDoor(22);
        std::ostringstream before;
        data.Write(before);
        check(before.str().find("galaxy") == std::string::npos,
              "galaxy: a galaxy never played writes nothing (the file is as before galaxies)");
        data.SetGalaxyMode(true);
        check(data.GetLives() == 3 && data.GetMissionNumber() == 0 && !data.IsMissionDoorUnlocked(22) &&
                  !data.GetHasProgress(),
              "galaxy: in galaxy mode the progress accessors start from a new galaxy");
        data.SetLives(4);
        data.SetMissionNumber(12);
        data.SetLastWorld(1);
        data.SetHasProgress(true);
        data.UnlockMissionDoor(12);
        data.SetGalaxyMode(false);
        check(data.GetLives() == 6 && data.GetMissionNumber() == 23 && data.IsMissionDoorUnlocked(22) &&
                  !data.IsMissionDoorUnlocked(12) && data.GalaxyProgress(1).missionNumber == 12 &&
                  data.GalaxyProgress(1).doorsUnlocked[12] && data.GalaxyProgress(0).missionNumber == 0,
              "galaxy: the campaign's progress is untouched by the galaxy's, which is the gamer's own");
        std::ostringstream out;
        data.Write(out);
        SaveData reloaded;
        std::istringstream in(out.str());
        reloaded.Read(in);
        reloaded.SetSelectedGamer(1);
        const bool campaign = reloaded.GetLives() == 6 && reloaded.GetMissionNumber() == 23;
        reloaded.SetGalaxyMode(true);
        check(campaign && reloaded.GetLives() == 4 && reloaded.GetMissionNumber() == 12 &&
                  reloaded.IsMissionDoorUnlocked(12) && reloaded.GetHasProgress() &&
                  out.str().find("galaxy1.missionNumber=12") != std::string::npos &&
                  out.str().find("galaxy0.") == std::string::npos,
              "galaxy: its progress is saved as galaxyN.* and read back, the mode itself is not saved");
        SaveData mode = reloaded;
        check(mode.GetGalaxyMode() && (mode.Reset(), mode.GetGalaxyMode()) && mode.GetMissionNumber() == 0,
              "galaxy: Reset() clears the progress but keeps the session in its galaxy");
        SaveData gates = reloaded;
        gates.UnlockMissionDoor(183); // a main gate of the galaxy, beside door 12
        const int counted = gates.GetGalaxyGatesForGamer(1);
        gates.SetGalaxyMode(false);
        const bool campaignGates = gates.GetMainGatesForGamer(1) == 0 && gates.GetSecondaryGatesForGamer(1) == 1; // door 22
        gates.ResetGalaxyProgress(1);
        std::ostringstream afterReset;
        gates.Write(afterReset);
        check(counted == 2 && campaignGates && gates.GetGalaxyGatesForGamer(1) == 0 &&
                  gates.GalaxyProgress(1).missionNumber == 0 && gates.GetMissionNumber() == 23 &&
                  afterReset.str().find("galaxy1.") == std::string::npos,
              "galaxy: the menu counts its gates apart; an imported galaxy's progress starts over, the campaign's kept");
    }

    {
        // Nicknames (the Setup's Nickname, 2026-11-11): saved per player, cleaned, kept by Reset().
        SaveData data;
        data.SetNickname(0, "  Ann  ");
        data.SetNickname(2, "A name far longer than fifteen");
        data.Save();
        SaveData reloaded;
        reloaded.Load();
        check(reloaded.GetNickname(0) == "Ann" && reloaded.GetPlayerName(0) == "Ann",
              "nickname: saved, reloaded, spaces at the ends dropped");
        check(reloaded.GetNickname(1).empty() && reloaded.GetPlayerName(1) == "Player B",
              "nickname: none set, the player is Player B");
        check(reloaded.GetNickname(2).size() == SaveData::kMaxNickname, "nickname: cut at kMaxNickname");
        std::ostringstream written;
        reloaded.Write(written);
        check(written.str().find("gamer0.nickname=Ann\n") != std::string::npos &&
                  written.str().find("gamer1.nickname") == std::string::npos,
              "nickname: written only for a player who has one");
        reloaded.SetLives(1);
        reloaded.Reset();
        check(reloaded.GetNickname(0) == "Ann" && reloaded.GetLives() == 3, "nickname: Reset() erases progress, not the nickname");
        reloaded.SetNickname(0, "");
        check(reloaded.GetPlayerName(0) == "Player A", "nickname: emptied, Player A again");
    }

    std::remove("savedata.txt");

    {
        // A player's folder may have any letters in it (on Windows the user's name).
        std::error_code error;
        const std::filesystem::path folder(u8"Ji\u0159\u00ed \u65e5\u672c");
        std::filesystem::create_directory(folder, error);
        SetUserFolder(folder);
        SaveData data;
        data.SetLives(7);
        data.Save();
        SaveData reloaded;
        reloaded.Load();
        check(std::filesystem::exists(folder / "savedata.txt", error) && reloaded.GetLives() == 7,
              "a folder with letters of other languages: saved and loaded there");
        SetUserFolder({});
        std::filesystem::remove_all(folder, error);
    }
    {
        SaveData data;
        std::istringstream damaged("gamer0.lives=2147483647\ngamer1.lives=-5\n");
        data.Read(damaged);
        const int most = data.GetLives();
        data.SetSelectedGamer(1);
        check(most == SaveData::kMostLives && data.GetLives() == 0,
              "a damaged file: no more lives than can be drawn, and none below zero");
    }
#if defined(__linux__)
    if (std::filesystem::exists("/dev/full"))
    {
        // A full disk, as /dev/full plays it: the progress of before stays.
        SaveData data;
        data.SetLives(6);
        data.Save();
        std::filesystem::create_symlink("/dev/full", "savedata.txt.tmp");
        data.SetLives(1);
        data.Save();
        const bool replaced = std::filesystem::is_symlink("savedata.txt"); // never read /dev/full: it has no end
        SaveData reloaded;
        if (!replaced) reloaded.Load();
        check(!replaced && reloaded.GetLives() == 6 && !std::filesystem::is_symlink("savedata.txt.tmp"),
              "a full disk: the file stays as it was");
        std::remove("savedata.txt.tmp");
        std::remove("savedata.txt");
    }
#endif

    std::cout << (allOk ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED") << std::endl;
    return allOk ? 0 : 1;
}
