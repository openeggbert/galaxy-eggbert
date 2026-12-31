#pragma once

#include "NetSession.hpp"

#include <GalaxyEggbert/Game/ScreenKeyboard.hpp>
#include <GalaxyEggbert/Game/Sound.hpp>
#include <GalaxyEggbert/Net/NetLobby.hpp>
#include <GalaxyEggbert/Net/NetProtocol.hpp>
#include <GalaxyEggbert/Net/NetReplication.hpp>
#include <GalaxyEggbert/Net/NetRules.hpp>

#include <array>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace GalaxyEggbert::App
{
    // What the keyboard of the network game's screens types.
    enum class NetLine : std::uint8_t
    {
        Chat,
        Address,  // a host's, searched beyond the local network
        Server,   // the gamer services server's (Q-022)
        Account,  // at that server,
        Password, // and then this
    };

    // The network game's state (plans/plan_gemultiplayer.md; Speedy Blupi 2's, as ../blupi_recon
    // reconstructs it): its screens (the games on the network, the lobby), and a match being
    // played. Created when the player opens Multiplayer; the game alone never has one.
    struct NetGame
    {
        NetSession session;
        std::string name;              // who we are on the network ("Player A", GALAXY_NET_NAME)
        bool signedIn = false;         // he may play on the local network
        NetSession::ServerState atServer = NetSession::ServerState::SigningIn; // as last looked at
        bool serverReached = true;     // the last attempt to sign in there got an answer
        bool askAccount = true;        // the account and password are asked for, as soon as they are needed
        std::string account;           // typed, until the password is too
        bool opening = false;          // a game at the server is being entered
        std::uint64_t contentHash = 0; // the multiplayer worlds and the Blupi model's clips
        std::vector<int> worlds;       // the multiplayer worlds installed (201-212)
        std::vector<std::string> clipNames; // the Blupi model's clips, sorted (a pose's clip index)

        enum class Screen : std::uint8_t { None, Browser, Lobby };
        Screen screen = Screen::None;
        float findSeconds = 0.0f; // since the last search began (searched again every few seconds)
        int selected = -1;        // the game chosen in the list
        std::string message;      // a line under the list or the players
        std::string address;      // a host searched at beyond the local network (multiplayer.txt)
        std::string server;         // the gamer services server (multiplayer.txt's second line): host[:port]

        // The lobby: the host's own, a client's as the host last sent it.
        Net::Lobby lobby;
        bool helloSent = false;
        float lobbySeconds = 0.0f;
        std::deque<std::string> chat; // the last lines (the original's MAXCHAT 6)
        bool typing = false;
        NetLine line = NetLine::Chat;
        std::string draft;
        Game::ScreenKeyboard keyboard;
        std::vector<std::pair<Input::Key, bool>> typedKeys;
        bool testReadyAsked = false; // GALAXY_NET_TEST: Ready sent

        // A match.
        struct Peer
        {
            std::uint8_t id = 0;
            int team = 0;
            std::string name;
            bool present = true;
            bool hasPose = false;
            Net::Pose pose, previous;
            float age = 0.0f;      // seconds since the pose arrived
            float interval = 0.05f; // between the last two poses
            int lives = Net::kMultiplayerLives;
            bool paused = false; // his pause stops everyone's game (PK_PAUSE) while he is there
            float silence = 0.0f; // seconds since anything came from him (gone after a while)
            int slot = -1;        // his lobby place (kept when he drops and comes back with another id)
        };
        bool match = false;
        int world = Net::kFirstWorld;
        int team = 0;
        int slot = 0;
        int soundsLogged = 0, liftsLogged = 0; // the log's first few of a match
        std::uint8_t hostId = 0; // the host's gamer (its lifts are the ones followed)
        std::uint32_t tick = 0;
        float poseSeconds = 0.0f; // since our last pose (sent paused too, a sign of life)
        std::vector<Peer> peers;
        Net::Replicator replicator;
        std::vector<Net::WorldEvent> incoming;
        std::vector<Game::Sound::MadeSound> soundsOut; // his Blupi's sounds of this step, to send
        std::vector<Net::SoundEvent> soundsIn;         // the others', played before the next step
        std::vector<int> liftSteps;                    // the host: each lift's patrol step before the step (-1 none)
        std::vector<Net::LiftSync> liftsIn;            // a client: the host's lifts, put so before the next step
        bool localPaused = false;
        std::uint8_t killer = Net::kNoKiller; // who caused the death being played (his lobby place)
        bool lost = false;   // no life left: the Lost screen, out of the match
        bool won = false;
        // The time limit (Galaxy's, Q-022): the time played (pauses not counted), the limit (0 none),
        // and once the host has said it is over, each lobby place's final rank.
        // A world of the host's editor (Galaxy's, Q-022): the host's to choose from (the selected
        // player's slots), and the one chosen or being received, whole once `customHave` is its hash.
        struct CustomWorld
        {
            std::string name;
            std::filesystem::path path;
        };
        std::vector<CustomWorld> customWorlds;
        std::vector<std::uint8_t> customBytes;
        std::vector<bool> customGot;   // a client: the pieces arrived
        std::uint64_t customAssembling = 0, customHave = 0;
        // The spectator (Galaxy's, Q-022): one knocked out watches another still playing.
        bool spectating = false;
        int watched = -1; // in peers
        float matchSeconds = 0.0f;
        float limitSeconds = 0.0f;
        bool timeUp = false;
        std::array<std::uint8_t, Net::kMaxPlayers> finalPlaces{};
        std::deque<std::pair<std::string, float>> notices; // the original's NotifPush, with their seconds

        // The match's results (a Galaxy addition, Q-021), by lobby place: what each machine heard of
        // the deaths (Die: who killed), who went out when (Lost, left, gone silent) and who won.
        struct Score
        {
            bool played = false;
            std::string name;
            int team = 0;
            int deaths = 0;
            int kills = 0;
            int out = 0;      // 0 still in; else the order he went out in (1 the first)
            bool won = false;
            bool left = false; // out by leaving or silence (he may come back: Q-022), not knocked out
        };
        // One back in a match after his drop (Q-022): the host's Rejoin, used as his match starts.
        std::optional<Net::Message> rejoin;
        std::array<Score, Net::kMaxPlayers> scores{};
        int outCount = 0;
        bool scored = false; // a match has been played: its results in the lobby
    };
}
