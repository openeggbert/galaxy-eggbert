#pragma once

#include <GalaxyEggbert/Math/Color.hpp>

#include <string>
#include <vector>

namespace GalaxyEggbert::Render
{
    // A picture in ordinary memory: rows from the top, each from the left. The colours are as a PNG
    // stores them, not multiplied by their alpha.
    struct Image
    {
        int width = 0;
        int height = 0;
        std::vector<Math::Color> pixels;

        Image() = default;
        Image(int width, int height, Math::Color fill = Math::Colors::Transparent);
        Image(int width, int height, std::vector<Math::Color> pixels);

        [[nodiscard]] Math::Color& At(int x, int y) { return pixels[Index(x, y)]; }
        [[nodiscard]] const Math::Color& At(int x, int y) const { return pixels[Index(x, y)]; }

    private:
        [[nodiscard]] std::size_t Index(int x, int y) const
        {
            return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
        }
    };

    // Both throw std::runtime_error with the path and the reason when the file cannot be read or written.
    [[nodiscard]] Image LoadPng(const std::string& path);
    // SavePng writes pixels with no alpha at all as black, whatever colour they had.
    void SavePng(const Image& image, const std::string& path);
}
