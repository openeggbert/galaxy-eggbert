#pragma once

#include "Localization.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <string>
#include <utility>
#include <iosfwd>

namespace GalaxyEggbert::Game
{
    // The saved settings and progress (2026-07-13,
    // plan.md MENU-067), a small engine-appropriate substitute for the
    // real mobile-eggbert `GameData` -- NOT byte-compatible with it and
    // deliberately so: the real format is a fixed 640-byte blob (3 gamer
    // slots x lives/last-world/200 door flags + global sound/jump/zoom/
    // accel settings) written via WP7's `IsolatedStorageFile`, an API
    // with no desktop equivalent, and shaped entirely around a 100+level/
    // 3-gamer-slot structure this engine doesn't have (a single
    // hand-authored .vwr world, no gamer slots) -- no real save file
    // could ever cross between the two engines, so matching that layout
    // would buy nothing (confirmed via direct research into
    // GameData.hpp/.cpp before implementing this).
    //
    // Phase 1 scope (2026-07-13): `soundEnabled`, the one setting already
    // wired to real behavior (`Sound::SetEnabled()`/`IsEnabled()`, the
    // SetupSounds toggle). Real `GameData::Write()` fires two ways --
    // automatically at Win/Lost (lives/doors) and manually right after
    // every Setup toggle press (confirmed via `Game1.cpp`'s real
    // `SetupSounds` handler: `gameData.setSoundActiveProperty(...);
    // gameData.Write();`) -- this class's own `Save()` is called the same
    // way, from the SetupSounds toggle handler, not on a timer or at
    // every frame.
    //
    // Phase 2 (2026-07-13, plan.md MENU-040..045, real Resume phase):
    // `lives`/`missionNumber`/`hasProgress`, checkpointed the same real
    // way -- `GalaxyEggbertGame` calls `SetLives()`/`SetMissionNumber()`/
    // `SetHasProgress(true)` + `Save()` right at the real Win/Lost
    // transition (matching the real `MemorizeGamerProgress()` call sites
    // confirmed via research), NOT continuously. Real door-state
    // checkpointing (`GameData`'s 200 main/secondary door flags) is NOT
    // ported -- this engine has no equivalent per-door tracking array
    // (`InteractionSystem` reacts to door BLOCKS directly in the world,
    // not a bespoke persisted array), a documented gap.
    //
    // ResumeLog separately records an interrupted mission (Game1.cpp:186-208,
    // Decor.cpp:10974-11300). hasProgress remains the checkpoint fallback when that log
    // is missing or incompatible. Read/Write also preserve the settings at a replay's start.
    //
    // Plain `key=value` text, not JSON/binary: no JSON library is linked
    // in this project, and for a handful of scalars a hand-rolled parser
    // is simpler than adding a new dependency for it.
    //
    // Phase 3 (2026-07-13, plan.md MENU-006..020, real Init/gamer-select
    // menu): extended to real `GameData`'s own 3-independent-gamer-slot
    // shape (confirmed via research: `data[2]` selectedGamer byte + 3x
    // per-gamer lives/lastWorld) -- `lives_`/`missionNumber_`/
    // `hasProgress_` above are now per-slot (`GamerSlot`), `soundEnabled_`
    // stays a single global field (matches the real header's global
    // sound/jump/zoom/accel bytes, which are NOT per-gamer). The
    // pre-existing single-slot accessors (`GetLives()`/`SetLives()`/etc.)
    // are UNCHANGED in signature -- they now implicitly operate on
    // `gamers_[selectedGamer_]`, so every existing call site (Win/Lost
    // checkpoint, Resume restore, Cheat4/5) keeps working unmodified.
    // Real per-gamer 200 door-flags are still NOT ported (documented gap,
    // unchanged from Phase 2) -- the Init menu's "Main gates"/"Secondary
    // gates" text lines are rendered with a static "0/12"/"0/52" (matches
    // the real STRING exactly, since the real label denominators are
    // themselves hardcoded/cosmetic and don't match the real door-array
    // capacity either -- confirmed via research), not real tracked data.
    struct GamerSlot
    {
        int lives = 3; // matches InteractionSystem's own real GameData-derived default
        int missionNumber = 0;
        // The world last played (GameData's lastWorld, 1-based): the main hub starts Blupi
        // beside its sign (Decor::MainSwitchInitialize()).
        int lastWorld = 1;
        bool hasProgress = false;
        // Real per-sublevel door-unlock flags (plan.md hub/mission-progression
        // system, found 2026-07-17, `Decor::AdaptDoors()`'s `m_doors[]` --
        // the per-world golds `m_doors[180..199]` too: HubDoors.cpp raises the
        // main hub's golden posts for them, as AdaptDoors). Sized to `Decor::m_doors[200]`'s own real length so
        // every real mission number (max 199) has a slot; index == mission
        // number directly, matching real `m_doors[mission]` semantics 1:1 --
        // no separate per-world re-indexing.
        std::array<bool, 200> doorsUnlocked{};
        bool operator==(const GamerSlot&) const = default;
    };

