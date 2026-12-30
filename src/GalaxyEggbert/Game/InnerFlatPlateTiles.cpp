#include "InnerFlatPlateTiles.hpp"

#include <GalaxyEggbert/BlockTypes.hpp>

namespace GalaxyEggbert::Game
{
    Render::PlateAxis GetInnerFlatPlateAxis(int icon, bool rotated)
    {
        Render::PlateAxis axis;
        switch (icon)
        {
            case 368:
            case 369:
            case 370:
            case 371:
            case 372:
                axis = Render::PlateAxis::Y;
                break;
            default:
                axis = Render::PlateAxis::Z;
                break;
        }
        // 90-degree rotation (2026-07-11, user feedback) -- e.g. Saw needs
        // to face whichever way its OWN corridor runs, which varies per
        // placement, not per icon (real mobile-eggbert's 2D sprite has no
        // axis concept at all). PlateAxis::Y is left unchanged -- no
        // rotation-eligible horizontal-plate icon exists yet, and rotating
        // one 90 degrees around its own vertical normal isn't a simple
        // axis-enum swap the way X<->Z is.
        if (rotated && axis == Render::PlateAxis::X)
        {
            axis = Render::PlateAxis::Z;
        }
        else if (rotated && axis == Render::PlateAxis::Z)
        {
            axis = Render::PlateAxis::X;
        }
        return axis;
    }
}
