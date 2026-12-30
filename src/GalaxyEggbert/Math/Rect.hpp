#pragma once

namespace GalaxyEggbert::Math
{
    // A rectangle of whole pixels, +Y down.
    struct Rect
    {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;

        [[nodiscard]] constexpr int Right() const { return x + width; }
        [[nodiscard]] constexpr int Bottom() const { return y + height; }

        // The left and top edges belong to the rectangle, the right and bottom ones do not.
        [[nodiscard]] constexpr bool Contains(int px, int py) const
        {
            return px >= x && px < Right() && py >= y && py < Bottom();
        }

        friend constexpr bool operator==(const Rect&, const Rect&) = default;
    };
}
