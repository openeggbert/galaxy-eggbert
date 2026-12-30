#pragma once

#include <GalaxyEggbert/Math/Rect.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>

#include <algorithm>
#include <cmath>

namespace GalaxyEggbert::Render
{
    // The game lays out its screens on a picture of this size, as Speedy Blupi's 640x480 was widened for
    // phones. The window shows it as large as it fits, drawn at the window's own pixels.
    inline constexpr int kScreenWidth = 800;
    inline constexpr int kScreenHeight = 480;

    // Where the game's picture lies in a window of this many pixels: in the middle, its shape kept.
    [[nodiscard]] inline Math::Rect ScreenArea(int windowWidth, int windowHeight)
    {
        if (windowWidth <= 0 || windowHeight <= 0)
        {
            return {0, 0, std::max(windowWidth, 0), std::max(windowHeight, 0)};
        }
        const double scale = std::min(static_cast<double>(windowWidth) / kScreenWidth,
                                      static_cast<double>(windowHeight) / kScreenHeight);
        const double width = kScreenWidth * scale;
        const double height = kScreenHeight * scale;
        return {static_cast<int>(std::lround((windowWidth - width) * 0.5)),
                static_cast<int>(std::lround((windowHeight - height) * 0.5)), static_cast<int>(std::lround(width)),
                static_cast<int>(std::lround(height))};
    }

    // From a place in the window, in its pixels, to the game's picture. Beside the picture it goes on,
    // below 0 or past its size.
    [[nodiscard]] inline Math::Vec2 WindowToScreen(float x, float y, const Math::Rect& area)
    {
        if (area.width <= 0 || area.height <= 0)
        {
            return {x, y};
        }
        return {(x - static_cast<float>(area.x)) * static_cast<float>(kScreenWidth) / static_cast<float>(area.width),
                (y - static_cast<float>(area.y)) * static_cast<float>(kScreenHeight) / static_cast<float>(area.height)};
    }
}