    class SaveData
    {
    public:
        static constexpr int kGamerCount = 3; // real GameData::TotalLength = 10 + 3*210
        static constexpr int kMostLives = 99; // read from the file; the game itself gives 10 at the most

        // Reads SavePath() if it exists; leaves every
        // field at its default (soundEnabled=true, selectedGamer=0, every
        // gamer slot lives=3/missionNumber=0/hasProgress=false) if the
        // file is missing or unparsable.
        void Load();
        void Read(std::istream& in);
        void Write(std::ostream& out) const;

        // Writes the current state to SavePath(), overwriting it.
        void Save() const;

        [[nodiscard]] bool GetFullscreen() const noexcept { return fullscreen_; }
        void SetFullscreen(bool fullscreen) noexcept { fullscreen_ = fullscreen; }
        [[nodiscard]] bool GetSoundEnabled() const noexcept { return soundEnabled_; }
        void SetSoundEnabled(bool enabled) noexcept { soundEnabled_ = enabled; }
        // The Setup's other toggles (GameData data[4..6]; GameData::Initialize: jump right and
        // automatic zoom on, the accelerometer off). OR-0010.
        [[nodiscard]] bool GetJumpRight() const noexcept { return jumpRight_; }
        void SetJumpRight(bool on) noexcept { jumpRight_ = on; }
        [[nodiscard]] bool GetAutoZoom() const noexcept { return autoZoom_; }
        void SetAutoZoom(bool on) noexcept { autoZoom_ = on; }
        [[nodiscard]] bool GetAccelActive() const noexcept { return accelActive_; }
        void SetAccelActive(bool on) noexcept { accelActive_ = on; }

