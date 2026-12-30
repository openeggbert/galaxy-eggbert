// PNG files: written, read again, and refused when broken.

#include <GalaxyEggbert/Render/Image.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>

using GalaxyEggbert::Math::Color;
using namespace GalaxyEggbert::Render;

TEST(Images, ComeBackAsSaved)
{
    Image image(7, 5);
    for (int y = 0; y < image.height; ++y)
    {
        for (int x = 0; x < image.width; ++x) image.At(x, y) = Color(x * 36, y * 60, x * y * 10, 255 - x * 30);
    }
    const std::string path = testing::TempDir() + "galaxy_image.png";
    SavePng(image, path);
    const Image again = LoadPng(path);
    EXPECT_EQ(again.width, 7);
    EXPECT_EQ(again.height, 5);
    EXPECT_EQ(again.pixels, image.pixels);
    std::filesystem::remove(path);
}

TEST(Images, PixelsNobodySeesAreSavedBlack)
{
    const std::string path = testing::TempDir() + "galaxy_clear.png";
    SavePng(Image(2, 2, Color(10, 20, 30, 0)), path);
    EXPECT_EQ(LoadPng(path).At(1, 1), Color(0, 0, 0, 0));
    std::filesystem::remove(path);
}

TEST(Images, ABrokenFileIsNamed)
{
    const std::string path = testing::TempDir() + "galaxy_broken.png";
    std::ofstream(path, std::ios::binary) << "\x89PNG\r\n\x1a\n and nothing more";
    for (const std::string& file : {path, std::string("nowhere.png")})
    {
        try
        {
            (void)LoadPng(file);
            FAIL() << "no error for " << file;
        }
        catch (const std::runtime_error& error)
        {
            EXPECT_NE(std::string(error.what()).find(file), std::string::npos) << error.what();
        }
    }
    std::filesystem::remove(path);
}
