#pragma once

#include <gtest/gtest.h>

#include <cstddef>
#include <fstream>
#include <map>
#include <span>
#include <sstream>
#include <string>
#include <vector>

// Numbers recorded with the original game's libraries, in tests/golden/. They are what the game's
// pictures and recorded demos were made with: when a test against them fails, the code is wrong and
// not the file.
namespace GalaxyEggbert::Golden
{
    // The file's lines without the comments. (GOLDEN_FOLDER: tests/CMakeLists.txt.)
    [[nodiscard]] inline std::vector<std::string> Lines(const std::string& file)
    {
        std::ifstream in(std::string(GOLDEN_FOLDER) + "/" + file);
        EXPECT_TRUE(in) << file << " cannot be read";
        std::vector<std::string> lines;
        for (std::string line; std::getline(in, line);)
        {
            if (!line.empty() && line.front() != '#') lines.push_back(line);
        }
        return lines;
    }

    // "<name> <number> <number> ..." a line.
    [[nodiscard]] inline std::map<std::string, std::vector<float>> Numbers(const std::string& file)
    {
        std::map<std::string, std::vector<float>> all;
        for (const std::string& line : Lines(file))
        {
            std::istringstream words(line);
            std::string name;
            words >> name;
            for (float number = 0.0f; words >> number;) all[name].push_back(number);
        }
        return all;
    }

    // Equal but for the last bits, in which the sines of two systems' C libraries may differ.
    inline void ExpectSame(std::span<const float> expected, std::span<const float> actual, const std::string& what)
    {
        ASSERT_EQ(expected.size(), actual.size()) << what;
        for (std::size_t i = 0; i < expected.size(); ++i)
        {
            EXPECT_NEAR(expected[i], actual[i], 1e-5f * (1.0f + std::abs(expected[i]))) << what << ", number " << i;
        }
    }
}