        // The Setup's two volume sliders (a Galaxy addition, the owner's request of 2026-11-02;
        // the original has Sounds on/off only): the effects' and the music's volume, 0..100,
        // 100 being the original's loudness. Saved as `effectsVolume=` / `musicVolume=`.
        [[nodiscard]] int GetEffectsVolume() const noexcept { return effectsVolume_; }
        void SetEffectsVolume(int volume) noexcept { effectsVolume_ = ClampVolume(volume); }
        // The accelerometer's sensitivity (GameData data[7]: 0..100, 50 by default; the Setup's slider
        // under the Accelerometer toggle, shown while it is on, InputPad.cpp:250, 932, 1172).
        [[nodiscard]] int GetAccelSensitivity() const noexcept { return accelSensitivity_; }
        void SetAccelSensitivity(int value) noexcept { accelSensitivity_ = ClampVolume(value); }
        // The terrain drawn in 3D relief near the camera (the Ray Dream tiles' lumps, Q-001/Q-004) or
        // as flat textured cubes: a Galaxy setting (the owner's request of 2026-11-04: the reliefs cost
        // memory and GPU time a phone may not have). Off by default everywhere (the owner, 2026-11-04);
        // the Setup's "3D terrain" turns it on. Saved as `terrainRelief=`.
        // The language the player chose in the Setup (a Galaxy addition, the owner's Q-023, 2026-11-11;
        // BD-0126): its code ("en", "fr"), empty for none chosen, the system's then (the original's
        // only way). Saved as `language=`, kept by Reset() as the nicknames are.
        [[nodiscard]] const std::string& GetLanguage() const noexcept { return language_; }
        void SetLanguage(std::string code) { language_ = std::move(code); }
        [[nodiscard]] bool GetTerrainRelief() const noexcept { return terrainRelief_; }
        void SetTerrainRelief(bool on) noexcept { terrainRelief_ = on; }
        static constexpr bool kTerrainReliefDefault = false;
        // The 3D effects (a Galaxy setting, the owner's requests of 2026-11-09), by level: 0 off (the
        // classic look, the default), 1 low (fog, soft round shadows, particles), 2 medium (+ ambient
        // occlusion, the water and lava shaders, edge smoothing), 3 high (+ the sun's shadow map, point
        // lights, the glow). Presentation only; the Setup's "3D effects" steps through them. Saved as
        // `effectsLevel=` (the first build's `effects3d=1` reads as high).
        [[nodiscard]] int GetEffectsLevel() const noexcept { return effectsLevel_; }
        void SetEffectsLevel(int level) noexcept { effectsLevel_ = level < 0 ? 0 : level > kEffectsLevelUltra ? kEffectsLevelUltra : level; }
        static constexpr int kEffectsLevelUltra = 4; // off, low, medium, high, ultra
        static constexpr int kEffectsLevelDefault = 0;
        // The frames drawn a second (a Galaxy setting, the owner 2026-11-09): 60 as the original, or
        // more (the game still steps 60 times a second; the frames between are interpolated).
        static constexpr int kFrameRates[4] = {60, 120, 144, 240};
        [[nodiscard]] int GetFrameRate() const noexcept { return frameRate_; }
        void SetFrameRate(int rate) noexcept
        {
            frameRate_ = 60;
            for (const int allowed : kFrameRates)
            {
                frameRate_ = rate == allowed ? allowed : frameRate_;
            }
        }
        // The textures' size (a Galaxy setting, 2026-11-09, ../ray.md): 0 auto (2x on a window at least
        // 1000 pixels tall), 1 or 2 (Content/icons2x/, TextureScale.hpp). Applies at the next start.
        [[nodiscard]] int GetTextureScale() const noexcept { return textureScale_; }
        void SetTextureScale(int scale) noexcept { textureScale_ = scale == 1 || scale == 2 ? scale : 0; }
        // The next one of kFrameRates, round to 60 after the last.
        [[nodiscard]] static int NextFrameRate(int rate) noexcept
        {
            for (int i = 0; i < 4; ++i)
            {
                if (kFrameRates[i] == rate)
                {
                    return kFrameRates[(i + 1) % 4];
                }
            }
            return kFrameRates[0];
        }
        [[nodiscard]] int GetMusicVolume() const noexcept { return musicVolume_; }
        void SetMusicVolume(int volume) noexcept { musicVolume_ = ClampVolume(volume); }
        [[nodiscard]] static int ClampVolume(int volume) noexcept { return volume < 0 ? 0 : volume > 100 ? 100 : volume; }

        // Real `data[2]`/`SetGamer()` (`Game1.cpp`): a single tap on an
        // Init gamer-slot button immediately selects AND persists that
        // slot, independent of entering Play.
        [[nodiscard]] int GetSelectedGamer() const noexcept { return selectedGamer_; }
        // Clamped, not just assigned: every GetLives()/SetLives()/etc.
        // accessor below indexes gamers_[selectedGamer_] with no bounds
        // check of its own, so this is the one place that must keep
        // selectedGamer_ always valid regardless of what a caller passes.
        // The one real call site today (GalaxyEggbertGame.cpp, the
        // Init gamer-select buttons) only ever passes 0/1/2, but a public
        // setter shouldn't rely on that staying true forever.
        void SetSelectedGamer(int gamer) noexcept
        {
            selectedGamer_ = std::clamp(gamer, 0, kGamerCount - 1);
        }

