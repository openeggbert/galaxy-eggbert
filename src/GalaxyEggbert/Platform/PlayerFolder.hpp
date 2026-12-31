#pragma once

#include <filesystem>
#include <string>

namespace GalaxyEggbert::Platform
{
    // Where the system keeps a program's own files for this player: $XDG_DATA_HOME/<name>, else
    // %LOCALAPPDATA%\\<name> (Windows), else $HOME/.local/share/<name>, else <name> in the working
    // folder. The folder need not exist yet.
    //
    // Players have their saves there already: the order must not change.
    [[nodiscard]] std::filesystem::path PlayerFolder(const std::string& name);

    // The folder (or file) an environment variable names, whatever letters are in it; empty when it is not set.
    [[nodiscard]] std::filesystem::path FolderFrom(const char* variable);
}
