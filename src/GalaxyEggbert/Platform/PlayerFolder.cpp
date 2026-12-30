#include "PlayerFolder.hpp"

#include <cstdlib>

namespace GalaxyEggbert::Platform
{
    namespace
    {
        // The folder an environment variable names; empty when it is not set.
        std::filesystem::path FolderFrom(const char* variable)
        {
#if defined(_WIN32)
            // The wide one: std::getenv has '?' where the code page lacks a letter of the player's name.
            const wchar_t* value = _wgetenv(std::filesystem::path(variable).c_str());
#else
            const char* value = std::getenv(variable);
#endif
            return value != nullptr ? std::filesystem::path(value) : std::filesystem::path();
        }
    }

    std::filesystem::path PlayerFolder(const std::string& name)
    {
        if (const auto data = FolderFrom("XDG_DATA_HOME"); !data.empty()) return data / name;
        if (const auto data = FolderFrom("LOCALAPPDATA"); !data.empty()) return data / name;
        if (const auto home = FolderFrom("HOME"); !home.empty()) return home / ".local" / "share" / name;
        std::error_code ignored;
        return std::filesystem::current_path(ignored) / name;
    }
}