        // Read-only per-slot accessors for the Init menu's 3-button
        // display (does NOT change which slot GetLives()/SetLives()/etc.
        // below operate on).
        [[nodiscard]] int GetLivesForGamer(int gamer) const noexcept { return gamers_[gamer].lives; }
        [[nodiscard]] bool GetHasProgressForGamer(int gamer) const noexcept { return gamers_[gamer].hasProgress; }
        // Real GameData::GetGamerInfo(): secondary gates are the opened doors
        // 0-179, main gates 180-199.
        [[nodiscard]] int GetSecondaryGatesForGamer(int gamer) const noexcept
        {
            const auto& doors = gamers_[gamer].doorsUnlocked;
            return static_cast<int>(std::count(doors.begin(), doors.begin() + 180, true));
        }
        [[nodiscard]] int GetMainGatesForGamer(int gamer) const noexcept
        {
            const auto& doors = gamers_[gamer].doorsUnlocked;
            return static_cast<int>(std::count(doors.begin() + 180, doors.end(), true));
        }

        [[nodiscard]] int GetLives() const noexcept { return Current().lives; }
        void SetLives(int lives) noexcept { Current().lives = lives; }

        [[nodiscard]] int GetMissionNumber() const noexcept { return Current().missionNumber; }
        void SetMissionNumber(int missionNumber) noexcept { Current().missionNumber = missionNumber; }

        [[nodiscard]] int GetLastWorld() const noexcept { return Current().lastWorld; }
        void SetLastWorld(int world) noexcept { Current().lastWorld = world; }

        [[nodiscard]] bool GetHasProgress() const noexcept { return Current().hasProgress; }
        void SetHasProgress(bool hasProgress) noexcept { Current().hasProgress = hasProgress; }

        // Real per-sublevel door-unlock state (see `GamerSlot::doorsUnlocked`'s
        // own comment) -- `mission` indexes directly, same convention as
        // real `m_doors[mission]`. Out-of-range missions are a silent no-op/
        // false (defensive; every real mission number fits comfortably).
        [[nodiscard]] bool IsMissionDoorUnlocked(int mission) const noexcept
        {
            const auto& doors = Current().doorsUnlocked;
            return mission >= 0 && mission < static_cast<int>(doors.size()) && doors[static_cast<std::size_t>(mission)];
        }
        void UnlockMissionDoor(int mission) noexcept
        {
            auto& doors = Current().doorsUnlocked;
            if (mission >= 0 && mission < static_cast<int>(doors.size()))
            {
                doors[static_cast<std::size_t>(mission)] = true;
            }
        }

        // Real Cheat5 ("R"): `gameData.Reset()` (2026-07-13, plan.md
        // `CHEAT-005`) -- restores every field (all 3 gamer slots
        // included, matching the real `Reset()`) to its default and
        // writes immediately, matching the real source's own
        // `Reset(); Write();` pair (`Game1.cpp`'s real `SetupReset`/cheat
        // handler).
        void Reset() noexcept
        {
            const bool galaxy = galaxyMode_;
            // The nicknames stay: the reset erases progress and settings, not who the players are.
            auto nicknames = std::move(nicknames_);
            auto language = std::move(language_);
            *this = SaveData();
            galaxyMode_ = galaxy;
            nicknames_ = std::move(nicknames);
            language_ = std::move(language);
        }

