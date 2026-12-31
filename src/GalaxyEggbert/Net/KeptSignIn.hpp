#pragma once

#include <filesystem>
#include <memory>
#include <string>

namespace GalaxyEggbert::Net::Server
{
    // The file that remembers who was signed in, so that the password is not asked at every start. It holds
    // the server's refresh token, never the password: good for one renewal, 30 days at most. Only this
    // user of the computer can read it (on Windows it is encrypted for him as well).
    //
    // One running game has it at a time: a token used by two would sign both out. Another game started
    // beside it remembers nothing.
    class KeptSignIn
    {
    public:
        explicit KeptSignIn(const std::filesystem::path& file);
        ~KeptSignIn();
        KeptSignIn(const KeptSignIn&) = delete;
        KeptSignIn& operator=(const KeptSignIn&) = delete;

        // The token kept for the server @p server; empty when there is none.
        [[nodiscard]] std::string Load(const std::string& server) const;
        // Another one from now on; an empty one forgets it.
        void Save(const std::string& server, const std::string& refreshToken);

    private:
        struct File;
        std::unique_ptr<File> file_; // null when another game has it, or there is nowhere to keep it
    };
}
