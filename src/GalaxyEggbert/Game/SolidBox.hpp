#pragma once

#include <cstdint>
#include <istream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace GalaxyEggbert::Game
{
    // An axis-aligned box solid for Blupi, raw grid coordinates (X and Z cell centres on integers,
    // collision Y: a cell gy owns [gy, gy + 1)). The large BigDecor stand in his way as boxes
    // fitted to their models (Q-014, owner 2026-11-05: the pink house was walked through).
    struct SolidBox
    {
        float minX = 0.0f, maxX = 0.0f;
        float minY = 0.0f, maxY = 0.0f;
        float minZ = 0.0f, maxZ = 0.0f;

        [[nodiscard]] bool Contains(float x, float y, float z) const noexcept
        {
            return x > minX && x < maxX && y >= minY && y < maxY && z > minZ && z < maxZ;
        }
    };

    // Unit cells used by crate point collision (Y from its floor, before the render shift).
    [[nodiscard]] inline SolidBox CollisionCellBox(float x, float y, float z) noexcept
    { return {x-.5f,x+.5f,y,y+1.0f,z-.5f,z+.5f}; }

    // A BigDecor model's shape as drawn, in boxes relative to its anchor cell: X and Z from the
    // cell's centre, Y from its floor, in blocks, before the cell's own quarter turns: one box per
    // half-block slice of height (a palm's trunk is thin, its crown wide). The game reads them from
    // avatars3d/objects/solid.txt and hands them to WorldRuntime::SetBigDecorShapes.
    using BigDecorShapes = std::unordered_map<std::uint16_t, std::vector<SolidBox>>;

    // Reads a solid.txt: "box <icon> <min X> <max X> <min Y> <max Y> <min Z> <max Z>" a line, comments
    // (#) and blank lines skipped. The boxes are kept apart from the models on purpose: a model drawn
    // better must not change what can be walked through. A line that is none of these is left out, and
    // `badLine` (when given) gets the first one.
    [[nodiscard]] inline BigDecorShapes ReadBigDecorShapes(std::istream& in, std::string* badLine = nullptr)
    {
        BigDecorShapes shapes;
        for (std::string line; std::getline(in, line);)
        {
            if (line.find_first_not_of(" \t\r") == std::string::npos || line[0] == '#')
            {
                continue;
            }
            std::istringstream words(line);
            std::string kind;
            std::uint16_t icon = 0;
            SolidBox box;
            if (words >> kind >> icon >> box.minX >> box.maxX >> box.minY >> box.maxY >> box.minZ >> box.maxZ &&
                kind == "box" && box.minX < box.maxX && box.minY < box.maxY && box.minZ < box.maxZ)
            {
                shapes[icon].push_back(box);
            }
            else if (badLine != nullptr && badLine->empty())
            {
                *badLine = line;
            }
        }
        return shapes;
    }
}
