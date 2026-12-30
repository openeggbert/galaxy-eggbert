#include "BlupiController.hpp"
#include "PlateRotationMetadata.hpp"
#include "BarRows.hpp"
#include "LavaHeight.hpp"
#include "FanGeometry.hpp"
#include "BlockModels.hpp"
#include "WorldRuntime.hpp"

#include <GalaxyEggbert/BlockDefinitionRegistry.hpp>
#include <GalaxyEggbert/BlockTypes.hpp>
#include <GalaxyEggbert/Worlds/Block.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace GalaxyEggbert::Game
{
    namespace
    {
        constexpr int kWorldCenterX = WorldRuntime::kWorldCenterX;
        constexpr int kWorldCenterZ = WorldRuntime::kWorldCenterZ;

        // The crates of the Step() running now (SetCrateCells()), for the static solidity checks
        // below; null outside Step(). Each is its centre, raw grid: a unit cube from x - 0.5 to
        // x + 0.5, y to y + 1, z - 0.5 to z + 0.5 (between two cells while it is pushed).
        thread_local const std::vector<std::array<float, 3>>* g_crateCells = nullptr;
        // The solid boxes of the same Step() (SetSolidBoxes(): the BigDecor), null outside it.
        thread_local const std::vector<SolidBox>* g_solidBoxes = nullptr;

        // A crate in cell (gx, gy, gz) (the cell its centre is nearest), or a solid box holding the
        // cell's middle.
        bool IsCrateCell(int gx, int gy, int gz)
        {
            if (g_solidBoxes != nullptr &&
                std::any_of(g_solidBoxes->begin(), g_solidBoxes->end(), [&](const SolidBox& box)
                            { return box.Contains(static_cast<float>(gx), static_cast<float>(gy) + 0.5f,
                                                  static_cast<float>(gz)); }))
            {
                return true;
            }
            return g_crateCells != nullptr &&
                   std::any_of(g_crateCells->begin(), g_crateCells->end(), [&](const std::array<float, 3>& c)
                   {
                       return std::lround(c[0]) == gx && std::lround(c[1]) == gy && std::lround(c[2]) == gz;
                   });
        }

        // A crate's cube or a solid box holds the point (raw grid X/Z, Y).
        bool IsCrateAt(float gxf, float y, float gzf)
        {
            if (g_solidBoxes != nullptr &&
                std::any_of(g_solidBoxes->begin(), g_solidBoxes->end(),
                            [&](const SolidBox& box) { return box.Contains(gxf, y, gzf); }))
            {
                return true;
            }
            return g_crateCells != nullptr &&
                   std::any_of(g_crateCells->begin(), g_crateCells->end(), [&](const std::array<float, 3>& c)
                   {
                       return CollisionCellBox(0,c[1],0).Contains(gxf-c[0],y,gzf-c[2]);
                   });
        }

        thread_local int g_terrainAnimationPhase = 0;

        struct CrateCellsScope
        {
            CrateCellsScope(const std::vector<std::array<float, 3>>& cells, const std::vector<SolidBox>& boxes, int phase)
            {
                g_terrainAnimationPhase = phase;
                g_crateCells = &cells;
                g_solidBoxes = &boxes;
            }
            ~CrateCellsScope()
            {
                g_terrainAnimationPhase = 0;
                g_crateCells = nullptr;
                g_solidBoxes = nullptr;
            }
        };

        // Set for one Step() while Blupi flies the helicopter or the overcraft, which pass the
        // flight barrier (BlockTypes::FlightBarrier, IsPointSolid).
        bool g_passesFlightBarrier = false;

        struct FlightBarrierScope
        {
            explicit FlightBarrierScope(bool passes) { g_passesFlightBarrier = passes; }
            ~FlightBarrierScope() { g_passesFlightBarrier = false; }
        };

        // A teleporter's top is a floor from above only (IsPointSolid): for Blupi's feet, coming down
        // onto it or standing on it, when they set off at or above it. Set round the feet's queries;
        // every other query (his head, his sides, his feet rising) passes it.
        float g_feetFrom = -1.0e9f;

        struct FeetScope
        {
            float saved;
            explicit FeetScope(float from) : saved(g_feetFrom) { g_feetFrom = from; }
            ~FeetScope() { g_feetFrom = saved; }
        };

        int ClampGrid(int v, int blocksPerAxis)
        {
            return std::clamp(v, 0, blocksPerAxis - 1);
        }

        // blupi.png icon indices grounded in the approved table_blupi data
        // summarized by mobile-eggbert-reference/08-animations.md
        // (kMarchFrames/kJumpFrames/kDownFrames/kUpFrames/kAirFrames).
        //
        // kStopFrames replaced 2026-07-18 (user question: "does Blupi get
        // bored and tap his foot after standing still for a while?") --
        // the old single-frame `{0}` here was an early 3D placeholder,
        // never the real data. The real `table_blupi` Stop record (id=1)
        // is 330 frames long, not 1 -- confirmed this is NOT a separate
        // "boredom timer" mechanism, just the natural consequence of Stop's
        // own real animation being a long (16.5s at the 20Hz reference
        // rate) idle-fidget cycle: mostly icon 0 (plain idle pose) with
        // periodic short twitches (23, 133) and one longer gesture
        // (135-138) baked directly into the table. Extracted via the same
        // table_blupi parser as every other array in this file (see
        // kChargeFrames' own comment for the validation method).
        constexpr int kStopFrames[] = {
            0, 0, 0, 0, 0, 23, 23, 23, 0, 0, 0, 0, 0, 0, 0, 0,
            0, 23, 23, 23, 23, 23, 23, 0, 0, 0, 0, 0, 0, 0, 0, 23,
            23, 23, 23, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 23, 23, 23,
            23, 23, 0, 0, 0, 23, 23, 23, 0, 0, 0, 0, 0, 0, 133, 133,
            0, 0, 0, 133, 133, 0, 0, 0, 0, 0, 0, 0, 133, 133, 0, 0,
            0, 0, 23, 23, 23, 23, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
            0, 23, 23, 0, 0, 0, 0, 0, 23, 23, 23, 0, 0, 0, 135, 135,
            136, 136, 137, 137, 137, 137, 137, 137, 137, 137, 138, 138, 137, 137, 137, 138,
            138, 137, 137, 137, 138, 138, 137, 137, 137, 138, 138, 137, 137, 137, 137, 137,
            137, 136, 136, 135, 135, 135, 0, 0, 0, 0, 0, 23, 23, 23, 0, 0,
            133, 133, 0, 0, 0, 23, 23, 23, 23, 0, 0, 0, 0, 0, 0, 0,
            23, 23, 0, 0, 0, 0, 0, 0, 0, 0, 133, 133, 0, 0, 0, 0,
            0, 23, 23, 23, 23, 0, 0, 0, 135, 135, 136, 136, 137, 137, 137, 137,
            137, 137, 137, 137, 138, 138, 137, 137, 137, 138, 138, 137, 137, 137, 138, 138,
            137, 137, 137, 138, 138, 137, 137, 137, 138, 138, 137, 137, 137, 138, 138, 137,
            137, 137, 138, 138, 137, 137, 137, 138, 138, 137, 137, 137, 138, 138, 137, 137,
            137, 138, 138, 137, 137, 137, 138, 138, 137, 137, 137, 138, 138, 137, 137, 137,
            137, 137, 137, 136, 136, 135, 135, 135, 0, 0, 0, 0, 0, 23, 23, 23,
            0, 0, 133, 133, 0, 0, 0, 23, 23, 23, 23, 0, 0, 0, 0, 0,
            0, 0, 23, 23, 0, 0, 0, 0, 0, 0, 0, 0, 133, 133, 0, 0,
            0, 0, 0, 23, 23, 23, 23, 0, 0, 0};
        constexpr int kMarchFrames[] = {5, 6, 7, 8, 9, 10};
        constexpr int kJumpFrames[]  = {17, 18, 19};
        constexpr int kAirFrames[]   = {169, 26, 170, 170, 27};
        constexpr int kDownFrames[]  = {33, 34, 35};
        constexpr int kUpFrames[]    = {44};

        // blupi.png icon indices for StopEcrase(72)/MarchEcrase(73)/
        // Balloon(66)/Teleporting(74) -- a fresh, narrowly-scoped
        // transcription of exactly these 4 mobile-eggbert
        // Tables::table_blupi records, added 2026-07-11 with explicit user
        // approval (plan.md E3D-MIG-064; unlike the 5 arrays above, no
        // pre-approved in-repo source existed for these). -1 is the real
        // "invisible frame" sentinel (same convention as the Temp tile,
        // 02-tiles.md) -- GetAnimIcon() below substitutes icon 0 (the real
        // idle/Stop pose) for it, a deliberate simplification since this
        // debug HUD indicator has no "draw nothing this frame" mechanism,
        // not a claim that icon 0 is what real mobile-eggbert shows there.
        constexpr int kStopEcraseFrames[]  = {320};
        constexpr int kMarchEcraseFrames[] = {
            319, 319, 318, 318, 317, 317, 318, 318, 319, 319, 320, 320,
            321, 321, 322, 322, 323, 323, 322, 322, 321, 321, 320, 320};
        constexpr int kBalloonFrames[] = {
            291, 291, 292, 292, 293, 293, 294, 294,
            295, 295, 294, 294, 293, 293, 292, 292};
        constexpr int kTeleportingFrames[] = {
            1, 1, 2, 2, 3, 3, 4, 4, 270, 270, 269, 269, 268, 268, 0, 0,
            1, 2, 3, 4, 270, 269, 268, 0, 1, 2, 3, 4, 270, 269, 268, 0,
            1, 3, 270, 268, 2, 4, 269, 0, 1, 3, 270, 268, 2, 4, 269, 0,
            -1, 3, 270, -1, 2, -1, 269, 0, 1, -1, -1, 268, -1, -1, 269, -1,
            -1, -1, -1, 270, -1, -1, 2, -1, -1, -1, -1, -1, -1, 29, 46, 47,
            -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
            -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
            -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};

        // blupi.png icon indices for the 6 real DeathCause hurt-sprite states
        // (Clear1/2/3/4/Glu/Drown, plan.md `067`/`158`) and the 3 real
        // PickupFreezeKind states (Sucette/Drink/Charge, plan.md `173`) --
        // parsed directly out of ../mobile-eggbert/src/WindowsPhoneSpeedyBlupi/
        // Tables.cpp's own table_blupi (a small script mirroring
        // Decor.cpp:2393-2400's own [actionID, frameCount, threshold,
        // frame0..frameN-1] record layout, not by hand), added 2026-07-16
        // under the user's standing blanket approval (2026-07-14) for small
        // real data-table transcriptions -- validated by cross-checking the
        // same script against GalaxyEggbert::Def::BlupiAction::Teleporte(74) first, which
        // reproduced kTeleportingFrames above byte-for-byte. -1 is the real
        // "invisible frame" sentinel (same convention as kTeleportingFrames);
        // GetAnimIcon() substitutes icon 0 for it, same simplification.
        constexpr int kClear1Frames[] = {
            40, 40, 40, 40, 41, 41, 41, 41, 40, 40, 40, 40, 40, 40, 40, 41,
            41, 41, 40, 40, 40, 40, 40, 40, 40, 41, 41, 41, 40, 40, 42, 42,
            42, 43, 43, 43, 44, 44, 44, 45, 45, 45, 46, 46, 47, 47, 46, 46,
            47, 47, 46, 46, 47, 47, 46, 46, 47, 47, 46, 46, 47, 47, 46, 46,
            47, 47, 46, 46, 47, 47};
        constexpr int kClear2Frames[] = {-1};
        constexpr int kClear3Frames[] = {
            40, 40, 40, 40, 41, 41, 41, 41, 40, 40, 40, 40, 40, 40, 40, 41,
            41, 41, 40, 40, 40, 40, 40, 40, 40, 41, 41, 41, 40, 40, -1, -1,
            -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
            -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
            -1, -1, -1, -1, -1, -1};
        constexpr int kClear4Frames[] = {
            324, 325, 324, 325, 324, 325, 324, 325, 324, 325, 324, 325, 324, 325,
            324, 325, 324, 325, 324, 325, 324, 324, 325, 325, 326, 326, 327, 327,
            328, 328, 329, 329, 330, 330, 331, 331, 332, 332, 333, 333, 334, 334,
            333, 333, 332, 332, 331, 331, 330, 330, 329, 329, 329, 330, 330, 330,
            331, 331, 331, 332, 332, 332, 333, 333, 333, 334, 334, 334, 333, 333,
            333, 332, 332, 332, 331, 331, 331, 330, 330, 330, 329, 329, 329, 329,
            329, 329, 329, 329, 329, 329, 329, 329, 329, 329, 329, 329, 329, 329,
            329, 329, 329, 329, 329, 329, 329, 329, 329, 329, 329, 329};
        constexpr int kGluFrames[] = {
            168, 168, 169, 169, 170, 170, 171, 171, 170, 170, 169, 169, 168, 168,
            169, 169, 169, 168, 168, 169, 169, 170, 170, 169, 168};
        constexpr int kDrownFrames[] = {
            93, 96, 98, 94, 95, 93, 95, 98, 93, 94, 96, 96, 94, 94, 98, 98,
            93, 93, 97, 97, 94, 94, 94, 96, 96, 96, 93, 93, 93, 93, 94, 94,
            94, 94, 94, 97, 97, 97, 97, 97, 76, 76, 76, 76, 76, 76, 76, 76,
            76, 76, 79, 79, 76, 76, 76, 76, 79, 79, 76, 76, 76, 76, 76, 76,
            76, 76, 76, 76, 76, 76, 76, 76, 76, 76, 76, 76, 76, 76, 76, 76,
            76, 76, 76, 76, 76, 76, 76, 76, 76, 76};
        constexpr int kSucetteFrames[] = {
            234, 234, 235, 235, 236, 236, 235, 235, 234, 234, 235, 235, 236, 236,
            235, 235, 234, 234, 235, 235, 236, 236, 235, 235, 234, 234, 235, 235,
            236, 236, 235, 235};
        constexpr int kDrinkFrames[] = {253, 253, 254, 254};
        constexpr int kChargeFrames[] = {
            1, 3, 270, 268, 1, 3, 270, 268, 1, 3, 270, 268, 1, 3, 270, 268,
            1, 3, 270, 268, 1, 3, 270, 268, 1, 3, 270, 268, 1, 3, 270, 268,
            1, 2, 3, 4, 270, 269, 268, 0, 1, 2, 3, 4, 270, 269, 268, 0,
            1, 1, 2, 2, 3, 3, 4, 4, 270, 270, 269, 269, 268, 268, 0, 0};

        // blupi.png icon indices for vehicle Stop/March, Swim/Surf Stop/
        // March, and Hide (plan.md BLUPI-037/038/047/058/069/084/088/091/
        // 094/040/041/043/044/051, found 2026-07-18 while auditing the HUD
        // animation icon's real scope) -- same extraction script as the
        // block above (validated against it byte-for-byte via kChargeFrames
        // and kTeleportingFrames), same user data-transcription approval.
        constexpr int kStopHelicoFrames[]  = {61};
        constexpr int kMarchHelicoFrames[] = {61, 62, 63, 62, 61, 64, 65, 64};
        constexpr int kStopJeepFrames[]  = {111, 111, 110, 110, 111, 111, 112, 112};
        constexpr int kMarchJeepFrames[] = {111, 111, 110, 110, 111, 111, 112, 112};
        constexpr int kStopTankFrames[] = {
            238, 238, 239, 239, 240, 240, 241, 241, 241, 241, 241, 241, 241, 241,
            241, 241, 240, 240, 241, 241, 240, 240, 241, 241, 241, 241, 241, 241,
            241, 241, 241, 241, 241, 241, 240, 240, 241, 241, 240, 240, 241, 241,
            241, 241, 241, 241, 241, 241, 240, 240, 239, 239, 238, 238, 238, 238,
            238, 238, 237, 237, 238, 238, 237, 237};
        constexpr int kMarchTankFrames[] = {238, 238, 237, 237, 238, 238, 239, 239};
        constexpr int kStopSkateFrames[] = {
            182, 182, 182, 182, 208, 208, 208, 208, 208, 182, 182, 182, 182, 182,
            182, 208, 208, 208, 208, 208, 194, 194, 194, 182, 182, 182, 182, 208,
            208, 208, 208, 208, 182, 182, 182, 182, 182, 182, 208, 208, 208, 208,
            182, 182, 182, 182, 182, 182, 182, 182, 194, 194, 194, 195, 195, 195,
            196, 196, 196, 197, 197, 197, 198, 198, 198, 198, 197, 197, 197, 196,
            196, 196, 195, 195, 195, 194, 194, 194, 182, 182, 182, 182, 208, 208,
            208, 208, 182, 182, 182, 182, 194, 194, 194, 195, 195, 195, 196, 196,
            196, 197, 197, 197, 198, 198, 198, 198, 197, 197, 197, 196, 196, 196,
            195, 195, 195, 194, 194, 194, 182, 182, 182, 182, 208, 208, 208, 208,
            182, 182, 182, 182, 210, 210, 211, 211, 211, 211, 211, 211, 210, 210};
        constexpr int kMarchSkateFrames[] = {
            182, 183, 184, 185, 186, 187, 182, 183, 184, 185, 186, 187, 182, 183,
            184, 185, 186, 187, 182, 182, 182, 182, 182, 182, 182, 183, 184, 185,
            186, 187, 182, 182, 182, 182, 182, 182, 182, 182, 182, 182, 182, 182,
            182, 183, 184, 185, 186, 187, 182, 182, 182, 182, 182, 182, 182, 182,
            182, 182, 182, 182, 182, 182, 182, 182, 182, 182, 182, 183, 184, 185,
            186, 187, 182, 182, 182, 182, 182, 182, 182, 182, 182, 182, 182, 182,
            182, 182, 182, 182, 182, 182, 182, 182, 182, 182, 182, 182};
        constexpr int kJumpSkateFrames[] = {210, 211, 212};
        constexpr int kAirSkateFrames[]  = {213, 213, 214, 214, 215, 215, 214, 214};
        constexpr int kSlowdownSkateFrames[] = {211}; // table_blupi 85
        constexpr int kStopOverFrames[]  = {315};
        constexpr int kMarchOverFrames[] = {
            296, 297, 298, 299, 300, 301, 302, 301, 300, 299, 298, 297};
        constexpr int kStopNageFrames[] = {76, 76, 76, 76, 76, 76, 77, 77, 77, 77};
        constexpr int kMarchNageFrames[] = {
            76, 76, 77, 77, 78, 78, 79, 79, 80, 80, 81, 81, 39, 39};
        constexpr int kStopSurfFrames[] = {
            93, 93, 94, 94, 95, 95, 96, 96, 97, 97, 98, 98};
        constexpr int kMarchSurfFrames[] = {
            93, 93, 94, 94, 95, 95, 96, 96, 97, 97, 98, 98};
        constexpr int kHideFrames[] = {276, 277, 278, 279, 280, 281, 282, 283, 284};
        // table_blupi StopSuspend (31) and MarchSuspend (32), Tables.cpp (standing approval for
        // animation tables): hanging still -- swinging, with two hand-over-hand pauses -- and
        // moving along the bar.
        constexpr int kStopSuspendFrames[] = {
            156, 156, 156, 156, 157, 157, 157, 157, 158, 158, 158, 158, 157, 157, 157, 157,
            156, 156, 156, 156, 157, 157, 157, 157, 158, 158, 158, 158, 157, 157, 157, 157,
            156, 156, 156, 156, 157, 157, 157, 157, 158, 158, 158, 158, 157, 157, 157, 157,
            156, 156, 156, 156, 157, 157, 157, 157, 158, 158, 158, 158, 157, 157, 157, 157,
            156, 156, 156, 156, 157, 157, 157, 157, 158, 158, 158, 158, 157, 157, 157, 157,
            156, 156, 156, 156, 157, 157, 157, 157, 158, 158, 158, 158, 157, 157, 157, 157,
            156, 156, 156, 156, 157, 157, 157, 157, 158, 158, 158, 158, 157, 157, 157, 157,
            144, 144, 143, 143, 151, 151, 162, 162, 163, 163, 164, 164, 163, 163, 162, 162,
            163, 163, 164, 164, 163, 163, 162, 162, 163, 163, 164, 164, 163, 163, 162, 162,
            163, 163, 164, 164, 163, 163, 162, 162, 151, 151, 143, 143, 144, 144, 157, 157,
            156, 156, 156, 156, 157, 157, 157, 157, 158, 158, 158, 158, 157, 157, 157, 157,
            156, 156, 156, 156, 157, 157, 157, 157, 158, 158, 158, 158, 157, 157, 157, 157,
            156, 156, 156, 156, 157, 157, 157, 157, 158, 158, 158, 158, 157, 157, 157, 157,
            156, 156, 156, 156, 157, 157, 157, 157, 158, 158, 158, 158, 157, 157, 157, 157,
            144, 144, 143, 143, 151, 151, 162, 162, 163, 163, 164, 164, 163, 163, 162, 162,
            163, 163, 164, 164, 163, 163, 162, 162, 163, 163, 164, 164, 163, 163, 162, 162,
            163, 163, 164, 164, 163, 163, 162, 162, 151, 151, 143, 143, 151, 151, 162, 162,
            163, 163, 164, 164, 163, 163, 162, 162, 163, 163, 164, 164, 163, 163, 162, 162,
            163, 163, 164, 164, 163, 163, 162, 162, 163, 163, 164, 164, 163, 163, 162, 162,
            163, 163, 164, 164, 163, 163, 162, 162, 163, 163, 164, 164, 163, 163, 162, 162,
            151, 151, 143, 143, 144, 144, 157, 157};
        constexpr int kNonFrames[] = {1, 1, 227, 227, 228, 228, 229, 229, 228, 228, 227, 227, 226, 226, 227, 227, 1, 1}; // table_blupi 84
        constexpr int kJumpSuspendFrames[] = {157, 157, 165, 165, 165, 165, 166, 166, 166, 166}; // table_blupi 34
        constexpr int kMarchSuspendFrames[] = {
            144, 144, 145, 145, 146, 146, 145, 145, 144, 144, 143, 143};
        constexpr int kPushFrames[] = {49, 50, 51, 52, 53, 54};
        // table_blupi StopPop (28) and Pop (29), Tables.cpp: holding a crate, pulling it.
        constexpr int kStopPopFrames[] = {122, 122, 122, 125, 125, 125};
        constexpr int kPopFrames[] = {126, 125, 124, 123, 122, 121};
        // table_blupi Win (13): the cheer at the exit.
        constexpr int kWinFrames[] = {41, 41, 42, 42, 43, 43};
        // table_blupi Turn (3): turning round.
        constexpr int kTurnFrames[] = {1, 1, 2, 2, 3, 3};
        // table_blupi Vertigo (8) and Recede (9): teetering at a ledge, stepping back from it.
        constexpr int kVertigoFrames[] = {0, 169, 26, 170, 27, 171, 28, 172};
        constexpr int kRecedeFrames[] = {5, 6, 7, 8, 9, 10};
        constexpr int kAdvanceFrames[] = {5, 6, 7, 8, 9, 10}; // table_blupi 10, the same icons
        // table_blupi JumpAie (36), Ouf1a/Ouf1b (44/45, one table), Ouf3 (47), Ouf4 (48): his
        // reactions (BlupiController::kJumpAieSpeed's comment).
        constexpr int kJumpAieFrames[] = {135, 177, 177, 178, 178, 179, 179, 180, 180, 179, 179,
                                          178, 178, 179, 179, 180, 180, 179, 179, 178, 178, 179,
                                          179, 180, 180, 179, 179, 178, 178, 177, 177, 135};
        constexpr int kOuf1Frames[] = {1, 1, 222, 222, 222, 222, 223, 223, 224, 224, 225, 225, 225, 225, 225,
                                       224, 223, 222, 222, 222, 223, 223, 224, 224, 225, 225, 225, 1, 1};
        constexpr int kOuf3Frames[] = {135, 135, 136, 136, 137, 137, 231, 231, 231, 231, 230, 230,
                                       231, 231, 231, 231, 230, 230, 231, 231, 231, 231, 230, 230,
                                       231, 231, 231, 231, 137, 137, 136, 136, 135, 135};
        // table_blupi StopMarch (60) and StopJump (61).
        constexpr int kStopMarchFrames[] = {19, 18, 19};
        constexpr int kStopJumpFrames[] = {34, 35, 34, 34, 33};
        constexpr int kOuf2Frames[] = {1, 1, 227, 227, 228, 228, 229, 229, 228, 228, 227, 227, 226, 226, 227, 227,
                                       228, 228, 229, 229, 228, 228, 227, 227, 226, 226, 227, 227, 228, 228, 1, 1};
        // table_blupi Ouf5 (65): dropped off a bar, he shakes it off (blupi-ouf5.rd4).
        constexpr int kOuf5Frames[] = {1, 1, 288, 288, 289, 289, 290, 290, 290, 289, 288, 288, 289, 289, 290,
                                       290, 290, 289, 288, 288, 289, 289, 290, 290, 290, 289, 288, 288, 289, 289,
                                       290, 290, 290, 289, 288, 288, 289, 289, 290, 290, 290, 289, 1, 1};
        constexpr int kOuf4Frames[] = {0, 0, 135, 135, 136, 136, 137, 137, 232, 233, 232, 233, 232, 233,
                                       232, 233, 232, 233, 232, 233, 232, 233, 232, 233, 232, 233, 232,
                                       233, 232, 233, 232, 233, 137, 137, 136, 136, 135, 135, 0, 0};
        // Real table_blupi Bye record (id 30, Tables.cpp; transcribed
        // 2026-10-25 under the owner's standing approval for small data
        // tables): the front-facing wave of the world-select farewell,
        // looping for the whole kByeDuration freeze. Without it Bye showed
        // Stop's first frame (user report: the farewell froze).
        constexpr int kByeFrames[] = {25, 25, 29, 29, 46, 46, 47, 47, 46, 46, 29, 29};
        constexpr int kSwitchFrames[] = {0, 268, 268, 269, 269, 269, 269, 268, 268, 0};
        constexpr int kFireTankFrames[] = {251, 251, 238, 238, 238, 238};
        // table_blupi 58 (HelicoGlu): the helicopter's glue drop.
        constexpr int kHelicoGluFrames[] = {274, 274, 271, 271, 271, 271, 272, 272, 273, 273, 273, 273, 274, 274};
        constexpr int kTakeDynamiteFrames[] = {
            1, 1, 2, 2, 41, 41, 42, 42, 43, 43, 42, 42, 41, 41, 2, 2, 1, 1};
        constexpr int kPutDynamiteFrames[] = {
            135, 135, 137, 137, 231, 231, 231, 231, 230, 230, 231, 231, 231, 231,
            230, 230, 231, 231, 231, 231, 230, 230, 137, 137, 135, 135};
        constexpr int kTakeSkateFrames[] = {
            17, 17, 18, 18, 19, 19, 1, 1, 215, 215, 214, 214, 213, 213, 212, 212,
            211, 211, 210, 210};
        constexpr int kDeposeSkateFrames[] = {
            210, 210, 211, 211, 212, 212, 213, 213, 214, 214, 215, 215, 1, 1, 19,
            19, 18, 18, 17, 17};
        constexpr int kMockeryFrames[] = {
            263, 264, 265, 264, 263, 264, 265, 264, 263, 264, 265, 264, 263, 264,
            265, 264, 263, 264, 265, 264, 263, 264, 265, 264, 263, 264, 265, 264,
            263, 264, 265, 264, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 23, 23, 23, 0, 0,
            0, 0, 0, 0, 0, 0, 0, 0, 23, 23, 0, 0, 0, 0, 0, 0, 0, 133, 133, 0,
            0, 0, 133, 133, 0, 0, 0, 0, 0, 0, 0, 133, 133, 0, 0, 0, 0, 23, 23,
            23, 23, 0, 0, 0, 0};
        constexpr int kMockeryiFrames[] = {
            1, 1, 2, 2, 3, 3, 285, 286, 287, 286, 285, 286, 287, 286, 285, 286,
            287, 286, 285, 286, 287, 286, 285, 286, 287, 286, 285, 286, 287, 286,
            285, 286, 287, 286, 285, 286, 287, 286, 3, 3, 2, 2, 1, 1, 0, 0, 0,
            0, 0, 0, 0, 0, 0, 0, 23, 23, 23, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 23,
            23, 0, 0, 0, 0, 0, 0, 0, 133, 133, 0, 0, 0, 133, 133, 0, 0, 0, 0,
            0, 0, 0, 133, 133, 0, 0, 0, 0, 23, 23, 23, 23, 0, 0, 0, 0};
        constexpr int kMockerypFrames[] = {
            1, 1, 288, 288, 289, 289, 290, 290, 290, 289, 288, 288, 289, 289,
            290, 290, 290, 289, 288, 288, 289, 289, 290, 290, 290, 289, 288,
            288, 289, 289, 290, 290, 290, 289, 288, 288, 289, 289, 290, 290,
            290, 289, 288, 288, 289, 289, 290, 290, 290, 290, 290, 290, 290,
            290, 290, 290, 290, 290, 1, 1};

    }

    void BlupiController::SetPosition(float x, float y, float z) noexcept
    {
        m_x = x;
        m_y = y;
        m_z = z;
        m_velocityY = 0.0f;
        m_onGround = false;
    }

    void BlupiController::SettleOnGround(const Worlds::World& world, bool tempPassable)
    {
        const CrateCellsScope crates(m_crateCells, m_solidBoxes, m_terrainAnimationPhase);
        const FlightBarrierScope flight(m_vehicleMode == VehicleMode::Helicopter ||
                                       m_vehicleMode == VehicleMode::Overcraft);
        m_onGround = ResolveMove(world, m_x, m_y, m_z, 0.0f, 0.0f, 0.0f, tempPassable,
                                 true, false, MovementHalfWidth()).onGround;
        m_marchTicks = 0.0f;
        if (m_onGround)
        {
            m_velocityY = 0.0f;
        }
    }

    std::optional<float> BlupiController::FindStandingGroundBelow(const Worlds::World& world,
        float x, float y, float z, bool tempPassable) const
    {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return std::nullopt;
        const float size = static_cast<float>(world.blocksPerAxis());
        if (x + kWorldCenterX - kBodyHalfWidth < -.5f || x + kWorldCenterX + kBodyHalfWidth >= size - .5f ||
            z + kWorldCenterZ - kBodyHalfWidth < -.5f || z + kWorldCenterZ + kBodyHalfWidth >= size - .5f)
            return std::nullopt;
        const CrateCellsScope crates(m_crateCells, m_solidBoxes, m_terrainAnimationPhase);
        const FlightBarrierScope flight(false); // room for a standing Blupi
        for (int step = static_cast<int>(std::floor(std::min(y, size) * 64)); step >= 0; --step)
        {
            const float feetY = static_cast<float>(step) / 64;
            // The same ground test and floor-from-above scope as SettleOnGround/ResolveMove.
            const auto ground = ResolveMove(world, x, feetY, z, 0, -.05f, 0, tempPassable,
                                            true, false, kBodyHalfWidth);
            if (!ground.onGround || !ground.blockedY) continue;
            const auto box = MovementBodyBox(x, ground.y, z, kBodyHalfWidth);
            bool clear = true;
            const auto intersects = [&](const SolidBox& raw) {
                return box.maxX + kWorldCenterX > raw.minX && box.minX + kWorldCenterX < raw.maxX &&
                       box.maxY > raw.minY && box.minY < raw.maxY &&
                       box.maxZ + kWorldCenterZ > raw.minZ && box.minZ + kWorldCenterZ < raw.maxZ;
            };
            for (const auto& raw : m_solidBoxes) if (intersects(raw)) { clear = false; break; }
            for (int ix = 0; ix <= 6 && clear; ++ix)
                for (int iz = 0; iz <= 6 && clear; ++iz)
                    for (int iy = 0; iy <= 8 && clear; ++iy)
                        clear = !IsPointSolid(world, box.minX + (box.maxX-box.minX)*ix/6,
                            box.minY + (box.maxY-box.minY)*iy/8, box.minZ + (box.maxZ-box.minZ)*iz/6, tempPassable);
            if (clear) return ground.y;
        }
        return std::nullopt;
    }

    void BlupiController::RideLift(float x, float y, float z) noexcept
    {
        // Rising, he has just jumped (or a flying vehicle climbs) off the lift: in the original
        // a lift is ground he jumps from, so it no longer holds him (D52). Riding, his upward
        // speed is always zero: this snap resets it every frame.
        if (m_velocityY > 0.0f)
        {
            return;
        }
        m_x = x;
        m_y = y;
        m_z = z;
        m_velocityY = 0.0f;
        m_onGround = true;
    }

    void BlupiController::RideLift(const Worlds::World& world, float x, float y, float z) noexcept
    {
        // Ground under any part of his foot (the vertigo test's, 0.15 either way: D54's reach).
        constexpr float kFoot = 0.15f;
        constexpr float kFootPoints[5][2] = {{0.0f, 0.0f}, {kFoot, 0.0f}, {-kFoot, 0.0f}, {0.0f, kFoot}, {0.0f, -kFoot}};
        if (y < m_y)
        {
            const FeetScope feet(m_y);
            for (const auto& foot : kFootPoints)
            {
                if (IsPointSolid(world, m_x + foot[0], m_y - 0.05f, m_z + foot[1], false, false))
                {
                    return;
                }
            }
        }
        RideLift(x, y, z);
    }

    void BlupiController::FollowCrate(const Worlds::World& world, float x, float z, float maxStep,
                                      bool tempPassable)
    {
        float dx = x - m_x;
        float dz = z - m_z;
        const float distance = std::sqrt(dx * dx + dz * dz);
        if (distance < 1e-6f)
        {
            return;
        }
        if (distance > maxStep)
        {
            dx *= maxStep / distance;
            dz *= maxStep / distance;
        }
        const CrateCellsScope crateCells(m_crateCells, m_solidBoxes, m_terrainAnimationPhase);
        const MoveResult moved = ResolveMove(world, m_x, m_y, m_z, dx, 0.0f, dz, tempPassable);
        m_x = moved.x;
        m_z = moved.z;
    }

    bool BlupiController::IsClearAt(const Worlds::World& world, float x, float y, float z, bool tempPassable)
    {
        return !IsPointSolid(world, x, y + 0.05f, z, tempPassable) &&
               !IsPointSolid(world, x, y + kHeadHeight, z, tempPassable);
    }

    bool BlupiController::CanLeaveVehicle(const Worlds::World& world, bool ridingLift, bool tempPassable) const
    {
        if (!IsInVehicle() || !m_onGround || ridingLift)
        {
            return false;
        }
        if (m_vehicleMode == VehicleMode::Helicopter || m_vehicleMode == VehicleMode::Overcraft)
        {
            // The probes at x + 20..22 and x + 38..40 of his 60 px box: 9 px either side.
            constexpr float kProbe = 9.0f / 64.0f;
            const float fx = std::sin(m_yaw);
            const float fz = -std::cos(m_yaw);
            const FeetScope feet(m_y);
            return IsPointSolid(world, m_x + fx * kProbe, m_y - 0.05f, m_z + fz * kProbe, tempPassable, false) &&
                   IsPointSolid(world, m_x - fx * kProbe, m_y - 0.05f, m_z - fz * kProbe, tempPassable, false);
        }
        if (m_vehicleMode == VehicleMode::Skateboard)
        {
            // m_blupiVitesseX < 8 (px a 20 Hz tick); the original's sign test is its screen's
            // left/right, read here as the speed either way.
            constexpr float kSkateLeaveSpeed = 8.0f * 20.0f / 64.0f;
            return std::fabs(m_vehicleSpeed) < kSkateLeaveSpeed;
        }
        return true;
    }

    bool BlupiController::HelicopterHitsCeiling(const Worlds::World& world, bool tempPassable) const
    {
        if (m_vehicleMode != VehicleMode::Helicopter)
        {
            return false;
        }
        const float probeY = m_y + kHelicoCrashBandTop;
        // m_blupiPos.Y > 2: not against the world's top edge.
        if (probeY >= static_cast<float>(world.blocksPerAxis()))
        {
            return false;
        }
        // The blocks' quarter-cell masks, as DecorDetect's and his own horizontal collision: a
        // whole-cell test caught him where a mask let him in sideways (043's dome, the playthrough).
        return IsPointSolid(world, m_x, probeY, m_z, tempPassable, true);
    }

    bool BlupiController::CanStandAt(const Worlds::World& world, float x, float y, float z, bool tempPassable)
    {
        const FeetScope feet(y);
        return !IsPointSolid(world, x, y + 0.05f, z, tempPassable) &&
               !IsPointSolid(world, x, y + kHeadHeight, z, tempPassable) &&
               IsPointSolid(world, x, y - 0.05f, z, tempPassable, false);
    }

    bool BlupiController::IsSolidAt(const Worlds::World& world, int gx, int gy, int gz)
    {
        // Deliberately just "non-air", NOT sub-tile-aware (reverted
        // 2026-07-21 after discovering it broke ground detection for real
        // hazard tiles with an all-zero quarter-cell mask -- see
        // IsPointSolid()'s own comment on checkSubcell for the full
        // reasoning). HasJumpHeadroom()/GetBarreCellType()/ToggleGhost()
        // only ever needed this same whole-block coarseness to begin with.
        // A crate's cell is solid like a block (SetCrateCells()).
        if (IsCrateCell(gx, gy, gz))
        {
            return true;
        }
        return IsBlockSolidAt(world, gx, gy, gz);
    }

    bool BlupiController::IsBlockSolidAt(const Worlds::World& world, int gx, int gy, int gz)
    {
        // Decor is neither a floor nor a ceiling (D41): the original's empty quarter-cell mask.
        const auto block = world.getBlock(static_cast<std::uint16_t>(gx), static_cast<std::uint16_t>(gy),
                                          static_cast<std::uint16_t>(gz));
        return !block.isAir() && !GalaxyEggbert::GetBlockDefinition(block.type()).decor;
    }

    bool BlupiController::IsPointSolid(const Worlds::World& world, float x, float y, float z, bool tempPassable,
                                          bool checkSubcell)
    {
        const int blocksPerAxis = static_cast<int>(world.blocksPerAxis());
        const float gxf = x + kWorldCenterX;
        const float gzf = z + kWorldCenterZ;
        const int gx = ClampGrid(static_cast<int>(std::floor(gxf + 0.5f)), blocksPerAxis);
        // Y uses a DIFFERENT (bottom-anchored) convention than X/Z's
        // center-anchored one -- confirmed against GetGroundBlockType()'s
        // own `lround(m_y) - 1` and the old GroundHeightAt()'s own "+1 sits
        // at the top surface" contract: a solid block at grid index G gives
        // a standing surface at continuous Y=G+1, meaning grid cell G owns
        // continuous range [G, G+1), NOT [G-0.5, G+0.5) the way X/Z (and
        // the terrain renderer's own CENTER-anchored CubeMesh) do. This is
        // a real, pre-existing asymmetry between collision-space Y and
        // render-space Y in this engine (not something this refactor
        // introduces or should try to "fix") -- floor(y), not floor(y+0.5).
        const int gy = ClampGrid(static_cast<int>(std::floor(y)), blocksPerAxis);
        const int gz = ClampGrid(static_cast<int>(std::floor(gzf + 0.5f)), blocksPerAxis);
        if (IsCrateAt(gxf, y, gzf))
        {
            return true; // a whole cube, no sub-cell mask
        }
        // The blocks only: a crate is the cube where it is (above), not the cell it is nearest,
        // which differ while it is pushed.
        if (!IsBlockSolidAt(world, gx, gy, gz))
        {
            return false;
        }
        const auto blockType = world.getBlock(static_cast<std::uint16_t>(gx), static_cast<std::uint16_t>(gy),
                                               static_cast<std::uint16_t>(gz))
                                   .type();
        if (GalaxyEggbert::GetBlockDefinition(blockType).animation.baseIcon == GalaxyEggbert::BlockTypes::Lava)
        {
            const int frame = GalaxyEggbert::ResolveBlockAnimationIconAt(blockType, g_terrainAnimationPhase,
                gx, gy, gz) - GalaxyEggbert::BlockTypes::Lava;
            return y >= gy && y <= gy + LavaSurfaceHeight(frame, gxf - gx + .5f, gzf - gz + .5f);
        }
        // Same 4 special-case exclusions GroundHeightAt()/CeilingHeightAt()
        // used to hard-code (plan.md E3D-MIG-146/147/148/149) -- preserved
        // exactly, sub-tile fidelity below is additive precision on top of
        // these, not a replacement for them.
        if (tempPassable && blockType == GalaxyEggbert::BlockTypes::Temp)
        {
            return false;
        }
        if (GalaxyEggbert::BlockTypes::isDoorBar(blockType))
        {
            return true; // the whole cell, not the 2D bar's middle columns (BlockTypes::isDoorBar)
        }
        if (GalaxyEggbert::BlockTypes::isFan(blockType))
        {
            const auto base=GalaxyEggbert::GetBlockDefinition(blockType).animation.baseIcon;
            return FanBodySolid(base,IsPlateRotated(world,gx,gy,gz),gxf-gx,y-.5f-gy,gzf-gz);
        }
        if (blockType == GalaxyEggbert::BlockTypes::Drip)
        {
            // The slime drip hangs under a ceiling in an open cell and kills in Blupi's own cell
            // (Decor::IsGoutte, BD-0033): nothing stands on it.
            return false;
        }
        if (GalaxyEggbert::BlockTypes::isCrusher(blockType))
        {
            // It hangs in Blupi's own cell of a one-high passage and squashes him there (Decor::
            // IsEcraseur, its table_decor_quart mask empty): he walks into it, nothing stands on it.
            return false;
        }
        if (GalaxyEggbert::BlockTypes::isTeleporter(blockType))
        {
            // Its top is a floor from above (jumped on, Blupi fell through it: reported 2026-11-09), for
            // his feet only and only from above it (g_feetFrom): he still walks into the cell under it
            // to be teleported (GetBlockTypeAbove) and jumps under it, his head passing into it.
            return g_feetFrom >= static_cast<float>(gy) + 1.0f - 0.02f && y - static_cast<float>(gy) >= 0.5f;
        }
        if (GalaxyEggbert::BlockTypes::isWind(blockType) ||
            GalaxyEggbert::BlockTypes::isWater(blockType) ||
            GalaxyEggbert::BlockTypes::isBarre(blockType))
        {
            return false;
        }
        if (g_passesFlightBarrier && blockType == GalaxyEggbert::BlockTypes::FlightBarrier)
        {
            return false;
        }
        if (!checkSubcell || blockType > 440)
        {
            // checkSubcell=false: caller wants the same coarse "non-air
            // (minus the 4 exceptions above)" answer IsSolidAt() always
            // gave -- see this function's own header comment for why
            // ground/ceiling resolution needs this (several real hazard
            // tiles are genuinely thin/non-bulk per real quarter-cell data,
            // but this engine's own hazard-detection design depends on
            // Blupi resting on them). Out-of-catalog icon: no quarter-cell
            // data either way, matches the old whole-block default.
            return true;
        }
        // Real per-icon quarter-cell mask is inherently 2D (see this
        // function's own header comment) -- Z is deliberately unused, the
        // mask is extruded uniformly through this engine's own Z axis.
        // fracX is center-anchored (X uses that convention); fracY is
        // bottom-anchored (0 at the cell's own floor, 1 at its ceiling --
        // matches gy's own convention just above), 0..1 either way.
        const float fracX = gxf - (static_cast<float>(gx) - 0.5f);
        const float fracY = y - static_cast<float>(gy);
        const int col = std::clamp(static_cast<int>(fracX * 4.0f), 0, 3);
        const int row = std::clamp(static_cast<int>((1.0f - fracY) * 4.0f), 0, 3); // real row 0 = TOP
        const std::uint16_t bit =
            static_cast<std::uint16_t>(1u << static_cast<unsigned>(row * 4 + col));
        return (GalaxyEggbert::GetBlockDefinition(blockType).collisionMask & bit) != 0;
    }

    BlupiController::MoveResult BlupiController::ResolveMove(const Worlds::World& world, float startX,
                                                                  float startY, float startZ, float dx, float dy,
                                                                  float dz, bool tempPassable,
                                                                  bool checkSubcellHorizontal,
                                                                  bool checkSubcellVertical, float halfWidth)
    {
        MoveResult result;
        // A wall stops the box's leading face (OR-0017): its middle and both corners, at his feet
        // and his head. The corners stand a hair inside the box, so a wall along his side does not
        // catch him. Crates keep stopping his middle, as before: their push already places him
        // (CratePush.hpp, the original's distances).
        const float side = std::max(0.0f, halfWidth - 0.01f);
        // The box's bottom stands 2 px over his feet (Decor::BlupiRect: Bottom = pos.Y + 60 - 2), so
        // floor at his own level (a lift's top a hair under the deck's) is no wall to it.
        const float foot = MovementBodyBox(0,0,0,halfWidth).minY;
        const auto pointSolid = [&](float qx, float qy, float qz)
        {
            return IsPointSolid(world, qx, qy + foot, qz, tempPassable, checkSubcellHorizontal) ||
                   IsPointSolid(world, qx, qy + kHeadHeight, qz, tempPassable, checkSubcellHorizontal);
        };
        const auto faceSolid = [&](float cx, float cy, float cz, float fx, float fz, bool alongX)
        {
            if (pointSolid(cx, cy, cz))
            {
                return true;
            }
            if (halfWidth <= 0.0f)
            {
                return false;
            }
            const auto* crates = g_crateCells;
            g_crateCells = nullptr;
            bool solid = false;
            for (const float o : {0.0f, -side, side})
            {
                solid = solid || pointSolid(alongX ? fx : fx + o, cy, alongX ? fz + o : fz);
            }
            g_crateCells = crates;
            return solid;
        };
        // His box's corners under his feet and, rising, over his head (OR-0017): the original
        // stands him while any of his 36 px box is over ground (Decor::BlupiIsGround tests the box's
        // width under his feet) and stops him under a ceiling the same way.
        // Under his feet a corner counts only over a top (solid there, free at the box's bottom 2 px
        // up): a block beside him, as tall as he is, is a wall to his face, not ground (a saw's cell
        // he jumps past).
        const auto footprintSolid = [&](float px, float py, float pz, bool ground)
        {
            if (halfWidth <= 0.0f)
            {
                return false;
            }
            for (const float ox : {-side, side})
            {
                for (const float oz : {-side, side})
                {
                    // The corners read a cell's own shape, as his face does (a saw's cell is solid
                    // only at its foot), not the whole cell as the middle's ground test does.
                    if (IsPointSolid(world, px + ox, py, pz + oz, tempPassable, true) &&
                        (!ground || !IsPointSolid(world, px + ox, py + 0.05f + foot, pz + oz, tempPassable, true)))
                    {
                        return true;
                    }
                }
            }
            return false;
        };
        result.x = startX;
        result.y = startY;
        result.z = startZ;

        // March step count: fine enough that the resolved landing position
        // stays within existing test tolerances (VerifyBlupiMovement's
        // tightest ground-precision check is 0.01 units -- 0.005 gives a 2x
        // margin), mirroring real TestPath()'s "test every pixel" spirit at
        // a real-unit step this engine has no reason to make as fine as the
        // literal 1/64-unit (real single-pixel) resolution.
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        constexpr float kMaxStep = 0.005f;
        const int steps = std::max(1, static_cast<int>(std::ceil(distance / kMaxStep)));
        const float stepDx = dx / static_cast<float>(steps);
        const float stepDy = dy / static_cast<float>(steps);
        const float stepDz = dz / static_cast<float>(steps);

        float clearX = startX, clearY = startY, clearZ = startZ;
        // Each axis marches to its OWN full distance independently within
        // this one shared loop -- it freezes the instant IT hits something,
        // but does not stop the other two axes (fixed 2026-07-23, see
        // ResolveMove's header comment: this used to `return` the whole
        // march the instant ANY single axis blocked, which meant Y's tiny
        // per-tick gravity `dy` -- reasserted every frame while standing on
        // solid ground, since a grounded landing zeroes m_velocityY and
        // gravity only gets one frame to re-accumulate before the next
        // landing -- blocked on literally the FIRST micro-step almost every
        // tick, discarding essentially all of that tick's horizontal `dx`/
        // `dz` too even though X/Z were never themselves blocked: an
        // observed ~19x walking-speed regression). Tested as 3 axis-isolated
        // queries (not a combined (candidateX,candidateY,candidateZ) point)
        // so each axis can use its own checkSubcell setting within the SAME
        // merged march (INFRA-005 follow-up, 2026-07-22) -- a single
        // combined query has no way to apply fine precision to X/Z while
        // staying coarse for Y at the same time. Known, accepted scope
        // narrowing: a true diagonal "corner-cut" through a gap that
        // neither axis alone would block (all 3 coordinates solid only in
        // combination) is no longer separately detected -- this engine's
        // point-based collision was already an approximation of the real
        // rect-sweep TestPath() here, and this specific edge case is not
        // known to matter for this project's (axis-aligned) world content.
        bool xBlocked = false, yBlocked = false, zBlocked = false;
        for (int i = 1; i <= steps && !(xBlocked && yBlocked && zBlocked); ++i)
        {
            if (!xBlocked)
            {
                const float candidateX = startX + stepDx * static_cast<float>(i);
                const float faceX = candidateX + (stepDx > 0.0f ? halfWidth : stepDx < 0.0f ? -halfWidth : 0.0f);
                if (faceSolid(candidateX, clearY, clearZ, faceX, clearZ, true))
                {
                    xBlocked = true;
                }
                else
                {
                    clearX = candidateX;
                }
            }
            if (!yBlocked)
            {
                const float candidateY = startY + stepDy * static_cast<float>(i);
                const FeetScope feet(stepDy <= 0.0f ? clearY : -1.0e9f); // a floor for feet coming down only
                if (IsPointSolid(world, clearX, candidateY, clearZ, tempPassable, checkSubcellVertical) ||
                    (stepDy > 0.0f &&
                     IsPointSolid(world, clearX, candidateY + kHeadHeight, clearZ, tempPassable, checkSubcellVertical)) ||
                    footprintSolid(clearX, stepDy > 0.0f ? candidateY + kHeadHeight : candidateY, clearZ, stepDy <= 0.0f))
                {
                    yBlocked = true;
                }
                else
                {
                    clearY = candidateY;
                }
            }
            if (!zBlocked)
            {
                const float candidateZ = startZ + stepDz * static_cast<float>(i);
                const float faceZ = candidateZ + (stepDz > 0.0f ? halfWidth : stepDz < 0.0f ? -halfWidth : 0.0f);
                if (faceSolid(clearX, clearY, candidateZ, clearX, faceZ, false))
                {
                    zBlocked = true;
                }
                else
                {
                    clearZ = candidateZ;
                }
            }
        }
        // Rewind to the last confirmed-clear position per axis (mirrors real
        // TestPath()'s own out-param rewind) -- a diagonal move against a
        // wall still resolves the OTHER axis/axes that aren't actually
        // blocked (matches this engine's own pre-existing "slide along a
        // wall" behavior from the old per-axis TryMoveAxis calls).
        result.blockedX = xBlocked;
        result.blockedY = yBlocked;
        result.blockedZ = zBlocked;
        result.x = clearX;
        result.y = clearY;
        result.z = clearZ;
        // onGround is always a ground-detection question, regardless of this
        // call's own checkSubcellVertical -- always coarse (see
        // IsPointSolid()'s own comment for why).
        const FeetScope feet(result.y);
        result.onGround = IsPointSolid(world, result.x, result.y - 0.05f, result.z, tempPassable, false) ||
                          footprintSolid(result.x, result.y - 0.05f, result.z, true);
        return result;
    }

    void BlupiController::RecoverFromPenetration(const Worlds::World& world, float& x, float& y, float& z,
                                                    bool tempPassable)
    {
        // The original's box (BlupiRect) runs from 2 px above his feet to 49 px above them (pos.Y +
        // 11 to + 58 of a 60 px Blupi), so feet resting on a floor, or a hair into it (a lift's
        // interpolated top), are not caught; the downward phase tests only its top edge: it frees
        // a head caught in a ceiling. Testing the feet themselves pushed a Blupi standing a hair
        // into a floor down 50 steps a frame, through solid walls (D55, 025's key tower).
        constexpr float kBoxBottom = 2.0f / 64.0f;
        constexpr float kBoxTop = 49.0f / 64.0f;
        const auto boxSolid = [&]() {
            return IsPointSolid(world, x, y + kBoxBottom, z, tempPassable) ||
                   IsPointSolid(world, x, y + kBoxTop, z, tempPassable);
        };
        if (!boxSolid())
        {
            return;
        }
        // A 3D model can catch the head while his feet remain on a floor. The 2D
        // adjustment's downward phase then drove him through that floor (rare Jeep/palm
        // trap, owner 2026-11-08). Escape model overlap sideways in either horizontal
        // axis, preserving feet height. This leaves ordinary tile/ceiling recovery alone.
        const float gridX=x+kWorldCenterX,gridZ=z+kWorldCenterZ;
        if (g_solidBoxes && std::any_of(g_solidBoxes->begin(),g_solidBoxes->end(),[&](const SolidBox& b) {
            return b.Contains(gridX,y+kBoxBottom,gridZ) || b.Contains(gridX,y+kBoxTop,gridZ); }))
        {
            float bestDistance=std::numeric_limits<float>::infinity(),bestX=x,bestY=y,bestZ=z;
            const auto tryPosition=[&](float nx,float ny,float nz) {
                if (IsPointSolid(world,nx,ny+kBoxBottom,nz,tempPassable) ||
                    IsPointSolid(world,nx,ny+kBoxTop,nz,tempPassable)) return;
                const float d=(nx-x)*(nx-x)+(ny-y)*(ny-y)+(nz-z)*(nz-z);
                if (d<bestDistance) { bestDistance=d;bestX=nx;bestY=ny;bestZ=nz; }
            };
            float floorY=y;
            const int gx=int(std::floor(gridX+.5f)),gy=int(std::floor(y+kBoxBottom)),gz=int(std::floor(gridZ+.5f));
            if (gx>=0 && gy>=0 && gz>=0 && gx<world.blocksPerAxis() && gy<world.blocksPerAxis() && gz<world.blocksPerAxis() &&
                GalaxyEggbert::GetBlockDefinition(world.getBlock(gx,gy,gz).type()).collisionMask==0xffff)
                floorY=gy+1.f; // also rescue an already buried pose, up onto its solid floor
            constexpr float gap=1.f/1024.f;
            for (const auto& b : *g_solidBoxes)
            {
                if (!b.Contains(gridX,y+kBoxBottom,gridZ) && !b.Contains(gridX,y+kBoxTop,gridZ)) continue;
                for (float ny : {y,floorY})
                {
                    tryPosition(b.minX-kWorldCenterX-gap,ny,z);
                    tryPosition(b.maxX-kWorldCenterX+gap,ny,z);
                    tryPosition(x,ny,b.minZ-kWorldCenterZ-gap);
                    tryPosition(x,ny,b.maxZ-kWorldCenterZ+gap);
                }
            }
            x=bestX;y=bestY;z=bestZ;
            return; // an enclosed model never justifies tunnelling down through a floor
        }
        // Only the box's bottom in a floor whose top is within the step tolerance above it (riding a
        // lift up beside a ledge he presses against, its interpolated height a hair under the
        // ledge's top): he stands on that floor, as kStepLimit lets him step onto it walking. The
        // original's sideways phases shoved him off the ledge's far side instead (D56, 046).
        if (!IsPointSolid(world, x, y + kBoxTop, z, tempPassable))
        {
            const float floorTop = std::floor(y + kBoxBottom) + 1.0f;
            if (floorTop - y <= kStepLimit + kBoxBottom && !IsPointSolid(world, x, floorTop + kBoxBottom, z, tempPassable) &&
                !IsPointSolid(world, x, floorTop + kBoxTop, z, tempPassable))
            {
                y = floorTop;
                return;
            }
        }
        constexpr float kStep = 2.0f / 64.0f; // real BlupiAdjust()'s 2px step, converted at 64px/block
        constexpr int kMaxIterations = 50; // real BlupiAdjust()'s own bound, every phase
        // Real phase order: down (the box's top edge), right, left, right-again, left-again (the
        // last 2 only differ from the first 2 by which RECT vertical band they test --
        // meaningless for a point, see this function's own header comment) -- collapses to 3 real
        // distinct attempts.
        for (int i = 0; i < kMaxIterations && IsPointSolid(world, x, y + kBoxTop, z, tempPassable); ++i)
        {
            y -= kStep;
        }
        for (int i = 0; i < kMaxIterations && boxSolid(); ++i)
        {
            x += kStep;
        }
        for (int i = 0; i < kMaxIterations && boxSolid(); ++i)
        {
            x -= kStep;
        }
        // Real source silently accepts residual penetration if all 5 (here:
        // 3) phases exhaust their bound without clearing -- no success/
        // failure signal, matching the real `void` return exactly.
    }

    bool BlupiController::HasJumpHeadroom(const Worlds::World& world, bool tempPassable) const
    {
        const int blocksPerAxis = static_cast<int>(world.blocksPerAxis());
        const int gx = ClampGrid(static_cast<int>(std::lround(m_x + kWorldCenterX)), blocksPerAxis);
        const int gz = ClampGrid(static_cast<int>(std::lround(m_z + kWorldCenterZ)), blocksPerAxis);
        // "One tile above Blupi's center, probes two stacked tiles overhead"
        // -- the 2 grid cells directly above his current standing height.
        const int gy0 = static_cast<int>(std::lround(m_y)) + 1;
        for (int gy = gy0; gy < gy0 + 2; ++gy)
        {
            if (gy < 0 || gy >= blocksPerAxis)
            {
                continue; // off the top of the world -- open sky, not blocked
            }
            if (IsCrateCell(gx, gy, gz))
            {
                return false;
            }
            const auto block = world.getBlock(static_cast<std::uint16_t>(gx), static_cast<std::uint16_t>(gy),
                                              static_cast<std::uint16_t>(gz));
            if (block.isAir() || (tempPassable && block.type() == GalaxyEggbert::BlockTypes::Temp))
            {
                continue;
            }
            if (GalaxyEggbert::GetBlockDefinition(block.type()).collisionMask != 0)
            {
                return false;
            }
        }
        return true;
    }

    BlupiController::BarreCellType BlupiController::GetBarreCellType(const Worlds::World& world,
                                                                          int gx, int gy, int gz)
    {
        const int blocksPerAxis = static_cast<int>(world.blocksPerAxis());
        if (gx < 0 || gx >= blocksPerAxis || gy < 0 || gy >= blocksPerAxis || gz < 0 || gz >= blocksPerAxis)
        {
            return BarreCellType::None;
        }
        const auto icon = world.getBlock(static_cast<std::uint16_t>(gx), static_cast<std::uint16_t>(gy),
                                          static_cast<std::uint16_t>(gz))
                               .type();
        if (!GalaxyEggbert::BlockTypes::isBarre(icon))
        {
            return BarreCellType::None;
        }
        // The original's `!IsPassIcon` of the tile under the bar (Decor::GetTypeBarre,
        // Decor.cpp:7180-7183): a landing only where that tile's quarter mask is not empty. Wind,
        // water, a drip or a teleporter's pillar under a bar let him hang from it, as the original's
        // 113 hangs its bars over the wind of a fan (BD-0057; IsSolidAt's coarse "not air" read the
        // wind as a floor). A crate under it stays a floor, as in Blupi's collision.
        bool belowSolid = false;
        if (gy > 0)
        {
            const auto below = world.getBlock(static_cast<std::uint16_t>(gx), static_cast<std::uint16_t>(gy - 1),
                                              static_cast<std::uint16_t>(gz));
            belowSolid = IsCrateCell(gx, gy - 1, gz) ||
                         (!below.isAir() && GalaxyEggbert::GetBlockDefinition(below.type()).collisionMask != 0);
        }
        return belowSolid ? BarreCellType::LandingAvailable : BarreCellType::Hanging;
    }

    void BlupiController::KeepOnBarRow(const Worlds::World& world, int gx, int gy, int gz)
    {
        const auto bar = [&](int x, int z)
        {
            return GetBarreCellType(world, x, gy, z) != BarreCellType::None;
        };
        const BarRow row = ClassifyBarRow(bar(gx - 1, gz) || bar(gx + 1, gz), bar(gx, gz - 1) || bar(gx, gz + 1));
        // GetYaw()'s forward is (sin yaw, 0, -cos yaw): +X at pi/2, -X at -pi/2, +Z at pi, -Z at 0.
        constexpr float kPi = 3.14159265358979f;
        if (row == BarRow::AlongX)
        {
            m_z = static_cast<float>(gz - kWorldCenterZ);
            m_hangFacingYaw = std::sin(m_yaw) >= 0.0f ? kPi / 2.0f : -kPi / 2.0f;
        }
        else if (row == BarRow::AlongZ)
        {
            m_x = static_cast<float>(gx - kWorldCenterX);
            m_hangFacingYaw = -std::cos(m_yaw) >= 0.0f ? kPi : 0.0f;
        }
        else
        {
            m_hangFacingYaw = m_yaw;
        }
    }

    bool BlupiController::TriggerCrush() noexcept
    {
        if (m_ecrase)
        {
            return false;
        }
        m_ecrase = true;
        m_ecraseTimer = 0.0f;
        m_timeShield = kSecretPowerMax; // Decor.cpp:5572
        m_velocityY = 0.0f;
        // The squash ends every mount and state but Invert (Decor.cpp:5556-5573): a vehicle is
        // lost (no ObjectStart puts it back), the balloon, swim, surf, the bar, the secret powers.
        m_vehicleMode = VehicleMode::None;
        m_vehicleSpeed = 0.0f;
        m_balloon = false;
        m_nage = false;
        m_surf = false;
        m_suspended = false;
        m_jumpAieArmed = false;
        m_secretPower = GalaxyEggbert::Def::SecretPower::None;
        m_secretPowerTimer = 0.0f;
        return true;
    }

    bool BlupiController::TriggerBalloon() noexcept
    {
        if (m_balloon)
        {
            return false;
        }
        m_balloon = true;
        m_balloonTimer = 0.0f;
        m_timeShield = kSecretPowerMax; // Decor.cpp:5850
        m_velocityY = 0.0f;
        m_balloonHorizontalSpeed = 0.0f;
        // Real trigger (Decor.cpp:5826-5849) force-exits any vehicle mode
        // (`ByeByeHelico()` + m_blupiHelico/Over/Jeep/Tank/Skate all set
        // false) the instant Blupi is stung -- needed here so the balloon
        // branch's own horizontal-drift momentum in Step() takes over
        // immediately instead of the vehicle's own ramp system still
        // holding priority via IsInVehicle().
        m_vehicleMode = VehicleMode::None;
        m_vehicleSpeed = 0.0f;
        // The sting also ends any secret power (Decor.cpp:5845-5847: Shield, Power, Cloud, Hide).
        m_secretPower = GalaxyEggbert::Def::SecretPower::None;
        m_secretPowerTimer = 0.0f;
        return true;
    }

    void BlupiController::PopBalloon() noexcept
    {
        if (!m_balloon)
        {
            return;
        }
        m_balloon = false;
        m_balloonTimer = 0.0f;
        m_timeShield = 0; // Decor.cpp:5771: an invert running with it ends too
        m_onGround = false; // real m_blupiAir = true
    }

    bool BlupiController::TriggerShield() noexcept
    {
        if (m_secretPower == GalaxyEggbert::Def::SecretPower::Shield || m_secretPower == GalaxyEggbert::Def::SecretPower::Hide ||
            m_secretPower == GalaxyEggbert::Def::SecretPower::Power)
        {
            return false;
        }
        m_secretPower = GalaxyEggbert::Def::SecretPower::Shield;
        m_timeShield = kSecretPowerMax;
        m_secretPowerTimer = 0.0f;
        return true;
    }

    bool BlupiController::TriggerPower() noexcept
    {
        if (m_secretPower == GalaxyEggbert::Def::SecretPower::Shield)
        {
            return false;
        }
        m_secretPower = GalaxyEggbert::Def::SecretPower::Power;
        m_timeShield = kSecretPowerMax;
        m_secretPowerTimer = 0.0f;
        return true;
    }

    bool BlupiController::TriggerCloud() noexcept
    {
        if (m_secretPower != GalaxyEggbert::Def::SecretPower::None)
        {
            return false;
        }
        m_secretPower = GalaxyEggbert::Def::SecretPower::Cloud;
        m_timeShield = kSecretPowerMax;
        m_secretPowerTimer = 0.0f;
        return true;
    }

    bool BlupiController::TriggerHide() noexcept
    {
        if (m_secretPower == GalaxyEggbert::Def::SecretPower::Shield || m_secretPower == GalaxyEggbert::Def::SecretPower::Cloud)
        {
            return false;
        }
        m_secretPower = GalaxyEggbert::Def::SecretPower::Hide;
        m_timeShield = kSecretPowerMax;
        m_secretPowerTimer = 0.0f;
        return true;
    }

    bool BlupiController::TriggerInvert() noexcept
    {
        // Already inverted, another invert is taken all the same and starts it again (the
        // original's gate is only `!m_blupiHide`, Decor.cpp:6040; BD-0025).
        if (m_secretPower == GalaxyEggbert::Def::SecretPower::Hide)
        {
            return false;
        }
        m_invert = true;
        m_timeShield = kInvertMax; // Decor.cpp:6044: a power running with it starts again too
        m_invertTimer = 0.0f;
        return true;
    }

    bool BlupiController::TriggerMount(VehicleMode mode, bool inNage, bool inSurf) noexcept
    {
        // Real gate also excludes Balloon/Ecrase (Decor.cpp:5649/5669/5687: !m_blupiBalloon &&
        // !m_blupiEcrase), found missing here 2026-07-16 -- this method's own header comment
        // claimed "Ecrase already blocks separately via its own state elsewhere", which was never
        // actually true (no other check anywhere blocks mounting while squashed/ballooned).
        if (IsInVehicle() || inNage || inSurf || m_suspended || m_balloon || m_ecrase)
        {
            return false;
        }
        m_vehicleMode = mode;
        m_vehicleSpeed = 0.0f;
        if (m_secretPower == GalaxyEggbert::Def::SecretPower::Cloud || m_secretPower == GalaxyEggbert::Def::SecretPower::Hide)
        {
            m_secretPower = GalaxyEggbert::Def::SecretPower::None;
            m_secretPowerTimer = 0.0f;
        }
        return true;
    }

    void BlupiController::TriggerDismount() noexcept
    {
        if (!IsInVehicle())
        {
            return;
        }
        m_vehicleMode = VehicleMode::None;
        m_vehicleSpeed = 0.0f;
    }

    void BlupiController::CheatVehicle(VehicleMode mode, const Worlds::World* world) noexcept
    {
        // A vehicle replaces Ghost; otherwise GhostStep wins over the new vehicle
        // and only the chase camera reacts while helicopter controls do nothing.
        if (world) DisableGhost(*world);
        else m_ghost = false;
        m_vehicleMode = mode;
        m_vehicleSpeed = 0.0f;
        m_nage = false;
        m_surf = false;
        m_suspended = false;
        if ((mode == VehicleMode::Jeep || mode == VehicleMode::Tank) &&
            (m_secretPower == GalaxyEggbert::Def::SecretPower::Cloud ||
             m_secretPower == GalaxyEggbert::Def::SecretPower::Hide))
        {
            m_secretPower = GalaxyEggbert::Def::SecretPower::None;
            m_secretPowerTimer = 0.0f;
        }
    }

    void BlupiController::CheatShield() noexcept
    {
        m_secretPower = GalaxyEggbert::Def::SecretPower::Shield;
        m_timeShield = kSecretPowerMax;
        m_secretPowerTimer = 0.0f;
    }

    void BlupiController::CheatClearForAction() noexcept
    {
        m_vehicleMode = VehicleMode::None;
        m_vehicleSpeed = 0.0f;
        m_secretPower = GalaxyEggbert::Def::SecretPower::None;
        m_secretPowerTimer = 0.0f;
        m_jumpAieArmed = false;
    }

    bool BlupiController::ToggleGhost(const Worlds::World& world) noexcept
    {
        if (!m_ghost)
        {
            m_ghost = true;
            m_nage = m_surf = false; // Decor.cpp:2054-2055
            m_inWind = false;
            m_vehicleMode = VehicleMode::None;
            m_vehicleSpeed = 0.0f;
            m_suspended = false;
            m_velocityY = 0.0f;
            return m_ghost;
        }

        // Toggle-off gate: real `!DecorDetect(BlupiRect(m_blupiPos))`
        // (Decor.cpp:2065) -- silently rejected if the current position
        // is inside solid geometry, rather than stranding Blupi mid-wall.
        const int blocksPerAxis = static_cast<int>(world.blocksPerAxis());
        const int gx = ClampGrid(static_cast<int>(std::lround(m_x + kWorldCenterX)), blocksPerAxis);
        const int gy = ClampGrid(static_cast<int>(std::lround(m_y)), blocksPerAxis);
        const int gz = ClampGrid(static_cast<int>(std::lround(m_z + kWorldCenterZ)), blocksPerAxis);
        if (!IsSolidAt(world, gx, gy, gz))
        {
            m_ghost = false;
        }
        return m_ghost;
    }

    void BlupiController::DisableGhost(const Worlds::World& world) noexcept
    {
        if (!m_ghost) return;
        // Fairplay must end Ghost even inside a wall. Return to the last valid
        // position in that case, rather than leaving a collidable body in masonry.
        if (!IsClearAt(world,m_x,m_y,m_z,false))
            SetPosition(GetValidX(),GetValidY(),GetValidZ());
        m_ghost = false;
        m_velocityY = 0;
        SettleOnGround(world);
    }

    void BlupiController::DisablePersistentCheats(const Worlds::World& world) noexcept
    {
        m_cheatSuperBlupi = false;
        DisableGhost(world);
    }

    bool BlupiController::TriggerSpringBounce(bool jumpHeld) noexcept
    {
        if (!m_onGround)
        {
            return false;
        }
        // Decor.cpp:2900-2907: -25 / -19 with Jump held, -16 / -10 without, the Power's first.
        const bool powered = m_secretPower == GalaxyEggbert::Def::SecretPower::Power;
        m_velocityY = jumpHeld ? (powered ? kSpringBounceHeldPowered : kSpringBounceHeld)
                               : (powered ? kSpringBounceNotHeldPowered : kSpringBounceNotHeld);
        m_onGround = false;
        return true;
    }

    bool BlupiController::TriggerTeleport(std::uint16_t icon) noexcept
    {
        // Real gate also excludes every vehicle mount (Decor.cpp:5593-5594:
        // !m_blupiHelico/Over/Jeep/Tank/Skate) -- this class's own comment
        // above once said "vehicles aren't modeled, so those clauses don't
        // apply", which stopped being true once VehicleMode was added; fixed
        // 2026-07-16 alongside the same gap in the Sucette/Drink/Charge
        // pickup gates (GalaxyEggbertGame.cpp).
        if (m_teleporting || !m_onGround || m_balloon || m_ecrase || m_vehicleMode != VehicleMode::None)
        {
            return false;
        }
        m_teleporting = true;
        m_teleportTimer = kTeleportDuration;
        m_teleportIcon = icon;
        m_velocityY = 0.0f;
        return true;
    }

    bool BlupiController::TriggerBye() noexcept
    {
        if (m_bye || m_teleporting || m_deathLocked || m_deathLossVoyageActive || m_pickupFrozen ||
            m_balloon || m_ecrase)
        {
            return false;
        }
        m_bye = true;
        m_byeTimer = kByeDuration;
        m_velocityY = 0.0f;
        return true;
    }

    bool BlupiController::TriggerOneShotAnim(AnimState state, float durationSeconds) noexcept
    {
        if (m_oneShotAnimActive || m_bye || m_teleporting || m_deathLocked || m_deathLossVoyageActive ||
            m_pickupFrozen || m_balloon || m_ecrase)
        {
            return false;
        }
        m_oneShotAnimActive = true;
        m_oneShotAnimTimer = durationSeconds;
        m_oneShotAnimState = state;
        m_velocityY = 0.0f;
        return true;
    }

    bool BlupiController::BothFeetOnGround(const Worlds::World& world, bool tempPassable) const
    {
        // The crates count as ground, as the original's DecorDetect does (it tests them too).
        const CrateCellsScope crateCells(m_crateCells, m_solidBoxes, m_terrainAnimationPhase);
        constexpr float kFootOffset = 11.0f / 64.0f;
        const float fx = std::sin(m_yaw) * kFootOffset;
        const float fz = -std::cos(m_yaw) * kFootOffset;
        const FeetScope feet(m_y);
        return m_onGround && IsPointSolid(world, m_x + fx, m_y - 0.05f, m_z + fz, tempPassable, false) &&
               IsPointSolid(world, m_x - fx, m_y - 0.05f, m_z - fz, tempPassable, false);
    }

    bool BlupiController::TriggerMockery(AnimState variant) noexcept
    {
        // Real gate is implicitly satisfied by the caller only calling this
        // while GetAnimState()==Stop (every vehicle/swim/surf/hide/ecrase/
        // balloon mode already has its OWN AnimState taking precedence over
        // Stop in UpdateAnim(), so a real Stop reading already means "none
        // of those modes are active" -- no extra checks needed here beyond
        // the freezes/already-mocking/cooldown guards below).
        if (m_mockeryActive || !IsMockeryCooldownElapsed() || m_bye || m_oneShotAnimActive || m_teleporting ||
            m_deathLocked || m_deathLossVoyageActive || m_pickupFrozen)
        {
            return false;
        }
        m_mockeryActive = true;
        m_mockeryVariant = variant;
        m_mockeryElapsed = 0.0f;
        m_mockeryStarted = true;
        switch (variant)
        {
            case AnimState::Mockery:  m_mockeryTimer = kMockeryDuration;  break;
            case AnimState::Mockeryi: m_mockeryTimer = kMockeryiDuration; break;
            case AnimState::Mockeryp:
            default:                  m_mockeryTimer = kMockerypDuration; break;
        }
        return true;
    }

    bool BlupiController::TriggerDeathLock(DeathCause cause, bool shouldRespawn) noexcept
    {
        if (m_deathLocked || m_deathLossVoyageActive)
        {
            return false;
        }
        // Real Decor.cpp:6374-6392 duration table (Config::ScaleTime(N), N in real ticks at this
        // build's 20Hz reference rate -- /20.0f to seconds, same conversion used throughout this
        // session).
        constexpr float kDeathLockTicks[] = {
            70.0f, // Clear1
            100.0f, // Clear2
            70.0f, // Clear3
            110.0f, // Clear4
            100.0f, // Glu
            90.0f, // Drown
        };
        // Real BlupiDead() unconditionally overwrites whatever action was active (Decor.cpp:
        // 6547-6614) -- a death always cancels a pending pickup freeze outright, the same
        // "always wins" precedence Step() already gives the death lock over pickup-freeze below.
        m_pickupFrozen = false;
        m_pickupFreezeTimer = 0.0f;
        m_pickupFreezeResolvedPending = false;
        // Real BlupiDead() (Decor.cpp:6547-6614) ALSO unconditionally clears vehicle mount/
        // Balloon/Ecrase/every secret power/Invert/Nage/Surf/Suspend/Ghost (found 2026-07-16 while
        // researching the large-creature ObjectType54 contact, which has its own manual
        // equivalent of this same reset because it bypasses BlupiDead() -- see
        // InteractionSystem.cpp's own comment). This engine's death-lock previously left every
        // one of these completely untouched across death/respawn -- a real, significant gap, not
        // just the narrow single-mechanic gates fixed earlier this session. Unlike voluntary/
        // spring-forced dismount, real BlupiDead() does NOT redeposit the vehicle pickup back into
        // the world (no such ObjectStart call in it) -- dying with one mounted just loses it, so
        // this class does nothing world-facing here, matching that (this class has no world
        // access regardless).
        m_vehicleMode = VehicleMode::None;
        m_vehicleSpeed = 0.0f;
        m_balloon = false;
        m_ecrase = false;
        m_secretPower = GalaxyEggbert::Def::SecretPower::None;
        m_secretPowerTimer = 0.0f;
        m_invert = false;
        m_invertTimer = 0.0f;
        m_timeShield = 0;
        m_nage = false;
        m_surf = false;
        m_waterExitJump = false;
        m_reactionTimer = 0.0f;
        m_oufArmed = AnimState::Stop;
        m_jumpAieArmed = false;
        m_suspended = false;
        m_ghost = false;
        m_deathLocked = true;
        m_deathLockTimer = kDeathLockTicks[static_cast<std::size_t>(cause)] / 20.0f;
        m_deathLockShouldRespawn = shouldRespawn;
        m_deathCause = cause;
        m_velocityY = 0.0f;
        return true;
    }

    bool BlupiController::TriggerPickupFreeze(PickupFreezeKind kind) noexcept
    {
        if (m_pickupFrozen || m_deathLocked || m_deathLossVoyageActive)
        {
            return false;
        }
        // Real Decor.cpp:6025-6087's own 3 independent durations (Config::ScaleTime(N)) -- /20.0f
        // to seconds, same conversion used throughout this session.
        constexpr float kPickupFreezeTicks[] = {
            32.0f, // Sucette
            36.0f, // Drink
            64.0f, // Charge
        };
        m_pickupFrozen = true;
        m_pickupFreezeTimer = kPickupFreezeTicks[static_cast<std::size_t>(kind)] / 20.0f;
        m_pickupFreezeKind = kind;
        m_velocityY = 0.0f;
        return true;
    }

    bool BlupiController::ConsumePickupFreezeResolved(PickupFreezeKind& outKind) noexcept
    {
        if (!m_pickupFreezeResolvedPending)
        {
            return false;
        }
        m_pickupFreezeResolvedPending = false;
        outKind = m_pickupFreezeKind;
        return true;
    }

    bool BlupiController::ConsumeDeathLockResolved(bool& outShouldRespawn) noexcept
    {
        if (!m_deathLockResolvedPending)
        {
            return false;
        }
        m_deathLockResolvedPending = false;
        outShouldRespawn = m_deathLockShouldRespawn;
        return true;
    }

    void BlupiController::UpdateSafePosition(bool externallySafe) noexcept
    {
        if (!(m_onGround && !m_balloon && !m_ecrase && externallySafe))
        {
            return;
        }
        // Real order (Decor.cpp:6474-6477): m_blupiValidPos is set to the
        // FIFO's oldest entry BEFORE the current position is pushed, not
        // after -- this is what gives the "don't respawn exactly where
        // you died" buffer, since the just-computed valid position always
        // lags at least one FIFO slot behind wherever Blupi currently is.
        if (m_safeFifoCount > 0)
        {
            m_validX = m_safeFifo[0][0];
            m_validY = m_safeFifo[0][1];
            m_validZ = m_safeFifo[0][2];
        }
        const bool isDuplicate = m_safeFifoCount > 0 &&
                                  m_safeFifo[m_safeFifoCount - 1][0] == m_x &&
                                  m_safeFifo[m_safeFifoCount - 1][1] == m_y &&
                                  m_safeFifo[m_safeFifoCount - 1][2] == m_z;
        if (isDuplicate)
        {
            return;
        }
        if (m_safeFifoCount < kSafeFifoCapacity)
        {
            m_safeFifo[static_cast<std::size_t>(m_safeFifoCount)] = {m_x, m_y, m_z};
            ++m_safeFifoCount;
        }
        else
        {
            for (int i = 0; i < kSafeFifoCapacity - 1; ++i)
            {
                m_safeFifo[static_cast<std::size_t>(i)] = m_safeFifo[static_cast<std::size_t>(i) + 1];
            }
            m_safeFifo[kSafeFifoCapacity - 1] = {m_x, m_y, m_z};
        }
    }

    bool BlupiController::IsTouchingSawBlade(const Worlds::World& world, float previousFeetY) const noexcept
    {
        // Only the upper half of the recovered disk is visible, its flat cut at
        // the cell bottom. The hidden lower half never participates in contact.
        constexpr float footRadius=11.f/64.f, radius=.466f, thickness=.20f;
        const float x=m_x+kWorldCenterX,z=m_z+kWorldCenterZ;
        const int n=world.blocksPerAxis();
        for (int gx=std::max(0,int(std::floor(x-.7f))); gx<=std::min(n-1,int(std::ceil(x+.7f))); ++gx)
            for (int gz=std::max(0,int(std::floor(z-.7f))); gz<=std::min(n-1,int(std::ceil(z+.7f))); ++gz)
                for (int gy=std::max(0,int(std::floor(std::min(previousFeetY,m_y)))-1);
                     gy<=std::min(n-1,int(std::floor(std::max(previousFeetY,m_y)+kHeadHeight))); ++gy)
                {
                    if (GetBlockDefinition(world.getBlock(gx,gy,gz).type()).hazard != BlockHazardKind::Saw) continue;
                    const bool turned = IsPlateRotated(world,gx,gy,gz) !=
                        (ObjectQuarterTurns(world,gx,gy,gz)%2 != 0);
                    const float along=std::max(0.f,std::fabs(turned ? z-gz : x-gx)-footRadius);
                    const float across=std::fabs(turned ? x-gx : z-gz);
                    if (along>radius || across>thickness+footRadius) continue;
                    const float halfHeight=std::sqrt(radius*radius-along*along);
                    const float bladeBottom=static_cast<float>(gy), bladeTop=gy+halfHeight;
                    if (m_y<=bladeTop && std::max(m_y,previousFeetY)+kHeadHeight>bladeBottom+.0001f)
                        return true;
                }
        return false;
    }

    bool BlupiController::IsTouchingLava(const Worlds::World& world) const noexcept
    {
        // The body footprint, including its edge when stepping off a bank. A high jump or
        // helicopter above the same X/Z cell has no contact. Five millimetres is the movement
        // solver's maximum last-clear gap; it does not extend the hazard to the voxel's top.
        constexpr float radius = 11.0f / 64.0f;
        for (const auto& foot : {std::array<float,2>{0,0}, {radius,0}, {-radius,0}, {0,radius}, {0,-radius}})
        {
            const float x = m_x + kWorldCenterX + foot[0], z = m_z + kWorldCenterZ + foot[1];
            const int gx = static_cast<int>(std::floor(x + .5f)), gz = static_cast<int>(std::floor(z + .5f));
            if (gx < 0 || gz < 0 || gx >= world.blocksPerAxis() || gz >= world.blocksPerAxis()) continue;
            for (int gy = std::max(0, static_cast<int>(std::floor(m_y)) - 1);
                 gy <= static_cast<int>(std::floor(m_y + kHeadHeight)) && gy < world.blocksPerAxis(); ++gy)
            {
                const auto type = world.getBlock(gx, gy, gz).type();
                if (GalaxyEggbert::GetBlockDefinition(type).animation.baseIcon != GalaxyEggbert::BlockTypes::Lava) continue;
                const int frame = GalaxyEggbert::ResolveBlockAnimationIconAt(type, m_terrainAnimationPhase,
                    gx, gy, gz) - GalaxyEggbert::BlockTypes::Lava;
                if (m_y + kHeadHeight >= gy && m_y <= gy + LavaSurfaceHeight(frame, x-gx+.5f, z-gz+.5f) + .0051f)
                    return true;
            }
        }
        return false;
    }

    std::uint16_t BlupiController::GetGroundBlockType(const Worlds::World& world) const noexcept
    {
        if (!m_onGround)
        {
            return GalaxyEggbert::BlockTypes::Air;
        }
        const int blocksPerAxis = static_cast<int>(world.blocksPerAxis());
        const int gx = ClampGrid(static_cast<int>(std::lround(m_x + kWorldCenterX)), blocksPerAxis);
        const int gz = ClampGrid(static_cast<int>(std::lround(m_z + kWorldCenterZ)), blocksPerAxis);
        const int footY = static_cast<int>(std::floor(m_y - .05f));
        if (footY >= 0 && footY < blocksPerAxis)
        {
            const auto type = world.getBlock(gx, footY, gz).type();
            if (GalaxyEggbert::GetBlockDefinition(type).animation.baseIcon == GalaxyEggbert::BlockTypes::Lava)
                return type;
        }
        const int gy = static_cast<int>(std::lround(m_y)) - 1;
        if (gy < 0 || gy >= blocksPerAxis)
        {
            return GalaxyEggbert::BlockTypes::Air;
        }
        return world.getBlock(static_cast<std::uint16_t>(gx), static_cast<std::uint16_t>(gy),
                               static_cast<std::uint16_t>(gz))
            .type();
    }

    std::uint16_t BlupiController::GetBlockTypeAbove(const Worlds::World& world) const noexcept
    {
        const int blocksPerAxis = static_cast<int>(world.blocksPerAxis());
        const int gx = ClampGrid(static_cast<int>(std::lround(m_x + kWorldCenterX)), blocksPerAxis);
        const int gz = ClampGrid(static_cast<int>(std::lround(m_z + kWorldCenterZ)), blocksPerAxis);
        const int gy = static_cast<int>(std::lround(m_y)) + 1;
        if (gy < 0 || gy >= blocksPerAxis)
        {
            return GalaxyEggbert::BlockTypes::Air;
        }
        return world.getBlock(static_cast<std::uint16_t>(gx), static_cast<std::uint16_t>(gy),
                               static_cast<std::uint16_t>(gz))
            .type();
    }

    std::uint16_t BlupiController::GetBlockTypeAt(const Worlds::World& world) const noexcept
    {
        const int blocksPerAxis = static_cast<int>(world.blocksPerAxis());
        const int gx = ClampGrid(static_cast<int>(std::lround(m_x + kWorldCenterX)), blocksPerAxis);
        const int gz = ClampGrid(static_cast<int>(std::lround(m_z + kWorldCenterZ)), blocksPerAxis);
        const int gy = static_cast<int>(std::lround(m_y));
        if (gy < 0 || gy >= blocksPerAxis)
        {
            return GalaxyEggbert::BlockTypes::Air;
        }
        return world.getBlock(static_cast<std::uint16_t>(gx), static_cast<std::uint16_t>(gy),
                               static_cast<std::uint16_t>(gz))
            .type();
    }

    float BlupiController::FindColumnGroundY(const Worlds::World& world, float x, float z, float referenceY,
                                                bool tempPassable)
    {
        const int blocksPerAxis = static_cast<int>(world.blocksPerAxis());
        const float startY = std::min(static_cast<float>(blocksPerAxis - 1), std::floor(referenceY) + 1.0f);
        for (float y = startY; y >= 0.0f; y -= 1.0f)
        {
            if (IsPointSolid(world, x, y, z, tempPassable, /*checkSubcell=*/false))
            {
                return y + 1.0f;
            }
        }
        return -1.0f;
    }

    void BlupiController::Step(const Worlds::World& world, float turnInput, float moveInput,
                                  bool jumpPressed, bool crouchHeld, bool lookUpHeld, float dt,
                                  bool tempPassable, bool inSurfWater, bool inDeepWater, bool pushingCrate,
                                  bool holdingCrate)
    {
        const CrateCellsScope crateCells(m_crateCells, m_solidBoxes, m_terrainAnimationPhase);
        const FlightBarrierScope flightBarrier(m_vehicleMode == VehicleMode::Helicopter ||
                                               m_vehicleMode == VehicleMode::Overcraft);
        m_moveInput = moveInput;
        m_jumpedOutOfWater = false;
        m_mockeryStarted = false;
        // On foot a step cancels the crouch, as in the original (OR-0041, owner 2026-11-05): its Down
        // never moves him (Decor.cpp's march and its displacement both exclude Down) and its pad
        // gives one direction at a time, so going on means standing up and walking. Swimming, on a
        // bar and in the vehicles the key means something else (dive, drop) and stays.
        // (Down with a direction away from a crate he holds is the original's pull, Pop: kept.)
        if (crouchHeld && std::fabs(moveInput) > 0.001f && !holdingCrate && !pushingCrate && !m_ghost &&
            !IsInVehicle() && !m_nage && !m_surf && !m_suspended && !inSurfWater && !inDeepWater)
        {
            crouchHeld = false;
        }
        // Ghost mode (plan.md BLUPI-111) -- real absolute top priority:
        // `Decor::BlupiStep()`'s very first statement is `if (m_blupiGhost)
        // { BlupiGhostStep(); return; }`, before even teleporting. Real
        // `BlupiGhostStep()` (`Decor.cpp:2639-2705`) moves directly along
        // both real screen axes at 4x the normal per-frame speed, no
        // gravity, no collision, world-bounds clamp only -- see
        // kGhostSpeed's own comment for how the real X/Y-axis free flight
        // is adapted to this engine's tank-control scheme (forward/back
        // along facing + turn for horizontal, reusing jumpPressed/
        // crouchHeld for vertical since this engine has no other
        // real-mapped use for them once every other Step() branch below
        // is skipped).
        if (m_ghost)
        {
            if (turnInput != 0.0f)
            {
                m_yaw += turnInput * kTurnSpeed * dt;
            }
            m_x += std::sin(m_yaw) * kGhostSpeed * moveInput * dt;
            m_z += -std::cos(m_yaw) * kGhostSpeed * moveInput * dt;
            if (jumpPressed)
            {
                m_y += kGhostSpeed * dt;
            }
            if (crouchHeld)
            {
                m_y -= kGhostSpeed * dt;
            }

            const int blocksPerAxis = static_cast<int>(world.blocksPerAxis());
            m_x = std::clamp(m_x, static_cast<float>(-kWorldCenterX),
                              static_cast<float>(blocksPerAxis - 1 - kWorldCenterX));
            m_z = std::clamp(m_z, static_cast<float>(-kWorldCenterZ),
                              static_cast<float>(blocksPerAxis - 1 - kWorldCenterZ));
            m_y = std::clamp(m_y, 0.0f, static_cast<float>(blocksPerAxis));

            m_velocityY = 0.0f;
            m_onGround = false;

            // Decor.cpp:2659-2689: either translation axis marches; vertical flight keeps facing.
            const bool moving = moveInput != 0.0f || jumpPressed != crouchHeld;
            UpdateAnim(moving, false, false, dt);
            return;
        }

        // Real Decor::BlupiAdjust() equivalent (INFRA-005, plan.md §7) --
        // penetration recovery, unconditional for every mode except ghost
        // (already returned above), same as real source. See
        // RecoverFromPenetration()'s own comment for the full algorithm.
        RecoverFromPenetration(world, m_x, m_y, m_z, tempPassable);

        // Water Surf/Nage status (plan.md E3D-MIG-148) -- set directly from
        // the caller's own per-frame terrain determination, same split as
        // tempPassable. The gauge only ticks while genuinely Nage, and
        // resets to full the instant Nage ends (matches the real "gauge
        // hidden" behavior on resurfacing/leaving the water).
        // Coming onto the surface from dry ground or the air ends the Cloud (Decor.cpp:5287-5307,
        // `!m_blupiNage && !m_blupiSurf && IsSurfWater`; BD-0040). Diving in deeper at once, past
        // the surface band, keeps it there too.
        if (inSurfWater && !m_surf && !m_nage && m_secretPower == GalaxyEggbert::Def::SecretPower::Cloud)
        {
            m_secretPower = GalaxyEggbert::Def::SecretPower::None;
        }
        m_surf = inSurfWater;
        m_nage = inDeepWater;
        m_justDrowned = false;
        if (!m_nage)
        {
            m_waterGaugeLevel = kWaterGaugeMax;
            m_waterGaugeTimer = 0.0f;
        }
        else
        {
            // Real gate (Decor.cpp:4615-4620, found 2026-07-16): Shield/Hide grant immunity to the
            // gauge depleting AT ALL while submerged (`!m_blupiShield && !m_blupiHide` around the
            // decrement itself) -- this engine previously decremented unconditionally, a
            // previously-documented "not modeled" gap, now closed.
            const bool wasAboveZero = m_waterGaugeLevel > 0;
            // And the megablupi cheat (`!m_bSuperBlupi`, the same condition; the owner 2026-11-10: the
            // gauge went down under water with megablupi on).
            const bool shieldOrHideImmune =
                m_secretPower == GalaxyEggbert::Def::SecretPower::Shield || m_secretPower == GalaxyEggbert::Def::SecretPower::Hide ||
                m_cheatSuperBlupi;
            m_waterGaugeTimer += dt;
            while (m_waterGaugeTimer >= kWaterGaugeTickSeconds && m_waterGaugeLevel > 0)
            {
                m_waterGaugeTimer -= kWaterGaugeTickSeconds;
                if (!shieldOrHideImmune)
                {
                    --m_waterGaugeLevel;
                }
            }
            m_justDrowned = wasAboveZero && m_waterGaugeLevel <= 0;
        }

        // Death-lock + life-loss Voyage (see TriggerDeathLock()'s own comment) -- real
        // `BlupiDead()` sets `m_blupiFocus=false` immediately (Decor.cpp:6547-6614), the same
        // mechanism Teleporte uses, so this takes the same top-priority early-return shape,
        // checked BEFORE teleporting since a death always overrides any other frozen state. Two
        // chained timers: the lock itself, then (once it elapses) the life-loss-Voyage window --
        // ConsumeDeathLockResolved() lets the caller know exactly once when to apply the real
        // `m_blupiRestart`-gated respawn, call LoseLife(), and start the icon-48 Voyage.
        if (m_deathLocked)
        {
            m_deathLockTimer -= dt;
            if (m_deathLockTimer <= 0.0f)
            {
                m_deathLocked = false;
                m_deathLockTimer = 0.0f;
                m_deathLossVoyageActive = true;
                m_deathLossVoyageTimer = kLifeLossVoyageDuration;
                m_deathLockResolvedPending = true;
            }
            UpdateAnim(false, false, false, dt);
            return;
        }
        if (m_deathLossVoyageActive)
        {
            m_deathLossVoyageTimer -= dt;
            if (m_deathLossVoyageTimer <= 0.0f)
            {
                m_deathLossVoyageActive = false;
                m_deathLossVoyageTimer = 0.0f;
            }
            UpdateAnim(false, false, false, dt);
            return;
        }

        // Real "Bye" farewell freeze (see TriggerBye()'s own comment) -- same freeze shape as
        // Teleporte, checked after death (a death always takes precedence over a pending Bye,
        // same reasoning as every other freeze here) but before pickup-freeze/teleport (mutually
        // exclusive in practice -- TriggerBye()'s own guard already refuses to fire over either).
        if (m_bye)
        {
            m_byeTimer -= dt;
            if (m_byeTimer <= 0.0f)
            {
                m_bye = false;
                m_byeTimer = 0.0f;
            }
            UpdateAnim(false, false, false, dt);
            return;
        }

        // Real one-shot action-animation freeze (Switch/TakeDynamite/PutDynamite, see
        // TriggerOneShotAnim()'s own comment) -- same freeze shape as Bye just above.
        if (m_oneShotAnimActive)
        {
            m_oneShotAnimTimer -= dt;
            if (m_oneShotAnimTimer <= 0.0f)
            {
                m_oneShotAnimActive = false;
                m_oneShotAnimTimer = 0.0f;
            }
            UpdateAnim(false, false, false, dt);
            return;
        }

        // Real Sucette/Drink/Charge 2-stage pickup delay (see TriggerPickupFreeze()'s own
        // comment) -- same freeze shape as the death lock/Teleporte, checked after both (a death
        // always cancels a pending pickup freeze, per TriggerDeathLock()'s own comment) but before
        // teleporting (mutually exclusive in practice -- real BlupiFocus-gated pickups can't be
        // touched mid-teleport anyway).
        if (m_pickupFrozen)
        {
            m_pickupFreezeTimer -= dt;
            if (m_pickupFreezeTimer <= 0.0f)
            {
                m_pickupFrozen = false;
                m_pickupFreezeTimer = 0.0f;
                m_pickupFreezeResolvedPending = true;
            }
            UpdateAnim(false, false, false, dt);
            return;
        }

        // Teleport transit (plan.md E3D-MIG-147): real GalaxyEggbert::Def::BlupiAction::
        // Teleporte zeroes velocity once at trigger and drops m_blupiFocus,
        // which gates essentially every other per-frame input/gravity
        // block in the real source -- since he's grounded (not
        // m_blupiAir) when a teleport starts and nothing sets m_blupiAir
        // during it, he stays fully motionless for the whole transit. This
        // early-return reproduces that exactly: no turning, movement,
        // jumping, or gravity while teleporting, just the countdown.
        if (m_teleporting)
        {
            m_teleportTimer -= dt;
            if (m_teleportTimer <= 0.0f)
            {
                m_teleporting = false;
                m_teleportTimer = 0.0f;
            }
            // The Teleporting anim state (plan.md E3D-MIG-064) still needs
            // to advance during the freeze -- moving/crouchHeld/lookUpHeld
            // don't matter here since m_teleporting takes top precedence in
            // UpdateAnim()'s own cascade regardless of their values.
            UpdateAnim(false, false, false, dt);
            return;
        }

        // Suspended/hanging bar-and-rope mode (plan.md TILE-045, see
        // kSuspendMoveSpeed's own comment for the full real-behavior
        // citation). Grace timer ticks down regardless of state (real
        // m_blupiNoBarre decrements every tick unconditionally).
        if (m_suspendGraceTimer > 0.0f)
        {
            m_suspendGraceTimer = std::max(0.0f, m_suspendGraceTimer - dt);
        }

        // Grab trigger: automatic (no button), matches the real gate
        // exactly -- blocked while already suspended, in ANY vehicle,
        // ballooned, crushed, or genuinely in water (Nage/Surf), and during
        // the post-release grace window.
        if (!m_suspended && m_suspendGraceTimer <= 0.0f && !IsInVehicle() && !m_balloon && !m_ecrase &&
            !m_nage && !m_surf)
        {
            const int blocksPerAxis = static_cast<int>(world.blocksPerAxis());
            const int gx = ClampGrid(static_cast<int>(std::lround(m_x + kWorldCenterX)), blocksPerAxis);
            const int gz = ClampGrid(static_cast<int>(std::lround(m_z + kWorldCenterZ)), blocksPerAxis);
            const int gy = ClampGrid(static_cast<int>(std::lround(m_y)), blocksPerAxis);
            if (GetBarreCellType(world, gx, gy, gz) == BarreCellType::Hanging)
            {
                // m_y stays exactly at the bar's own grid row while hanging
                // (not the usual "+1 standing height" convention) -- this
                // state bypasses normal ground physics entirely, so the
                // only requirement is internal self-consistency with the
                // round(m_y) reads used throughout the hang below.
                m_suspended = true;
                m_y = static_cast<float>(gy);
                m_velocityY = 0.0f;
                m_onGround = false;
                m_suspendDropHoldTimer = 0.0f;
                m_barJumpTicks = -1.0f;
                m_barGrabbed = true;
                // Onto the row's centre line, turned along it: the original's grab snaps him onto
                // the bar's height only (BLUPISUSPEND); in 3D the row's line takes its place, his
                // hands on its two pipes (BarRows.hpp).
                KeepOnBarRow(world, gx, gy, gz);
                m_yaw = m_hangFacingYaw;
            }
        }

        if (m_suspended)
        {
            // Real Turn animation while suspended has its own timing (this
            // engine has no visible model to show it, so plain yaw update
            // suffices, same simplification as everywhere else in Step()).
            if (turnInput != 0.0f)
            {
                m_yaw += turnInput * kTurnSpeed * dt;
            }

            // Real "speedX*5, no ramp" -- reuses the same instant
            // target-speed shape this engine's normal walk already uses
            // (see kSuspendMoveSpeed's own comment).
            // Along the bar's row only, as the original moves him along its bar (BarRows.hpp): the
            // way he faces on it (m_hangFacingYaw), in a field the way he faces.
            const bool moving = std::fabs(moveInput) > 0.001f;
            const int blocksPerAxis = static_cast<int>(world.blocksPerAxis());
            const auto cellOf = [&](float v, int centre)
            {
                return ClampGrid(static_cast<int>(std::lround(v + static_cast<float>(centre))), blocksPerAxis);
            };
            const int gy = ClampGrid(static_cast<int>(std::lround(m_y)), blocksPerAxis);
            KeepOnBarRow(world, cellOf(m_x, kWorldCenterX), gy, cellOf(m_z, kWorldCenterZ));
            if (moving)
            {
                m_x += std::sin(m_hangFacingYaw) * kSuspendMoveSpeed * moveInput * dt;
                m_z += -std::cos(m_hangFacingYaw) * kSuspendMoveSpeed * moveInput * dt;
            }

            const int gx = cellOf(m_x, kWorldCenterX);
            const int gz = cellOf(m_z, kWorldCenterZ);
            const BarreCellType cellHere = GetBarreCellType(world, gx, gy, gz);
            if (cellHere != BarreCellType::None)
            {
                KeepOnBarRow(world, gx, gy, gz);
            }

            // Jumping off (Decor.cpp:4769-4789): Jump or Up held starts JumpSuspend's wind-up; after
            // its 10 ticks he lets go upward; released earlier, he hangs on.
            const bool jumpHeld = jumpPressed || lookUpHeld;
            if (jumpHeld)
            {
                m_barJumpTicks = std::max(m_barJumpTicks, 0.0f) + dt * 20.0f;
            }
            else
            {
                m_barJumpTicks = -1.0f;
            }
            if (jumpHeld && m_barJumpTicks >= kSuspendJumpWindUpTicks)
            {
                m_suspended = false;
                m_onGround = false;
                m_velocityY = kSuspendReleaseSpeed;
                m_suspendGraceTimer = kSuspendNoRegrabSeconds;
                m_barJumpedOff = true;
                m_barJumpTicks = -1.0f;
            }
            // Real: holding Down for >5 ticks, or walking off the bar
            // entirely (no bar tile at the new position), drops Blupi into
            // free-fall.
            else if (crouchHeld)
            {
                m_suspendDropHoldTimer += dt;
                if (m_suspendDropHoldTimer > kSuspendDropHoldSeconds || cellHere == BarreCellType::None)
                {
                    m_suspended = false;
                    m_onGround = false;
                    m_velocityY = 0.0f;
                    m_suspendGraceTimer = kSuspendNoRegrabSeconds;
                    ArmOuf(AnimState::Ouf5); // Decor.cpp:4758-4767
                }
            }
            else if (cellHere == BarreCellType::None)
            {
                m_suspended = false;
                m_onGround = false;
                m_velocityY = 0.0f;
                m_suspendGraceTimer = kSuspendNoRegrabSeconds;
                m_suspendDropHoldTimer = 0.0f;
                ArmOuf(AnimState::Ouf5); // Decor.cpp:4758-4767
            }
            else
            {
                m_suspendDropHoldTimer = 0.0f;
                // Real: reaching a cell where the landing below is clear
                // ends the hang gracefully, stepping down onto solid
                // ground instead of free-falling.
                if (cellHere == BarreCellType::LandingAvailable)
                {
                    m_suspended = false;
                    m_onGround = true;
                    m_y = static_cast<float>(gy);
                    m_velocityY = 0.0f;
                }
            }

            UpdateAnim(moving, false, false, dt);
            return;
        }

        // Tank controls: turning changes yaw directly; movement is always along
        // the current facing direction, never a free strafe. 0 rad = facing
        // -Z, matching the forward vector the camera derives from
        // GetYaw() (sin(yaw), 0, -cos(yaw)). Holding a crate, he keeps facing it.
        if (turnInput != 0.0f && !holdingCrate)
        {
            m_yaw += turnInput * kTurnSpeed * dt;
        }

        // Crusher squash state: real behavior allows movement at reduced
        // speed but blocks jump entirely while squashed.
        // Walking (Decor.cpp:3392-3404, 3447-3459): table_vitesse_march {2, 4, 6, 8} px a tick by the
        // march's tick (so he eases in over four ticks from a stand), 8 in the air, and half as fast
        // again with the power (num3 * 3 / 2: 12 px a tick). It was a flat 8, the power's not at all.
        // A landing starts it over: it sets StopJump at phase 0 (Decor.cpp:2988-2998) and, with the
        // stick held, March at phase 0 the same tick (3376-3380), so the ticks count from the ground.
        static constexpr int kMarch[4] = {2, 4, 6, 8};
        const bool walkInput = std::fabs(moveInput) > 0.001f;
        if (!walkInput || !m_onGround || IsInVehicle() || m_nage || m_surf || m_balloon)
        {
            m_marchTicks = 0.0f;
        }
        int marchPixels = !m_onGround ? 8 : kMarch[std::min(static_cast<int>(m_marchTicks), 3)];
        if (walkInput && m_onGround)
        {
            m_marchTicks += dt * 20.0f;
        }
        if (m_secretPower == GalaxyEggbert::Def::SecretPower::Power)
        {
            marchPixels = marchPixels * 3 / 2;
        }
        const float walkSpeed = static_cast<float>(marchPixels) * 20.0f / 64.0f;
        const float effectiveMoveSpeed = walkSpeed;

        // Vehicle horizontal speed (plan.md E3D-MIG-171): unlike normal
        // walking (the march table's four-tick ease-in, BD-0059, and an
        // instant stop as the original's), vehicles
        // ramp `m_vehicleSpeed` toward the target at their own real
        // accel/decel rate, matching "a neutral input always decelerates
        // back toward zero, never instantly" -- so a vehicle keeps
        // coasting after input stops, unlike Blupi's own instant-stop walk.
        // Already signed (carries moveInput's own sign), so it's used
        // directly below instead of being multiplied by moveInput again.
        float horizontalSpeed;
        if (m_balloon)
        {
            // Balloon horizontal drift (kBalloonHorizontalSpeed's own
            // comment, direct port of Decor.cpp:4059-4106's real 3-branch
            // shape): a held direction accelerates toward a signed target of
            // +/-kBalloonHorizontalSpeed at kBalloonHorizontalAccel; no
            // input decelerates back toward exactly 0 at the real, faster
            // kBalloonHorizontalDecel rate (never overshooting past 0 into
            // the opposite sign) -- two visibly different rates, so this is
            // written as the real 3-way branch on moveInput's sign rather
            // than force-fit into the single-rate m_vehicleSpeed shape above.
            if (moveInput < 0.0f)
            {
                const float target = moveInput * kBalloonHorizontalSpeed;
                if (m_balloonHorizontalSpeed > target)
                {
                    m_balloonHorizontalSpeed =
                        std::max(m_balloonHorizontalSpeed - kBalloonHorizontalAccel * dt, target);
                }
            }
            else if (moveInput > 0.0f)
            {
                const float target = moveInput * kBalloonHorizontalSpeed;
                if (m_balloonHorizontalSpeed < target)
                {
                    m_balloonHorizontalSpeed =
                        std::min(m_balloonHorizontalSpeed + kBalloonHorizontalAccel * dt, target);
                }
            }
            else
            {
                if (m_balloonHorizontalSpeed > 0.0f)
                {
                    m_balloonHorizontalSpeed =
                        std::max(m_balloonHorizontalSpeed - kBalloonHorizontalDecel * dt, 0.0f);
                }
                else if (m_balloonHorizontalSpeed < 0.0f)
                {
                    m_balloonHorizontalSpeed =
                        std::min(m_balloonHorizontalSpeed + kBalloonHorizontalDecel * dt, 0.0f);
                }
            }
            horizontalSpeed = m_balloonHorizontalSpeed;
        }
        else if (IsInVehicle())
        {
            float maxSpeed = 0.0f;
            float decel = kVehicleAccel;
            switch (m_vehicleMode)
            {
                case VehicleMode::Jeep:        maxSpeed = kJeepMaxSpeed;       decel = kJeepDecel;       break;
                case VehicleMode::Tank:        maxSpeed = kTankMaxSpeed;       decel = kTankDecel;       break;
                case VehicleMode::Overcraft:   maxSpeed = kOvercraftMaxSpeed;  decel = kOvercraftDecel;  break;
                case VehicleMode::Skateboard:  maxSpeed = kSkateboardMaxSpeed; decel = kSkateboardDecel; break;
                case VehicleMode::Helicopter:  maxSpeed = kHelicopterMaxSpeed; decel = kHelicopterDecel; break;
                default: break;
            }
            float target = moveInput * maxSpeed;
            const float accel = m_vehicleMode == VehicleMode::Helicopter ? kHelicopterAccel : kVehicleAccel;
            float rate = (std::fabs(target) > std::fabs(m_vehicleSpeed)) ? accel : decel;
            // The jeep over an edge (kHeavyVehicleGravity's comment): ground under one end only, it
            // rolls toward the other end, the stick unheard, and tips that way.
            if (m_vehicleMode == VehicleMode::Jeep && m_onGround)
            {
                const float fx = std::sin(m_yaw), fz = -std::cos(m_yaw);
                const auto groundAt = [&](float along)
                {
                    const float d = 2.0f / 64.0f;
                    const float px = m_x + fx * along, pz = m_z + fz * along;
                    for (int i = 0; i < m_liftTopCount; ++i)
                    {
                        if (std::fabs(px - m_liftTops[i][0]) <= 0.5f && std::fabs(pz - m_liftTops[i][1]) <= 0.5f)
                        {
                            return true;
                        }
                    }
                    return IsPointSolid(world, px, m_y - d, pz, tempPassable, false);
                };
                const bool frontOpen = !groundAt(kJeepStripNear) && !groundAt((kJeepStripNear + kJeepStripFar) * 0.5f) &&
                                       !groundAt(kJeepStripFar);
                const bool backOpen = !groundAt(-kJeepStripNear) &&
                                      !groundAt(-(kJeepStripNear + kJeepStripFar) * 0.5f) && !groundAt(-kJeepStripFar);
                const float tiltStep = kJeepTiltRate * dt;
                if (frontOpen != backOpen)
                {
                    target = frontOpen ? kJeepMaxSpeed : -kJeepMaxSpeed;
                    rate = kVehicleAccel;
                    const float tiltTarget = frontOpen ? kJeepTiltMax : -kJeepTiltMax;
                    m_vehicleTilt = m_vehicleTilt < tiltTarget ? std::min(m_vehicleTilt + tiltStep, tiltTarget)
                                                               : std::max(m_vehicleTilt - tiltStep, tiltTarget);
                }
                else
                {
                    m_vehicleTilt = 0.0f;
                }
            }
            else if (m_vehicleMode != VehicleMode::Jeep)
            {
                m_vehicleTilt = 0.0f;
            }
            if (m_vehicleSpeed < target)
            {
                m_vehicleSpeed = std::min(m_vehicleSpeed + rate * dt, target);
            }
            else if (m_vehicleSpeed > target)
            {
                m_vehicleSpeed = std::max(m_vehicleSpeed - rate * dt, target);
            }
            horizontalSpeed = m_vehicleSpeed;
        }
        else
        {
            // Against a crate he pushes or holds he does not walk: the crate's move carries him
            // (FollowCrate(), InteractionSystem::UpdateCratePush()), as the original puts the
            // crate against him and takes him back when it cannot go.
            horizontalSpeed = (holdingCrate || m_crateDriven) ? 0.0f : moveInput * effectiveMoveSpeed;
            if (m_nage || m_surf)
            {
                // The water's own speed and stroke (kWaterAlongMax's comment).
                const float ticks = dt * 20.0f;
                const float target = moveInput * kWaterAlongMax;
                if (moveInput < 0.0f)
                {
                    if (m_waterVitesse > target) m_waterVitesse = std::max(m_waterVitesse - kWaterAlongAccel * ticks, target);
                }
                else if (moveInput > 0.0f)
                {
                    if (m_waterVitesse < target) m_waterVitesse = std::min(m_waterVitesse + kWaterAlongAccel * ticks, target);
                }
                else if (m_waterVitesse > 0.0f)
                {
                    m_waterVitesse = std::max(m_waterVitesse - kWaterAlongDecel * ticks, 0.0f);
                }
                else if (m_waterVitesse < 0.0f)
                {
                    m_waterVitesse = std::min(m_waterVitesse + kWaterAlongDecel * ticks, 0.0f);
                }
                static constexpr float kNage[7] = {2, 1, 5, 10, 8, 6, 4};
                static constexpr float kSurf[6] = {0, 2, 5, 8, 3, 0};
                const int phase = static_cast<int>(m_waterStrokeTicks);
                const float factor = m_nage ? kNage[(phase % 14) / 2] / 7.0f : kSurf[(phase % 12) / 2] / 10.0f;
                m_waterStrokeTicks += ticks;
                horizontalSpeed = m_waterVitesse * factor * 20.0f / 64.0f; // blocks a second
            }
            else
            {
                m_waterVitesse = 0.0f;
                m_waterStrokeTicks = 0.0f;
            }
            if (m_ecrase && !holdingCrate && !m_crateDriven)
            {
                // Squashed (kEcraseGroundMax's comment, Decor.cpp:4122-4174).
                const float ticks = dt * 20.0f;
                const float limit = (m_onGround ? kEcraseGroundMax : kEcraseAirMax) * moveInput;
                if (moveInput < 0.0f)
                {
                    if (m_ecraseVitesse > limit) m_ecraseVitesse = std::max(m_ecraseVitesse - kEcraseAccel * ticks, limit);
                }
                else if (moveInput > 0.0f)
                {
                    if (m_ecraseVitesse < limit) m_ecraseVitesse = std::min(m_ecraseVitesse + kEcraseAccel * ticks, limit);
                }
                else if (m_ecraseVitesse > 0.0f)
                {
                    m_ecraseVitesse = std::max(m_ecraseVitesse - kEcraseDecel * ticks, 0.0f);
                }
                else if (m_ecraseVitesse < 0.0f)
                {
                    m_ecraseVitesse = std::min(m_ecraseVitesse + kEcraseDecel * ticks, 0.0f);
                }
                horizontalSpeed = m_ecraseVitesse * 20.0f / 64.0f; // blocks a second
            }
            else
            {
                m_ecraseVitesse = 0.0f;
            }
            // Invert/Mirror (plan.md PICKUP-011, real `Decor::SetSpeedX`:
            // "if (m_blupiInvert) speed = -speed") -- negates normal ground
            // movement only; vehicles use their own separate real speed
            // system (m_vehicleSpeed above), not SetSpeedX, so this
            // deliberately does not apply to the IsInVehicle() branch.
            if (m_invert)
            {
                horizontalSpeed = -horizontalSpeed;
            }
        }

        // Against a crate the crate's move carries him, so his input says whether he moves (Push,
        // Pop) rather than his own speed.
        const bool moving = std::fabs(horizontalSpeed) > 0.001f || (holdingCrate && moveInput < -0.001f) ||
                            (m_crateDriven && !holdingCrate && moveInput > 0.001f);

        // Real Mockery/Mockeryi/Mockeryp (see TriggerMockery()'s own
        // comment) -- NOT a freeze, so it's ticked/cancelled inline here
        // instead of via Step()'s early-return freeze pattern. Moving
        // interrupts it immediately (real source has no explicit "cancel"
        // for this -- the general movement code just overwrites
        // `m_blupiAction` away from the mockery variant the instant
        // `moving` becomes true, since nothing exempts Mockery the way
        // Ecrase/Balloon/Teleporte are exempted).
        if (m_mockeryActive)
        {
            if (moving)
            {
                m_mockeryActive = false;
            }
            else
            {
                // The cooldown from the taunt's sound on (kMockeryCooldown's comment).
                const float cooldownAt = m_mockeryVariant == AnimState::Mockery    ? kMockeryCooldownAt
                                         : m_mockeryVariant == AnimState::Mockeryi ? kMockeryiCooldownAt
                                                                                   : -1.0f;
                if (cooldownAt >= 0.0f && m_mockeryElapsed < cooldownAt && m_mockeryElapsed + dt >= cooldownAt)
                {
                    m_mockeryCooldownTimer = kMockeryCooldown;
                }
                m_mockeryElapsed += dt;
                m_mockeryTimer -= dt;
                if (m_mockeryTimer <= 0.0f)
                {
                    m_mockeryActive = false;
                }
            }
        }
        if (m_mockeryCooldownTimer > 0.0f)
        {
            m_mockeryCooldownTimer -= dt;
        }

        // Horizontal movement delta -- computed here as before, but the
        // actual collision resolve is now DEFERRED and merged with the
        // vertical delta below (INFRA-005 follow-up, 2026-07-22, plan.md
        // §7, `REMAKE-ANALYSIS.md` P1-1): P1-1 asks for one merged
        // intended-end-position resolve covering every axis, not 3
        // sequential per-axis calls (an audited deviation from that
        // wording). Computing dx/dz here (same place as before `moving`
        // was already established) and dy further below (once the jump/
        // secret-power/vehicle-flight/balloon/gravity logic that decides
        // `m_velocityY` has run) means that logic now runs BEFORE
        // horizontal movement instead of after -- verified safe: none of
        // it reads a post-horizontal-move position except
        // `HasJumpHeadroom()` (m_onGround itself is untouched by
        // horizontal movement either way, before or after this reorder).
        // The one accepted, narrow behavioral nuance: if Blupi both
        // steps up AND jumps on the exact same tick, the headroom check
        // now reads his pre-step-up height instead of post-step-up --
        // step-up is already Galaxy's own invention with no real-source
        // equivalent, and this specific double-edge-case combination
        // isn't known to matter for this project's content.
        float dx = 0.0f, dz = 0.0f;
        if (moving)
        {
            dx = std::sin(m_yaw) * horizontalSpeed * dt;
            dz = -std::cos(m_yaw) * horizontalSpeed * dt;
        }

        // Out of the water (kSurfFloatHeight's comment): Jump at the surface, with open air
        // above his head, makes the weak jump. Swimming itself is the vertical speed below.
        const bool jumpPowered = m_secretPower == GalaxyEggbert::Def::SecretPower::Power;
        const int waterCell = static_cast<int>(std::lround(m_y));
        const int blocksPerAxisHere = static_cast<int>(world.blocksPerAxis());
        if (m_surf && jumpPressed && !m_waterExitJump &&
            !IsSolidAt(world, ClampGrid(static_cast<int>(std::lround(m_x + kWorldCenterX)), blocksPerAxisHere),
                       waterCell + 1,
                       ClampGrid(static_cast<int>(std::lround(m_z + kWorldCenterZ)), blocksPerAxisHere)))
        {
            m_velocityY = jumpPowered ? kJumpSpeedReducedPowered : kJumpSpeedReduced;
            m_waterExitJump = true;
            m_jumpedOutOfWater = true;
            m_onGround = false;
        }
        else if (m_onGround && jumpPressed && !m_ecrase && !m_balloon && !m_nage && !m_surf &&
                 (m_vehicleMode == VehicleMode::None || m_vehicleMode == VehicleMode::Skateboard))
        {
            // Real Decor.cpp:2913-2947 ground-jump gate: excludes every
            // other vehicle mode (Helico/Over/Jeep/Tank, already excluded
            // above by the VehicleMode check; Nage/Surf/Suspend don't exist
            // in this engine) -- only Skateboard gets its OWN distinct
            // velocity (kSkateboardJumpSpeed/Powered), not the headroom-
            // modulated Decor::IsNormalJump() values below, which apply to
            // ordinary (no-vehicle) Blupi only.
            const bool powered = m_secretPower == GalaxyEggbert::Def::SecretPower::Power;
            if (m_vehicleMode == VehicleMode::Skateboard)
            {
                m_velocityY = powered ? kSkateboardJumpSpeedPowered : kSkateboardJumpSpeed;
            }
            else if (HasJumpHeadroom(world, tempPassable))
            {
                m_velocityY = powered ? kJumpSpeedPowered : kJumpSpeed;
            }
            else
            {
                m_velocityY = powered ? kJumpSpeedReducedPowered : kJumpSpeedReduced;
            }
            m_onGround = false;
        }

        // The timed states share one count (the original's m_blupiTimeShield, Decor.cpp:5071-5205):
        // each active one takes it down a level at its own pace -- the shield every 5 ticks, the
        // power and Invert every 3, Cloud and Hide every 4, the balloon and the squash every 2 --
        // and every active one ends when it reaches 0. The powers' warning sounds at their levels.
        m_secretPowerJustWarned = false;
        m_invertJustExpired = false;
        const int shieldBefore = m_timeShield;
        const auto countDown = [this, dt](float& accumulator, float tickSeconds)
        {
            accumulator += dt;
            while (accumulator >= tickSeconds && m_timeShield > 0)
            {
                accumulator -= tickSeconds;
                --m_timeShield;
            }
        };
        const bool powered = m_secretPower != GalaxyEggbert::Def::SecretPower::None;
        if (powered)
        {
            countDown(m_secretPowerTimer, m_secretPower == GalaxyEggbert::Def::SecretPower::Shield  ? kShieldTickSeconds
                                          : m_secretPower == GalaxyEggbert::Def::SecretPower::Power ? kPowerTickSeconds
                                          : m_secretPower == GalaxyEggbert::Def::SecretPower::Hide  ? kHideTickSeconds
                                                                                                     : kCloudTickSeconds);
        }
        if (m_invert)
        {
            countDown(m_invertTimer, kInvertTickSeconds);
        }
        if (m_balloon)
        {
            countDown(m_balloonTimer, kBalloonTickSeconds);
        }
        if (m_ecrase)
        {
            countDown(m_ecraseTimer, kEcraseTickSeconds);
        }
        if (powered)
        {
            const int warnLevel = m_secretPower == GalaxyEggbert::Def::SecretPower::Shield ? kShieldWarnLevel
                                 : m_secretPower == GalaxyEggbert::Def::SecretPower::Power  ? kPowerWarnLevel
                                 : m_secretPower == GalaxyEggbert::Def::SecretPower::Hide   ? kHideWarnLevel
                                                                                            : kCloudWarnLevel;
            m_secretPowerJustWarned = shieldBefore > warnLevel && m_timeShield <= warnLevel && m_timeShield > 0;
        }
        if (m_timeShield <= 0)
        {
            m_timeShield = 0;
            if (powered)
            {
                m_secretPower = GalaxyEggbert::Def::SecretPower::None;
                m_secretPowerTimer = 0.0f;
            }
            if (m_invert)
            {
                m_invert = false;
                m_invertTimer = 0.0f;
                m_invertJustExpired = true;
            }
            if (m_balloon)
            {
                m_balloon = false;
                m_balloonTimer = 0.0f;
            }
            if (m_ecrase)
            {
                m_ecrase = false;
                m_ecraseTimer = 0.0f;
            }
        }

        // Helicopter/Overcraft (plan.md E3D-MIG-171): free vertical flight
        // instead of constant gravity -- lookUpHeld (real "Up" input)
        // ascends, crouchHeld (real "Down") descends, ramped via
        // kVehicleVerticalAccel rather than snapping instantly, matching
        // the real "accel 0.5" for both flying modes. Repurposes the same
        // two inputs that mean camera pitch on foot, the same "same input,
        // different meaning per mode" pattern already used for tempPassable
        // and Nage's own swim-up jump. Jeep/Tank/Skateboard are NOT flight
        // modes -- they fall through to the normal gravity path below,
        // matching the real source's own "uses the shared ground gravity/
        // Air path" note for Skateboard (and this session's decision not
        // to model Jeep/Tank's own real airborne-heavy-fall nuance).
        // Afloat: at the surface, neither diving nor jumping out (kSurfFloatHeight's comment).
        const bool afloat = m_surf && !crouchHeld && !m_waterExitJump;
        const float floatLine = static_cast<float>(waterCell) + kSurfFloatHeight;
        if (m_vehicleMode == VehicleMode::Overcraft)
        {
            // The overcraft hovers, it does not fly (Decor.cpp:3936-3967): Up or Jump climbs it
            // (1 px/tick each tick, to 5) only while the ground, or a lift, lies within
            // OVERHEIGHT (80 px) under his feet; otherwise it sinks back (1 px/tick every 2
            // ticks, to 12), faster with Down (5 px/tick each tick). Water is no ground: over it
            // the overcraft comes down into it.
            bool groundInReach = m_ridingLift || m_onGround || m_liftBelow;
            for (float depth = 2.0f / 64.0f; !groundInReach && depth < kOverHeight; depth += 0.25f)
            {
                groundInReach = IsPointSolid(world, m_x, m_y - depth, m_z, tempPassable, false);
            }
            if (!groundInReach)
            {
                groundInReach = IsPointSolid(world, m_x, m_y - (kOverHeight - 1.0f / 64.0f), m_z, tempPassable, false);
            }
            if ((lookUpHeld || jumpPressed) && groundInReach)
            {
                m_velocityY = std::min(m_velocityY + kOvercraftClimbAccel * dt, kOvercraftAscendSpeed);
            }
            else if (crouchHeld)
            {
                m_velocityY = std::max(m_velocityY - kOvercraftDiveAccel * dt, -kOvercraftDescendSpeed);
            }
            else
            {
                m_velocityY = std::max(m_velocityY - kVehicleVerticalAccel * dt, -kOvercraftDescendSpeed);
            }
        }
        else if (m_vehicleMode == VehicleMode::Helicopter)
        {
            // Up or Jump climbs (Decor.cpp:3725/3760: `m_blupiSpeedY <= -1.0 || m_keyPress & Jump`;
            // owner 2026-11-02: Left Ctrl should climb); Down descends; neither, he sinks at 1 px a
            // tick (kHelicopterMaxSpeed's comment, Decor.cpp:3724-3755). Each climbs or dives only
            // until its limit, a faster speed it does not cut back.
            if (lookUpHeld || jumpPressed)
            {
                if (m_velocityY < kHelicopterAscendSpeed)
                {
                    m_velocityY = std::min(m_velocityY + kVehicleVerticalAccel * dt, kHelicopterAscendSpeed);
                }
                // -0.5 becomes -1 at once (3732-3735): he lifts off at 1 px a tick.
                if (m_velocityY > 0.0f && m_velocityY < kHelicopterSink)
                {
                    m_velocityY = kHelicopterSink;
                }
            }
            else if (crouchHeld)
            {
                if (m_velocityY > -kHelicopterDescendSpeed)
                {
                    m_velocityY = std::max(m_velocityY - kVehicleVerticalAccel * dt, -kHelicopterDescendSpeed);
                }
            }
            else if (m_velocityY > -kHelicopterSink)
            {
                m_velocityY = std::max(m_velocityY - kHelicopterSinkAccel * dt, -kHelicopterSink);
            }
            else
            {
                m_velocityY = std::min(m_velocityY + kHelicopterSinkAccel * dt, -kHelicopterSink);
            }
        }
        else if (m_balloon)
        {
            // Wasp "balloon" status: Blupi RISES, he does not hold still --
            // a direct port of the real dedicated balloon-movement block at
            // Decor.cpp:4039-4058 (see kBalloonDuration's own comment for
            // the full real-source citation and the px/tick -> units/s
            // conversion behind these constants). Real "Up" is `m_blupiSpeedY
            // < 0.0` and real "Down" is `> 0.0`; this engine's own
            // Helicopter/Overcraft branch just above already established
            // lookUpHeld/crouchHeld as that same up/down pair, so the same
            // mapping is reused here rather than inventing a second one.
            const float targetRise = (lookUpHeld || jumpPressed) ? kBalloonRiseSpeedFast
                                     : crouchHeld                ? 0.0f
                                                                 : kBalloonRiseSpeed;
            if (m_velocityY < targetRise)
            {
                m_velocityY = std::min(m_velocityY + kBalloonRiseAccel * dt, targetRise);
            }
            else if (m_velocityY > targetRise)
            {
                // Real Down-held case only ever decelerates a rise back toward
                // 0 (`if (m_blupiVitesseY < 0.0) m_blupiVitesseY += 1.0;`) --
                // it never accelerates downward, which a 0.0f target already
                // reproduces exactly.
                m_velocityY = std::max(m_velocityY - kBalloonRiseAccel * dt, targetRise);
            }
        }
        else if ((m_nage || m_surf) && !m_waterExitJump)
        {
            // Swimming (kSurfFloatHeight's comment): no gravity. Afloat at the surface he is held
            // on the float line: falling in, he falls on to it (clamped after the move); below
            // it he rises to it.
            if (afloat && m_y > floatLine)
            {
                m_velocityY = std::max(m_velocityY - kGravity * dt, kFallLimit);
            }
            else if (afloat)
            {
                m_velocityY = std::min(kSwimSpeed, (floatLine - m_y) / dt);
            }
            else
            {
                const float target = (jumpPressed || lookUpHeld) ? kSwimSpeed
                                     : crouchHeld                ? -kSwimSpeed
                                     : moving                    ? 0.0f
                                                                 : kSwimDriftSpeed;
                m_velocityY = m_velocityY < target ? std::min(m_velocityY + kSwimAccel * dt, target)
                                                   : std::max(m_velocityY - kSwimAccel * dt, target);
            }
        }
        else if ((m_vehicleMode == VehicleMode::Jeep || m_vehicleMode == VehicleMode::Tank) && !m_onGround)
        {
            // The heavy vehicles' fall (kHeavyVehicleGravity's comment).
            m_velocityY = std::max(m_velocityY - kHeavyVehicleGravity * dt, -kHeavyVehicleFallLimit);
        }
        else if (m_ecrase)
        {
            // Squashed he drifts down (kEcraseGroundMax's comment, Decor.cpp:4111-4121).
            if (m_velocityY > -kEcraseFallMax)
            {
                m_velocityY = std::max(m_velocityY - kEcraseGravity * dt, -kEcraseFallMax);
            }
        }
        else
        {
            m_velocityY = std::max(m_velocityY - kGravity * dt, kFallLimit);
        }
        // Real Decor::TestPath() equivalent, MERGED across all 3 axes in one
        // call (INFRA-005 follow-up, 2026-07-22, plan.md §7,
        // `REMAKE-ANALYSIS.md` P1-1): "compute the merged intended end
        // position, then resolve it once against terrain" -- the fix this
        // task originally shipped (2026-07-21) closed the airborne-wall-
        // clip gap but still used 3 sequential per-axis calls, an audited
        // deviation from that exact wording. One call now resolves the
        // real intended 3D delta (dx horizontal + dy vertical + dz
        // horizontal together), stopping Blupi against solid decor in ANY
        // direction uniformly (jump apex, Helicopter/Overcraft, balloon
        // rise, walking into a wall) with no per-mode branch needed --
        // still eliminates the old "ceiling-contamination" workaround for
        // the same reason as before (a single forward march has no pair of
        // independent ground/ceiling scans left to contaminate each
        // other). `checkSubcellHorizontal=true`/`checkSubcellVertical=
        // false` preserve both already-fixed, load-bearing behaviors this
        // one merged march must keep separate (see ResolveMove()'s own
        // header comment): thin WorldSelect/DemoPortal markers stay
        // correctly non-solid on horizontal contact, while thin Lava/
        // Crusher/Saw/Blitz/Drip still read as solid GROUND to stand on.
        // The wind at his middle (kWindSideSpeed's comment), not on a lift nor in the jeep, the
        // tank or on the skateboard; and only focused (Decor.cpp:2773, m_blupiFocus): not while he
        // takes a pickup, teleports or waves goodbye (BD-0072).
        std::uint16_t wind = 0;
        bool windTurned = false; // M3D-0005: a turned 110/114 pushes along -Z/+Z
        if (!m_ridingLift && m_vehicleMode != VehicleMode::Jeep && m_vehicleMode != VehicleMode::Tank &&
            m_vehicleMode != VehicleMode::Skateboard && !m_pickupFrozen && !m_teleporting && !m_bye)
        {
            const int blocks = static_cast<int>(world.blocksPerAxis());
            const int wx = static_cast<int>(std::lround(m_x)) + kWorldCenterX;
            const int wy = static_cast<int>(std::floor(m_y + 28.0f / 64.0f));
            const int wz = static_cast<int>(std::lround(m_z)) + kWorldCenterZ;
            if (wx >= 0 && wy >= 0 && wz >= 0 && wx < blocks && wy < blocks && wz < blocks)
            {
                wind = world.getBlock(static_cast<std::uint16_t>(wx), static_cast<std::uint16_t>(wy),
                                      static_cast<std::uint16_t>(wz))
                           .type();
                windTurned = (wind == 110 || wind == 114) &&
                             IsPlateRotated(world, static_cast<std::uint16_t>(wx), static_cast<std::uint16_t>(wy),
                                            static_cast<std::uint16_t>(wz));
            }
        }
        m_inWind = GalaxyEggbert::BlockTypes::isWind(wind);
        const float windSide = wind == 110 ? -kWindSideSpeed * dt : wind == 114 ? kWindSideSpeed * dt : 0.0f;
        (windTurned ? dz : dx) += windSide;
        const float windDy = wind == 118 ? kWindVerticalSpeed * dt : wind == 122 ? -kWindVerticalSpeed * dt : 0.0f;
        const float dy = m_velocityY * dt + windDy;
        const bool wasOnGroundBeforeMove = m_onGround; // landing this frame: StopJump
        const float velocityYBeforeMove = m_velocityY;  // ... from a real fall, not a settle
        const float bodyHalfWidth = MovementHalfWidth();
        const MoveResult moveResult = ResolveMove(world, m_x, m_y, m_z, dx, dy, dz, tempPassable,
                                                   /*checkSubcellHorizontal=*/true, /*checkSubcellVertical=*/false,
                                                   bodyHalfWidth);

        // Step-up (FindColumnGroundY's own comment) is a separate,
        // explicitly Galaxy-only fallback tried only when grounded and the
        // real check above found a wall on that axis -- unchanged in
        // spirit from the pre-merge version, just applied to the ONE
        // merged result instead of 2 separate per-axis ones. Each axis's
        // own check uses the OTHER horizontal axis's raw merged-resolve
        // value (not the other axis's OWN step-up outcome, decided below)
        // for symmetry: both checks are independent "what if only this
        // axis steps up" queries against the same one shared march result.
        float newX = moveResult.x;
        float newZ = moveResult.z;
        float newY = moveResult.y;
        bool steppedUp = false;
        // With his body's width the step is met by its leading face: only a real step there (ground
        // higher than his feet, within the limit) lifts him; a wall stays a wall (OR-0017).
        const auto stepAhead = [&](float faceX, float faceZ)
        {
            const float g = FindColumnGroundY(world, faceX, faceZ, m_y + kStepLimit, tempPassable);
            return bodyHalfWidth <= 0.0f || g > m_y + 0.001f ? g : -1.0f;
        };
        if (moveResult.blockedX && dx != 0.0f && m_onGround)
        {
            const float steppedGroundY =
                stepAhead(m_x + dx + (dx > 0.0f ? bodyHalfWidth : -bodyHalfWidth), moveResult.z);
            if (steppedGroundY >= 0.0f && steppedGroundY <= m_y + kStepLimit)
            {
                newX = m_x + dx;
                if (steppedGroundY > newY)
                {
                    newY = steppedGroundY;
                    steppedUp = true;
                }
            }
        }
        if (moveResult.blockedZ && dz != 0.0f && m_onGround)
        {
            const float steppedGroundY =
                stepAhead(moveResult.x, m_z + dz + (dz > 0.0f ? bodyHalfWidth : -bodyHalfWidth));
            if (steppedGroundY >= 0.0f && steppedGroundY <= m_y + kStepLimit)
            {
                newZ = m_z + dz;
                if (steppedGroundY > newY)
                {
                    newY = steppedGroundY;
                    steppedUp = true;
                }
            }
        }

        // A fast jump met a ceiling (kJumpAieSpeed's comment): ouch, and JumpAie on landing.
        // Any other rise stopped by a ceiling taps it (Decor.cpp:2950-2961: channel 4 through
        // SoundEnviron by the ceiling's icon), the skateboard's too.
        if (moveResult.blockedY && m_velocityY > kJumpAieSpeed && m_vehicleMode == VehicleMode::None && !m_nage &&
            !m_surf)
        {
            m_jumpAieArmed = true;
            m_headBumped = true;
        }
        else if (moveResult.blockedY && m_velocityY > 0.0f &&
                 (m_vehicleMode == VehicleMode::None || m_vehicleMode == VehicleMode::Skateboard) && !m_nage && !m_surf)
        {
            const int blocksPerAxis = static_cast<int>(world.blocksPerAxis());
            const int cgx = ClampGrid(static_cast<int>(std::lround(m_x + kWorldCenterX)), blocksPerAxis);
            const int cgy = ClampGrid(static_cast<int>(std::lround(newY)) + 1, blocksPerAxis);
            const int cgz = ClampGrid(static_cast<int>(std::lround(m_z + kWorldCenterZ)), blocksPerAxis);
            m_ceilingIcon = world.getBlock(static_cast<std::uint16_t>(cgx), static_cast<std::uint16_t>(cgy),
                                           static_cast<std::uint16_t>(cgz))
                                .type();
            m_ceilingTapped = true;
        }
        if (afloat && m_y >= floatLine && newY < floatLine)
        {
            newY = floatLine;
            m_velocityY = 0.0f;
        }
        m_x = newX;
        m_z = newZ;
        m_y = newY;
        if (moveResult.blockedY)
        {
            m_velocityY = 0.0f;
        }
        // A step-up override needs its own fresh ground check (the merged
        // result's own `onGround` reflects the PRE-step-up trajectory) --
        // otherwise reuse the merged result directly, same as before.
        m_onGround = steppedUp ? IsPointSolid(world, newX, newY - 0.05f, newZ, tempPassable, false)
                               : moveResult.onGround;
        if (m_waterExitJump && (m_velocityY <= 0.0f || m_onGround))
        {
            m_waterExitJump = false;
        }

        // Vertigo (Decor.cpp ~4880-4935, 5040-5050): standing still at a ledge with his front
        // foot over the void and the back one on the ground, Blupi teeters for 16 ticks, then
        // steps back 4 px a tick for 3 ticks. With the void behind him instead he steps forward
        // 4 px a tick for 5 ticks, Advance, with the teeter's sound (Decor.cpp:4935-4943, 3657-3664,
        // 5064). Walking, jumping or a vehicle cuts it short. The helicopter and the overcraft,
        // landed, take the same probes but recede at once without teetering and advance without
        // the sound (4908-4912, 4938-4940); a jeep, tank or skateboard stopped with one wheel over
        // the void rolls on 5 px a tick for 10 ticks the way it faces -- off the ledge if that is
        // where it faces (4944-5030, 3667-3680; BD-0020).
        {
            constexpr float kFoot = 0.15f;                   // the original's feet, +/-5 of 60 px, a little wider
            constexpr float kRecedeSpeed = 4.0f * 20.0f / 64.0f;
            constexpr float kRollSpeed = 5.0f * 20.0f / 64.0f;
            const bool hover = m_vehicleMode == VehicleMode::Helicopter || m_vehicleMode == VehicleMode::Overcraft;
            const bool roller = m_vehicleMode == VehicleMode::Jeep || m_vehicleMode == VehicleMode::Tank ||
                                m_vehicleMode == VehicleMode::Skateboard;
            // On a lift he is on the ground though the move fell him a little: the host snaps him
            // back onto it after Step() (RideLift).
            const bool grounded = m_onGround || (m_ridingLift && m_velocityY <= 0.0f);
            const bool standing = grounded && !moving && (!IsInVehicle() || hover) && !m_balloon && !m_ecrase &&
                                  !m_nage && !m_surf && !holdingCrate && !pushingCrate;
            // Not on a lift: the original measures a lift's own edges there (AscenseurVertigo).
            const bool parked = m_onGround && !moving && roller && !m_balloon && !m_ecrase && !m_ridingLift;
            const float rx = std::sin(m_yaw);
            const float rz = -std::cos(m_yaw);
            if (!parked && !(roller && m_rollTimer > 0.0f && !moving))
            {
                m_rollTimer = 0.0f;
            }
            if (m_rollTimer > 0.0f)
            {
                // Rolling on: only a wall stops it; past the edge it falls.
                m_rollTimer -= dt;
                const float ax = m_x + rx * kRollSpeed * dt;
                const float az = m_z + rz * kRollSpeed * dt;
                if (!IsPointSolid(world, ax, m_y + 0.05f, az, tempPassable, true))
                {
                    m_x = ax;
                    m_z = az;
                }
            }
            else if (parked)
            {
                // The wheels: 2-18 px in from each side for the jeep and the tank, 12-19 for the
                // skateboard (Decor.cpp:4956-4965, 5016-5025), here their middles.
                const float wheel = (m_vehicleMode == VehicleMode::Skateboard ? 30.0f - 15.5f : 30.0f - 10.0f) / 64.0f;
                const bool frontVoid = !IsPointSolid(world, m_x + rx * wheel, m_y - 0.05f, m_z + rz * wheel, tempPassable, false);
                const bool backVoid = !IsPointSolid(world, m_x - rx * wheel, m_y - 0.05f, m_z - rz * wheel, tempPassable, false);
                if (frontVoid != backVoid)
                {
                    m_rollTimer = 10.0f / 20.0f;
                }
            }
            const float fx = std::sin(m_yaw);
            const float fz = -std::cos(m_yaw);
            // On a plain lift the ground is the lift's top, and his feet are 26 px in from its
            // edges (AscenseurVertigo; SetLiftUnder's comment, BD-0047).
            const bool onPlainLift = m_ridingLift && !m_liftUnderConveyor;
            const float foot = onPlainLift ? 0.5f - 26.0f / 64.0f : kFoot;
            const auto groundUnder = [&](float px, float pz)
            {
                if (onPlainLift)
                {
                    return std::fabs(px - m_liftUnderX) <= 0.5f && std::fabs(pz - m_liftUnderZ) <= 0.5f;
                }
                return IsPointSolid(world, px, m_y - 0.05f, pz, tempPassable, false);
            };
            if (!standing)
            {
                m_vertigoTimer = 0.0f;
                m_recedeTimer = 0.0f;
                m_advanceTimer = 0.0f;
            }
            else if (m_advanceTimer > 0.0f)
            {
                m_advanceTimer -= dt;
                const float ax = m_x + fx * kRecedeSpeed * dt;
                const float az = m_z + fz * kRecedeSpeed * dt;
                if (!IsPointSolid(world, ax, m_y + 0.05f, az, tempPassable, true) && groundUnder(ax, az))
                {
                    m_x = ax;
                    m_z = az;
                }
            }
            else if (m_recedeTimer > 0.0f)
            {
                m_recedeTimer -= dt;
                const float bx = m_x - fx * kRecedeSpeed * dt;
                const float bz = m_z - fz * kRecedeSpeed * dt;
                if (!IsPointSolid(world, bx, m_y + 0.05f, bz, tempPassable, true) && groundUnder(bx, bz))
                {
                    m_x = bx;
                    m_z = bz;
                }
            }
            else if (m_vertigoTimer > 0.0f)
            {
                m_vertigoTimer -= dt;
                if (m_vertigoTimer <= 0.0f)
                {
                    m_recedeTimer = 3.0f / 20.0f;
                }
            }
            else if (!groundUnder(m_x + fx * foot, m_z + fz * foot) && groundUnder(m_x - fx * foot, m_z - fz * foot))
            {
                if (hover)
                {
                    m_recedeTimer = 3.0f / 20.0f; // no teeter, no sound
                }
                else
                {
                    m_vertigoTimer = 16.0f / 20.0f;
                    m_vertigoStarted = true;
                }
            }
            else if (groundUnder(m_x + fx * foot, m_z + fz * foot) && !groundUnder(m_x - fx * foot, m_z - fz * foot))
            {
                m_advanceTimer = 5.0f / 20.0f;
                m_vertigoStarted = !hover; // channel 6, as the teeter's, on foot
            }
        }

        // His reactions (kJumpAieSpeed's comment): cut short as soon as he moves or leaves the
        // ground; the Oufs armed by their causes and played when he next stands idle.
        {
            const auto startReaction = [this](AnimState reaction, float duration)
            {
                TriggerReaction(reaction, duration);
            };
            if (m_reactionTimer > 0.0f)
            {
                m_reactionTimer = moving || !m_onGround || crouchHeld || lookUpHeld ? 0.0f : m_reactionTimer - dt;
            }
            // The poses between moves, on foot and out of the water: landing, and stopping after
            // a walk (a reaction already playing goes on).
            const bool onFoot = !IsInVehicle() && !m_nage && !m_surf && !m_balloon && !m_ecrase;
            constexpr float kLandingSpeed = 2.0f; // blocks a second: a fall, not a placed Blupi settling
            if (onFoot && m_onGround && !wasOnGroundBeforeMove && velocityYBeforeMove < -kLandingSpeed && !moving &&
                !crouchHeld && !lookUpHeld && m_reactionTimer <= 0.0f)
            {
                startReaction(AnimState::StopJump, kStopJumpDuration);
            }
            if (onFoot && m_onGround && !moving && !crouchHeld && !lookUpHeld && m_marchSeconds >= kStopMarchAfter &&
                m_reactionTimer <= 0.0f)
            {
                startReaction(AnimState::StopMarch, kStopMarchDuration);
            }
            m_marchSeconds = onFoot && m_onGround && moving && !pushingCrate && !holdingCrate ? m_marchSeconds + dt
                                                                                               : 0.0f;
            if (m_jumpAieArmed && m_onGround)
            {
                m_jumpAieArmed = false;
                if (!moving)
                {
                    startReaction(AnimState::JumpAie, kJumpAieDuration);
                }
            }
            const bool inWater = m_surf || m_nage;
            if (inWater && m_oufArmed != AnimState::Ouf1a)
            {
                ArmOuf(AnimState::Ouf1a);
            }
            if (pushingCrate && !m_wasPushingCrate)
            {
                ArmOuf(AnimState::Ouf1b);
            }
            m_wasPushingCrate = pushingCrate;
            if (holdingCrate && moving && m_oufArmed != AnimState::Ouf3)
            {
                ArmOuf(AnimState::Ouf3);
            }
            // Walking on disarms it (the original's March; jumping and falling do not), a taunt
            // excepted (Decor.cpp:6321-6324).
            const bool tauntArmed = m_oufArmed == AnimState::Mockery || m_oufArmed == AnimState::Mockeryi ||
                                    m_oufArmed == AnimState::Mockeryp;
            if (moving && (m_onGround || IsInVehicle()) && !pushingCrate && !holdingCrate && !inWater && !tauntArmed)
            {
                m_oufArmed = AnimState::Stop;
            }
            if (m_oufArmed != AnimState::Stop)
            {
                m_oufTime += dt;
            }
            const bool idle = m_onGround && !moving && !IsInVehicle() && !m_balloon && !m_ecrase && !inWater &&
                              !pushingCrate && !holdingCrate && !crouchHeld && !lookUpHeld && !m_turning &&
                              m_vertigoTimer <= 0.0f && m_recedeTimer <= 0.0f && !m_mockeryActive &&
                              m_reactionTimer <= 0.0f;
            if (idle && m_oufArmed != AnimState::Stop)
            {
                switch (m_oufArmed)
                {
                    case AnimState::Ouf1a:
                    case AnimState::Ouf1b:
                        if (m_oufTime > kOuf1After)
                        {
                            startReaction(m_oufArmed, kOuf1Duration);
                        }
                        break;
                    case AnimState::Ouf3:
                        if (m_oufTime > kOuf3After)
                        {
                            startReaction(m_oufArmed, kOuf3Duration);
                        }
                        break;
                    case AnimState::Ouf4:
                        if (m_oufTime < kOuf4Within)
                        {
                            startReaction(m_oufArmed, kOuf4Duration);
                        }
                        break;
                    case AnimState::Ouf5:
                        if (m_oufTime > kOuf5After && m_oufTime < kOuf5Within)
                        {
                            startReaction(m_oufArmed, kOuf5Duration);
                        }
                        break;
                    case AnimState::Mockery:
                    case AnimState::Mockeryi:
                    case AnimState::Mockeryp:
                        if (m_oufTime < kMockeryWithin)
                        {
                            TriggerMockery(m_oufArmed);
                        }
                        break;
                    default:
                        break;
                }
                m_oufArmed = AnimState::Stop;
            }
        }

        UpdateAnim(moving, crouchHeld, lookUpHeld, dt, pushingCrate, holdingCrate);
    }

    void BlupiController::UpdateAnim(bool moving, bool crouchHeld, bool lookUpHeld, float dt, bool pushingCrate,
                                     bool holdingCrate)
    {
        // Real SOUND-017/030/031 one-shot cues (plan.md, added 2026-07-20):
        // ch7/ch21 fire once, real Config::ScaleTime(4)=4 ticks=0.2s after
        // entering Down/Up (Decor.cpp:3278-3287); ch20 fires once on the
        // real Down->Stop transition specifically (Decor.cpp:3628-3633,
        // gated there on m_blupiSpeedX==0 && m_blupiSpeedY==0 -- this
        // engine's own crouchHeld ternary already IS that exact edge: Down
        // only ever transitions to Stop, never March, while crouchHeld is
        // still literally held, so the real gate needs no separate
        // modeling here). Cleared every call; the caller consumes
        // EventsThisFrame() once per frame (INFRA-007, plan.md §7).
        m_eventsThisFrame.clear();
        if (m_vertigoStarted)
        {
            m_eventsThisFrame.push_back(Event{EventKind::VertigoStarted});
            m_vertigoStarted = false;
        }
        for (auto [flag, kind] : {std::pair{&m_barGrabbed, EventKind::BarGrabbed},
                                  std::pair{&m_barJumpedOff, EventKind::BarJumpedOff}})
        {
            if (*flag)
            {
                m_eventsThisFrame.push_back(Event{kind});
                *flag = false;
            }
        }
        if (m_headBumped)
        {
            m_eventsThisFrame.push_back(Event{EventKind::HeadBumped});
            m_headBumped = false;
        }
        if (m_ceilingTapped)
        {
            m_eventsThisFrame.push_back(Event{EventKind::CeilingTapped});
            m_ceilingTapped = false;
        }
        const bool reactionStarted = m_reactionStarted;
        m_reactionStarted = false;

        // Vehicle-mode Stop/March selection (plan.md BLUPI-037/038/047/058/
        // 069/084/088/091/094, found 2026-07-18) -- each mode has its own
        // real icon pair; falls through to the base Stop/March for
        // VehicleMode::None (never actually reached below, since the
        // ternary chain only calls this from the IsInVehicle() branch, but
        // keeps the lambda total/safe). Skateboard additionally splits into
        // its own real JumpSkate/AirSkate airborne variants (ACTION_JUMPSKATE/
        // ACTION_AIRSKATE, table_blupi actions 40/41), wired 2026-07-19 --
        // the only vehicle mode with a distinct airborne icon pair, mirroring
        // the base Jump/Air ascending-vs-falling split below.
        // On a lift (the caller's SetRidingLift, the original's m_blupiTransport) and not rising,
        // he stands for his clip: the lift is no ground to this step, which ends a frame's fall
        // below it before RideLift() puts him back, and played Air while he rode (OR-0018). Only
        // the clip: the riding itself stays as it is (D52-D57).
        const bool standsForClip = m_onGround || (m_ridingLift && m_velocityY <= 0.0f);
        // The original plays Jump for its first 3 ticks, then Air (Decor.cpp:2922-2928); the rising
        // lasts longer here, which looped the 3-frame clip. OR-0083.
        if (standsForClip) m_riseClipSeconds = 0.0f;
        else if (m_velocityY > 0.0f) m_riseClipSeconds += dt;
        const bool jumpClip = m_velocityY > 0.0f && m_riseClipSeconds <= 3.0f / 20.0f;
        const auto vehicleAnimState = [this, moving, standsForClip, jumpClip]() -> AnimState
        {
            switch (m_vehicleMode)
            {
                case VehicleMode::Helicopter: return moving ? AnimState::MarchHelico : AnimState::StopHelico;
                case VehicleMode::Jeep:       return moving ? AnimState::MarchJeep   : AnimState::StopJeep;
                case VehicleMode::Tank:       return moving ? AnimState::MarchTank   : AnimState::StopTank;
                case VehicleMode::Skateboard:
                    if (!standsForClip)
                    {
                        return jumpClip ? AnimState::JumpSkate : AnimState::AirSkate;
                    }
                    if (moving && m_moveInput == 0.0f && std::fabs(m_vehicleSpeed) > kMoveSpeed * (5.0f / 8.0f))
                    {
                        return AnimState::SlowdownSkate;
                    }
                    return moving ? AnimState::MarchSkate : AnimState::StopSkate;
                case VehicleMode::Overcraft:  return moving ? AnimState::MarchOver   : AnimState::StopOver;
                default: return moving ? AnimState::March : AnimState::Stop;
            }
        };

        // Precedence: Teleporting/Balloon/Ecrase/Hide/Nage/Surf/vehicle
        // (each a real GalaxyEggbert::Def::BlupiAction status with only ONE real animation
        // regardless of grounded/airborne, see the AnimState enum's own
        // comment) beat the normal ground/air cascade entirely: airborne
        // beats crouch/look-up beats moving beats
        // idle. Airborne itself splits Jump (ascending) vs Air (falling/
        // apex) by velocity sign -- see the AnimState enum's own comment
        // for the 3D velocity-sign adaptation.
        AnimState newState = m_ghost ? (moving ? AnimState::March : AnimState::Stop)
                                  // The life-loss window is the original's Hide action: BlupiStep runs every tick and
                                  // BlupiSearchIcon draws table_blupi's Hide (276-284, Blupi turning on the spot) until
                                  // the life's icon reaches him (Decor.cpp:6381, 5070, 794-842, 10255; item 4 of
                                  // plans/audit/animation_coverage.md, 2026-11-07).
                                  : m_deathLossVoyageActive ? AnimState::Hide
                                  : m_deathLocked ? AnimState::DeathLocked
                                  : m_bye ? AnimState::Bye
                                  : m_oneShotAnimActive ? m_oneShotAnimState
                                  : m_pickupFrozen ? AnimState::PickupBusy
                                  : m_teleporting ? AnimState::Teleporting
                                  : m_balloon     ? AnimState::Balloon
                                  : m_ecrase      ? (moving ? AnimState::MarchEcrase : AnimState::StopEcrase)
                                  : m_nage        ? (moving ? AnimState::MarchNage : AnimState::StopNage)
                                  : m_surf        ? (moving ? AnimState::MarchSurf : AnimState::StopSurf)
                                  : m_suspended   ? (m_barJumpTicks >= 0.0f ? AnimState::JumpSuspend
                                                     : moving                ? AnimState::MarchSuspend
                                                                             : AnimState::StopSuspend)
                                  : IsInVehicle() ? vehicleAnimState()
                                  : pushingCrate  ? AnimState::Push
                                  : holdingCrate  ? (moving ? AnimState::Pop : AnimState::StopPop)
                                  : m_turning && standsForClip && !moving ? AnimState::Turn
                                  : m_recedeTimer > 0.0f ? AnimState::Recede
                                  : m_advanceTimer > 0.0f ? AnimState::Advance
                                  : m_vertigoTimer > 0.0f ? AnimState::Vertigo
                                  : m_mockeryActive ? m_mockeryVariant
                                  : m_reactionTimer > 0.0f ? m_reaction
                                  : !standsForClip ? (jumpClip ? AnimState::Jump : AnimState::Air)
                                  : crouchHeld    ? AnimState::Down
                                  : lookUpHeld    ? AnimState::Up
                                  : moving        ? AnimState::March
                                                  : AnimState::Stop;
        // In the wind he struggles (Decor.cpp:2128-2138): standing, he teeters; walking, he
        // leans into it.
        if (!m_ghost && m_inWind && m_vehicleMode != VehicleMode::Helicopter && m_vehicleMode != VehicleMode::Overcraft)
        {
            newState = newState == AnimState::Stop    ? AnimState::Vertigo
                       : newState == AnimState::March ? AnimState::Push
                                                      : newState;
        }
        if (reactionStarted && newState == m_reaction)
        {
            m_eventsThisFrame.push_back(Event{EventKind::ReactionStarted});
        }
        if (newState != m_animState)
        {
            if (m_animState == AnimState::Down && newState == AnimState::Stop)
            {
                m_eventsThisFrame.push_back(Event{EventKind::DownReleaseSoundFired});
            }
            // The original's turn about plays channel 5 (Decor.cpp:3364-3371); in 3D he turns in
            // place, the Turn clip.
            if (newState == AnimState::Turn)
            {
                m_eventsThisFrame.push_back(Event{EventKind::TurnStarted});
            }
            // Each time he takes hold of a crate or starts pulling it (Decor.cpp:3291-3323).
            if (newState == AnimState::StopPop || newState == AnimState::Pop)
            {
                m_eventsThisFrame.push_back(Event{EventKind::CrateGripped});
            }
            m_animState = newState;
            m_animPhase = 0;
            m_animTimer = 0.0f;
            m_animStateTimer = 0.0f;
            return;
        }

        m_animTimer += dt;
        const float frameDuration = 1.0f / kAnimFps;
        if (m_animTimer >= frameDuration)
        {
            m_animTimer -= frameDuration;
            ++m_animPhase;
            // Stop's idle cycle taps (channel 37) at these ticks of its 330 (Decor.cpp:2371-2378).
            if (m_animState == AnimState::Stop)
            {
                static constexpr int kTaps[] = {125, 129, 135, 139, 215, 219, 225, 229, 235, 239, 245, 249,
                                                255, 259, 265, 269};
                const int k = m_animPhase % 330;
                for (const int tap : kTaps)
                {
                    if (k == tap)
                    {
                        m_eventsThisFrame.push_back(Event{EventKind::IdleFidget});
                    }
                }
            }
            // Hanging still, StopSuspend's at ticks 118, 230 and 278 of its 328 (channel 36,
            // Decor.cpp:2379-2382).
            if (m_animState == AnimState::StopSuspend)
            {
                const int k = m_animPhase % 328;
                if (k == 118 || k == 230 || k == 278)
                {
                    m_eventsThisFrame.push_back(Event{EventKind::BarIdleFidget});
                }
            }
        }

        const float previousStateTimer = m_animStateTimer;
        m_animStateTimer += dt;
        if (previousStateTimer < kDownUpSoundDelay && m_animStateTimer >= kDownUpSoundDelay)
        {
            if (m_animState == AnimState::Down)
            {
                m_eventsThisFrame.push_back(Event{EventKind::DownEntrySoundFired});
            }
            else if (m_animState == AnimState::Up)
            {
                m_eventsThisFrame.push_back(Event{EventKind::UpEntrySoundFired});
            }
        }
    }

    int BlupiController::GetAnimHoldFrame() const noexcept
    {
        // Tables::table_blupi's third column: Air {169,26,170,170,27} stops at 27 (index 4) and
        // Down {33,34,35} at 35 (index 2), Decor.cpp:2393-2400; every other table loops.
        switch (m_animState)
        {
            case AnimState::Air: return 4;
            case AnimState::Down: return 2;
            default: return -1;
        }
    }

    int BlupiController::GetRawAnimIcon() const noexcept
    {
        switch (m_animState)
        {
            case AnimState::March:
                return kMarchFrames[m_animPhase % (sizeof(kMarchFrames) / sizeof(kMarchFrames[0]))];
            case AnimState::Jump:
                return kJumpFrames[m_animPhase % (sizeof(kJumpFrames) / sizeof(kJumpFrames[0]))];
            case AnimState::Air:
                return kAirFrames[std::min(m_animPhase, GetAnimHoldFrame())];
            case AnimState::Down:
                return kDownFrames[std::min(m_animPhase, GetAnimHoldFrame())];
            case AnimState::Up:
                return kUpFrames[m_animPhase % (sizeof(kUpFrames) / sizeof(kUpFrames[0]))];
            case AnimState::StopEcrase:
                return kStopEcraseFrames[m_animPhase % (sizeof(kStopEcraseFrames) / sizeof(kStopEcraseFrames[0]))];
            case AnimState::MarchEcrase:
                return kMarchEcraseFrames[m_animPhase % (sizeof(kMarchEcraseFrames) / sizeof(kMarchEcraseFrames[0]))];
            case AnimState::Balloon:
                return kBalloonFrames[m_animPhase % (sizeof(kBalloonFrames) / sizeof(kBalloonFrames[0]))];
            case AnimState::Teleporting:
                return kTeleportingFrames[m_animPhase % (sizeof(kTeleportingFrames) / sizeof(kTeleportingFrames[0]))];
            case AnimState::DeathLocked:
            {
                // Real per-cause hurt-sprite frame table, added 2026-07-16 (see kClear1Frames'
                // own comment for the transcription method/approval).
                int icon;
                switch (m_deathCause)
                {
                    case DeathCause::Clear1:
                        icon = kClear1Frames[m_animPhase % (sizeof(kClear1Frames) / sizeof(kClear1Frames[0]))];
                        break;
                    case DeathCause::Clear2:
                        icon = kClear2Frames[m_animPhase % (sizeof(kClear2Frames) / sizeof(kClear2Frames[0]))];
                        break;
                    case DeathCause::Clear3:
                        icon = kClear3Frames[m_animPhase % (sizeof(kClear3Frames) / sizeof(kClear3Frames[0]))];
                        break;
                    case DeathCause::Clear4:
                        icon = kClear4Frames[m_animPhase % (sizeof(kClear4Frames) / sizeof(kClear4Frames[0]))];
                        break;
                    case DeathCause::Glu:
                        icon = kGluFrames[m_animPhase % (sizeof(kGluFrames) / sizeof(kGluFrames[0]))];
                        break;
                    case DeathCause::Drown:
                    default:
                        icon = kDrownFrames[m_animPhase % (sizeof(kDrownFrames) / sizeof(kDrownFrames[0]))];
                        break;
                }
                return icon; // -1 = real invisible frame (Clear2, Clear3's tail)
            }
            case AnimState::PickupBusy:
            {
                // Real per-kind pickup-freeze busy-animation frames, added 2026-07-16 (same
                // transcription as DeathLocked above).
                switch (m_pickupFreezeKind)
                {
                    case PickupFreezeKind::Sucette:
                        return kSucetteFrames[m_animPhase % (sizeof(kSucetteFrames) / sizeof(kSucetteFrames[0]))];
                    case PickupFreezeKind::Drink:
                        return kDrinkFrames[m_animPhase % (sizeof(kDrinkFrames) / sizeof(kDrinkFrames[0]))];
                    case PickupFreezeKind::Charge:
                    default:
                        return kChargeFrames[m_animPhase % (sizeof(kChargeFrames) / sizeof(kChargeFrames[0]))];
                }
            }
            case AnimState::StopHelico:
                return kStopHelicoFrames[m_animPhase % (sizeof(kStopHelicoFrames) / sizeof(kStopHelicoFrames[0]))];
            case AnimState::MarchHelico:
                return kMarchHelicoFrames[m_animPhase % (sizeof(kMarchHelicoFrames) / sizeof(kMarchHelicoFrames[0]))];
            case AnimState::StopJeep:
                return kStopJeepFrames[m_animPhase % (sizeof(kStopJeepFrames) / sizeof(kStopJeepFrames[0]))];
            case AnimState::MarchJeep:
                return kMarchJeepFrames[m_animPhase % (sizeof(kMarchJeepFrames) / sizeof(kMarchJeepFrames[0]))];
            case AnimState::StopTank:
                return kStopTankFrames[m_animPhase % (sizeof(kStopTankFrames) / sizeof(kStopTankFrames[0]))];
            case AnimState::MarchTank:
                return kMarchTankFrames[m_animPhase % (sizeof(kMarchTankFrames) / sizeof(kMarchTankFrames[0]))];
            case AnimState::StopSkate:
                return kStopSkateFrames[m_animPhase % (sizeof(kStopSkateFrames) / sizeof(kStopSkateFrames[0]))];
            case AnimState::MarchSkate:
                return kMarchSkateFrames[m_animPhase % (sizeof(kMarchSkateFrames) / sizeof(kMarchSkateFrames[0]))];
            case AnimState::JumpSkate:
                return kJumpSkateFrames[m_animPhase % (sizeof(kJumpSkateFrames) / sizeof(kJumpSkateFrames[0]))];
            case AnimState::AirSkate:
                return kAirSkateFrames[m_animPhase % (sizeof(kAirSkateFrames) / sizeof(kAirSkateFrames[0]))];
            case AnimState::SlowdownSkate:
                return kSlowdownSkateFrames[m_animPhase % (sizeof(kSlowdownSkateFrames) / sizeof(kSlowdownSkateFrames[0]))];
            case AnimState::StopOver:
                return kStopOverFrames[m_animPhase % (sizeof(kStopOverFrames) / sizeof(kStopOverFrames[0]))];
            case AnimState::MarchOver:
                return kMarchOverFrames[m_animPhase % (sizeof(kMarchOverFrames) / sizeof(kMarchOverFrames[0]))];
            case AnimState::StopNage:
                return kStopNageFrames[m_animPhase % (sizeof(kStopNageFrames) / sizeof(kStopNageFrames[0]))];
            case AnimState::MarchNage:
                return kMarchNageFrames[m_animPhase % (sizeof(kMarchNageFrames) / sizeof(kMarchNageFrames[0]))];
            case AnimState::StopSurf:
                return kStopSurfFrames[m_animPhase % (sizeof(kStopSurfFrames) / sizeof(kStopSurfFrames[0]))];
            case AnimState::MarchSurf:
                return kMarchSurfFrames[m_animPhase % (sizeof(kMarchSurfFrames) / sizeof(kMarchSurfFrames[0]))];
            case AnimState::StopSuspend:
                return kStopSuspendFrames[m_animPhase % (sizeof(kStopSuspendFrames) / sizeof(kStopSuspendFrames[0]))];
            case AnimState::MarchSuspend:
                return kMarchSuspendFrames[m_animPhase % (sizeof(kMarchSuspendFrames) / sizeof(kMarchSuspendFrames[0]))];
            case AnimState::JumpSuspend:
                return kJumpSuspendFrames[m_animPhase % (sizeof(kJumpSuspendFrames) / sizeof(kJumpSuspendFrames[0]))];
            case AnimState::Non:
                return kNonFrames[m_animPhase % (sizeof(kNonFrames) / sizeof(kNonFrames[0]))];
            case AnimState::Hide:
                return kHideFrames[m_animPhase % (sizeof(kHideFrames) / sizeof(kHideFrames[0]))];
            case AnimState::Push:
                return kPushFrames[m_animPhase % (sizeof(kPushFrames) / sizeof(kPushFrames[0]))];
            case AnimState::StopPop:
                return kStopPopFrames[m_animPhase % (sizeof(kStopPopFrames) / sizeof(kStopPopFrames[0]))];
            case AnimState::Pop:
                return kPopFrames[m_animPhase % (sizeof(kPopFrames) / sizeof(kPopFrames[0]))];
            case AnimState::Win:
                return kWinFrames[m_animPhase % (sizeof(kWinFrames) / sizeof(kWinFrames[0]))];
            case AnimState::Turn:
                return kTurnFrames[m_animPhase % (sizeof(kTurnFrames) / sizeof(kTurnFrames[0]))];
            case AnimState::Vertigo:
                return kVertigoFrames[m_animPhase % (sizeof(kVertigoFrames) / sizeof(kVertigoFrames[0]))];
            case AnimState::Advance:
                return kAdvanceFrames[m_animPhase % (sizeof(kAdvanceFrames) / sizeof(kAdvanceFrames[0]))];
            case AnimState::Recede:
                return kRecedeFrames[m_animPhase % (sizeof(kRecedeFrames) / sizeof(kRecedeFrames[0]))];
            case AnimState::JumpAie:
                return kJumpAieFrames[m_animPhase % (sizeof(kJumpAieFrames) / sizeof(kJumpAieFrames[0]))];
            case AnimState::Ouf1a:
                return kOuf1Frames[m_animPhase % (sizeof(kOuf1Frames) / sizeof(kOuf1Frames[0]))];
            case AnimState::Ouf1b:
                return kOuf1Frames[m_animPhase % (sizeof(kOuf1Frames) / sizeof(kOuf1Frames[0]))];
            case AnimState::Ouf3:
                return kOuf3Frames[m_animPhase % (sizeof(kOuf3Frames) / sizeof(kOuf3Frames[0]))];
            case AnimState::Ouf4:
                return kOuf4Frames[m_animPhase % (sizeof(kOuf4Frames) / sizeof(kOuf4Frames[0]))];
            case AnimState::Ouf2:
                return kOuf2Frames[m_animPhase % (sizeof(kOuf2Frames) / sizeof(kOuf2Frames[0]))];
            case AnimState::Ouf5:
                return kOuf5Frames[m_animPhase % (sizeof(kOuf5Frames) / sizeof(kOuf5Frames[0]))];
            case AnimState::StopMarch:
                return kStopMarchFrames[m_animPhase % (sizeof(kStopMarchFrames) / sizeof(kStopMarchFrames[0]))];
            case AnimState::StopJump:
                return kStopJumpFrames[m_animPhase % (sizeof(kStopJumpFrames) / sizeof(kStopJumpFrames[0]))];
            case AnimState::Bye:
                return kByeFrames[m_animPhase % (sizeof(kByeFrames) / sizeof(kByeFrames[0]))];
            case AnimState::Switch:
                return kSwitchFrames[m_animPhase % (sizeof(kSwitchFrames) / sizeof(kSwitchFrames[0]))];
            case AnimState::FireTank:
                return kFireTankFrames[m_animPhase % (sizeof(kFireTankFrames) / sizeof(kFireTankFrames[0]))];
            case AnimState::HelicoGlu:
                return kHelicoGluFrames[m_animPhase % (sizeof(kHelicoGluFrames) / sizeof(kHelicoGluFrames[0]))];
            case AnimState::TakeDynamite:
                return kTakeDynamiteFrames[m_animPhase % (sizeof(kTakeDynamiteFrames) / sizeof(kTakeDynamiteFrames[0]))];
            case AnimState::PutDynamite:
                return kPutDynamiteFrames[m_animPhase % (sizeof(kPutDynamiteFrames) / sizeof(kPutDynamiteFrames[0]))];
            case AnimState::TakeSkate:
                return kTakeSkateFrames[m_animPhase % (sizeof(kTakeSkateFrames) / sizeof(kTakeSkateFrames[0]))];
            case AnimState::DeposeSkate:
                return kDeposeSkateFrames[m_animPhase % (sizeof(kDeposeSkateFrames) / sizeof(kDeposeSkateFrames[0]))];
            case AnimState::Mockery:
                return kMockeryFrames[m_animPhase % (sizeof(kMockeryFrames) / sizeof(kMockeryFrames[0]))];
            case AnimState::Mockeryi:
                return kMockeryiFrames[m_animPhase % (sizeof(kMockeryiFrames) / sizeof(kMockeryiFrames[0]))];
            case AnimState::Mockeryp:
                return kMockerypFrames[m_animPhase % (sizeof(kMockerypFrames) / sizeof(kMockerypFrames[0]))];
            case AnimState::Stop:
            default:
                return kStopFrames[m_animPhase % (sizeof(kStopFrames) / sizeof(kStopFrames[0]))];
        }
    }

    int BlupiController::GetAnimIcon() const noexcept
    {
        // -1 = real invisible frame (see kTeleportingFrames' own comment); the HUD indicator has no
        // "draw nothing" mechanism, so it shows the idle icon there instead.
        const int icon = GetRawAnimIcon();
        return icon >= 0 ? icon : kStopFrames[0];
    }

    bool BlupiController::AnimIconUsesElementSheet() const noexcept
    {
        // Real BlupiSearchIcon() channel rule (mobile-eggbert-reference/08-animations.md §2's own
        // "Channel selection" note, verified directly against Decor.cpp): only Clear1/Clear2/
        // Clear3/Glu/Electro use element.png -- everything else, including DeathLocked's own
        // Clear4/Drown causes, uses blupi.png. Electro has no modeled mechanic in this engine yet
        // (see AnimState's own class comment), so it never reaches m_animState here.
        if (m_animState != AnimState::DeathLocked)
        {
            return false;
        }
        return m_deathCause == DeathCause::Clear1 || m_deathCause == DeathCause::Clear2 ||
               m_deathCause == DeathCause::Clear3 || m_deathCause == DeathCause::Glu;
    }

    int BlupiController::GetDisplayAnimIcon() const noexcept
    {
        // Real table_mirror (Tables.cpp:413-447), transcribed verbatim.
        static const int kMirror[335] = {
            4, 3, 2, 1, 0, 11, 12, 13, 14, 15,
            16, 5, 6, 7, 8, 9, 10, 20, 21, 22,
            17, 18, 19, 24, 23, 25, 30, 31, 32, 29,
            26, 27, 28, 36, 37, 38, 33, 34, 35, 40,
            39, 41, 42, 43, 45, 44, 46, 47, 48, 55,
            56, 57, 58, 59, 60, 49, 50, 51, 52, 53,
            54, 66, 67, 68, 69, 70, 61, 62, 63, 64,
            65, 75, 74, 73, 72, 71, 82, 83, 84, 85,
            86, 87, 76, 77, 78, 79, 80, 81, 92, 91,
            90, 89, 88, 99, 100, 101, 102, 103, 104, 93,
            94, 95, 96, 97, 98, 109, 108, 107, 106, 105,
            120, 119, 118, 117, 116, 115, 114, 113, 112, 111,
            110, 127, 128, 129, 130, 131, 132, 121, 122, 123,
            124, 125, 126, 134, 133, 139, 140, 141, 142, 135,
            136, 137, 138, 147, 148, 149, 150, 143, 144, 145,
            146, 155, 154, 153, 152, 151, 159, 160, 161, 156,
            157, 158, 162, 163, 164, 167, 168, 165, 166, 173,
            174, 175, 176, 169, 170, 171, 172, 181, 180, 179,
            178, 177, 188, 189, 190, 191, 192, 193, 182, 183,
            184, 185, 186, 187, 201, 202, 203, 204, 205, 206,
            207, 194, 195, 196, 197, 198, 199, 200, 209, 208,
            216, 217, 218, 219, 220, 221, 210, 211, 212, 213,
            214, 215, 222, 223, 224, 225, 226, 227, 228, 229,
            230, 231, 232, 233, 234, 235, 236, 250, 249, 248,
            247, 246, 245, 244, 243, 242, 241, 240, 239, 238,
            237, 252, 251, 255, 256, 253, 254, 257, 258, 259,
            260, 261, 262, 285, 286, 287, 266, 267, 270, 269,
            268, 271, 272, 273, 275, 274, 276, 277, 278, 279,
            280, 281, 282, 283, 284, 263, 264, 265, 288, 289,
            290, 291, 292, 293, 294, 295, 303, 304, 305, 306,
            307, 308, 309, 296, 297, 298, 299, 300, 301, 302,
            314, 313, 312, 311, 310, 316, 315, 323, 322, 321,
            320, 319, 318, 317, 324, 325, 326, 327, 328, 329,
            330, 331, 332, 333, 334};

        const int icon = GetAnimIcon();
        bool facingLeft = std::sin(m_yaw) < 0.0f;
        if (m_invert)
        {
            facingLeft = !facingLeft;
        }
        if (!facingLeft)
        {
            return icon;
        }
        if (!AnimIconUsesElementSheet())
        {
            return (icon >= 0 && icon < 335) ? kMirror[icon] : icon;
        }
        // Real extra +4 special case for element.png icons 168-171 while
        // facing left (Decor.cpp:2446-2449) -- Glu's own real frame table
        // (kGluFrames, 168-171) is exactly this range.
        return (icon >= 168 && icon <= 171) ? icon + 4 : icon;
    }
}