        // Each player's nickname (the owner, 2026-11-11; the Setup's Nickname, a Galaxy addition):
        // shown in the menu in place of "Player A" and as the player's name in the network game.
        // Empty for none. "gamerN.nickname=" in the file, written only when set.
        static constexpr std::size_t kMaxNickname = 15; // Net::kMaxName, the network game's
        [[nodiscard]] const std::string& GetNickname(int gamer) const noexcept
        {
            return nicknames_[static_cast<std::size_t>(std::clamp(gamer, 0, kGamerCount - 1))];
        }
        void SetNickname(int gamer, const std::string& nickname)
        {
            nicknames_[static_cast<std::size_t>(std::clamp(gamer, 0, kGamerCount - 1))] = CleanNickname(nickname);
        }
        // The nickname, or "Player A" (B, C) without one, in the current language.
        [[nodiscard]] std::string GetPlayerName(int gamer) const
        {
            const std::string& nickname = GetNickname(gamer);
            return nickname.empty() ? TrFormat("Player {0}", {std::string(1, static_cast<char>('A' + std::clamp(gamer, 0, kGamerCount - 1)))})
                                    : nickname;
        }
        // What a nickname may hold: printable ASCII (the game's font), no spaces at either end, at
        // most kMaxNickname characters.
        [[nodiscard]] static std::string CleanNickname(const std::string& text)
        {
            std::string clean;
            for (const char c : text)
                if (c >= 0x20 && c < 0x7f && clean.size() < kMaxNickname) clean += c;
            const auto first = clean.find_first_not_of(' ');
            if (first == std::string::npos) return {};
            return clean.substr(first, clean.find_last_not_of(' ') - first + 1);
        }

        // The player's own galaxy (BD-0119, CustomWorldStorage GalaxyDir()): while it is played the
        // progress accessors above (lives, mission, last world, doors) read and write each gamer's
        // galaxy progress, kept apart from the campaign's ("galaxy0.lives=" ... in the file, written
        // only once there is some). The mode itself is the session's, never saved.
        void SetGalaxyMode(bool on) noexcept { galaxyMode_ = on; }
        [[nodiscard]] bool GetGalaxyMode() const noexcept { return galaxyMode_; }
        // Forgets @p gamer's galaxy progress (another galaxy was imported in its place).
        void ResetGalaxyProgress(int gamer) noexcept { galaxies_[std::clamp(gamer, 0, kGamerCount - 1)] = GamerSlot{}; }
        // Gates opened in @p gamer's galaxy, main and secondary together (the menu's panel).
        [[nodiscard]] int GetGalaxyGatesForGamer(int gamer) const noexcept
        {
            const auto& doors = GalaxyProgress(gamer).doorsUnlocked;
            return static_cast<int>(std::count(doors.begin(), doors.end(), true));
        }
        // The galaxy progress of @p gamer, whatever the mode (the menu, the tests).
        [[nodiscard]] const GamerSlot& GalaxyProgress(int gamer) const noexcept
        {
            return galaxies_[std::clamp(gamer, 0, kGamerCount - 1)];
        }

    private:
        // savedata.txt in the player's folder (UserFolder.hpp: /save on the web, which the
        // page keeps in the browser; the system's per-user folder on the desktop).
        [[nodiscard]] static std::filesystem::path SavePath();
        bool fullscreen_ = false; // desktop preference, shared by all gamer slots
        bool soundEnabled_ = true;
        bool jumpRight_ = true;
        bool autoZoom_ = true;
        bool accelActive_ = false;
        int effectsVolume_ = 100;
        int musicVolume_ = 100;
        int accelSensitivity_ = 50;
        bool terrainRelief_ = kTerrainReliefDefault;
        int effectsLevel_ = kEffectsLevelDefault;
        int frameRate_ = 60;
        int textureScale_ = 0;
        int selectedGamer_ = 0;
        GamerSlot gamers_[kGamerCount];
        GamerSlot galaxies_[kGamerCount];
        std::array<std::string, kGamerCount> nicknames_;
        std::string language_;
        bool galaxyMode_ = false;
        [[nodiscard]] GamerSlot& Current() noexcept
        {
            return galaxyMode_ ? galaxies_[selectedGamer_] : gamers_[selectedGamer_];
        }
        [[nodiscard]] const GamerSlot& Current() const noexcept
        {
            return galaxyMode_ ? galaxies_[selectedGamer_] : gamers_[selectedGamer_];
        }
    };
}
