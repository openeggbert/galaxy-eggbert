#pragma once

#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>

namespace GalaxyEggbert::Game
{
    // All of the file @p path; nullopt when it cannot be read.
    [[nodiscard]] inline std::optional<std::string> ReadWholeFile(const std::filesystem::path& path)
    {
        try
        {
            std::ifstream in(path, std::ios::binary);
            if (!in)
            {
                return std::nullopt;
            }
            return std::string((std::istreambuf_iterator<char>(in)), {});
        }
        catch (const std::system_error&) // a folder, or a disk that fails
        {
            return std::nullopt;
        }
    }

    // The same with the path as text. It may come from someone else's recording, and be no path at all here:
    // Windows throws when it is not UTF-8.
    [[nodiscard]] inline std::optional<std::string> ReadWholeFile(const std::string& path)
    {
        try
        {
            return ReadWholeFile(std::filesystem::path(path));
        }
        catch (const std::system_error&)
        {
            return std::nullopt;
        }
    }

    // Writes @p text to @p path so that the file is either the new one or still the old one: beside it
    // first, then put in its place. A full disk or a crash meanwhile takes nothing away. False when it
    // could not be written.
    [[nodiscard]] inline bool WriteWholeFile(const std::filesystem::path& path, const std::string& text)
    {
        std::error_code error;
        std::filesystem::path temporary = path;
        temporary += ".tmp";
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out << text;
        out.close(); // the last bytes are written here: a full disk may show only now
        if (out)
        {
            std::filesystem::rename(temporary, path, error);
            if (!error)
            {
                return true;
            }
        }
        std::filesystem::remove(temporary, error);
        return false;
    }
}
