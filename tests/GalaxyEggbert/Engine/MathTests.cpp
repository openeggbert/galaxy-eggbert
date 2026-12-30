// The maths against the results of the original's (tests/golden/maths.txt), and its conventions.

#include "Golden.hpp"

#include <GalaxyEggbert/Math/Color.hpp>
#include <GalaxyEggbert/Math/Frustum.hpp>
#include <GalaxyEggbert/Math/Matrix.hpp>
#include <GalaxyEggbert/Render/ScreenLayout.hpp>

#include <cmath>
#include <limits>

using namespace GalaxyEggbert::Math;
using GalaxyEggbert::Golden::ExpectSame;

namespace
{
    const Vec3 kA{1.25f, -2.7f, 3.1f};
    const Vec3 kB{-0.4f, 5.3f, 0.77f};

    Mat4 Model() { return Scale(1.5f, 0.5f, 2.0f) * RotationY(0.6f) * RotationX(-1.1f) * RotationZ(2.3f) * Translation(kB); }

    class OriginalMaths : public testing::Test
    {
    protected:
        void Expect(const std::string& name, const std::vector<float>& actual) { ExpectSame(golden_.at(name), actual, name); }
        void Expect(const std::string& name, const Vec3& v) { Expect(name, std::vector{v.x, v.y, v.z}); }
        void Expect(const std::string& name, const Mat4& m) { Expect(name, std::vector(m.Data(), m.Data() + 16)); }

        std::map<std::string, std::vector<float>> golden_ = GalaxyEggbert::Golden::Numbers("maths.txt");
    };
}

TEST_F(OriginalMaths, Vectors)
{
    Expect("cross", Cross(kA, kB));
    Expect("dot", std::vector{Dot(kA, kB)});
    Expect("length", std::vector{Length(kA)});
    Expect("distance", std::vector{Distance(kA, kB)});
    Expect("normalize", Normalize(kA));
    Expect("divide", kA / 0.7f);
    Expect("lerp", Lerp(kA, kB, 0.3f));
}

TEST_F(OriginalMaths, ModelMatrix)
{
    Expect("model", Model());
    Expect("inverse", Inverse(Model()));
    Expect("point", TransformPoint(kA, Model()));
    Expect("direction", TransformDirection(kA, Model()));
}

TEST_F(OriginalMaths, CameraMatrices)
{
    const Mat4 view = LookAt({4, 7, 11}, {1, 2, -3}, {0, 1, 0});
    const Mat4 projection = Perspective(0.9f, 800.0f / 480.0f, 0.1f, 300.0f);
    Expect("look-at", view);
    Expect("perspective", projection);
    Expect("orthographic", Orthographic(40.0f, 30.0f, 0.5f, 90.0f));
    Expect("orthographic-off-centre", OrthographicOffCenter(0.0f, 800.0f, 480.0f, 0.0f, 0.0f, 1.0f));
    const Vec4 clip = Transform(Vec4(kA, 1.0f), view * projection);
    Expect("clip-space", std::vector{clip.x, clip.y, clip.z, clip.w});
}

TEST_F(OriginalMaths, Rotations)
{
    const auto& q = golden_.at("quaternions");
    const Quat between = Slerp({q[0], q[1], q[2], q[3]}, {q[4], q[5], q[6], q[7]}, 0.35f);
    Expect("slerp", std::vector{between.x, between.y, between.z, between.w});
    Expect("rotation", Rotation(between));
}

TEST(Maths, AVectorIsARowOnTheLeft)
{
    // First turned, then moved.
    const Vec3 p = TransformPoint({1, 0, 0}, RotationY(std::acos(0.0f)) * Translation(10, 0, 0));
    EXPECT_NEAR(p.x, 10.0f, 1e-6f);
    EXPECT_NEAR(p.z, -1.0f, 1e-6f);
}

TEST(Maths, DepthGoesFromZeroToOne)
{
    const Mat4 projection = Perspective(1.0f, 1.5f, 0.5f, 100.0f);
    const auto depth = [&](float distance) {
        const Vec4 p = Transform(Vec4(0.0f, 0.0f, -distance, 1.0f), projection);
        return p.z / p.w;
    };
    EXPECT_NEAR(depth(0.5f), 0.0f, 1e-6f);
    EXPECT_NEAR(depth(100.0f), 1.0f, 1e-6f);
}

TEST(Maths, FrustumLeavesOutOnlyWhatIsOutside)
{
    const Frustum frustum(LookAt({0, 0, 0}, {0, 0, -1}, {0, 1, 0}) * Perspective(1.0f, 1.0f, 0.1f, 50.0f));
    EXPECT_TRUE(frustum.MayShow({0, 0, -10}, 0.1f));
    EXPECT_FALSE(frustum.MayShow({0, 0, 10}, 1.0f)); // behind the camera
    EXPECT_FALSE(frustum.MayShow({0, 0, -60}, 1.0f)); // too far
    EXPECT_FALSE(frustum.MayShow({40, 0, -10}, 1.0f)); // beside the picture
    EXPECT_TRUE(frustum.MayShow({40, 0, -10}, 39.0f)); // large enough to reach into it
}

TEST(Colours, RoundAsRecorded)
{
    EXPECT_EQ(Color::FromUnit(0.5f, 1.5f, -1.0f, std::numeric_limits<float>::quiet_NaN()), Color(128, 255, 0, 0));
    EXPECT_EQ(Color(300, -5, 7), Color(255, 0, 7, 255));
    EXPECT_EQ(Color(200, 100, 50, 255) * 0.5f, Color(100, 50, 25, 127));
    EXPECT_EQ(Color(200, 100, 50, 255) * 2.0f, Color(255, 200, 100, 255));
    EXPECT_EQ(Color(200, 100, 50, 255) * -1.0f, Color(0, 0, 0, 0));
}

TEST(ScreenLayout, ThePictureKeepsItsShapeInTheMiddle)
{
    using namespace GalaxyEggbert::Render;
    EXPECT_EQ(ScreenArea(800, 480), (Rect{0, 0, 800, 480}));
    EXPECT_EQ(ScreenArea(1600, 960), (Rect{0, 0, 1600, 960}));
    EXPECT_EQ(ScreenArea(1920, 1080), (Rect{60, 0, 1800, 1080})); // bars at the sides
    EXPECT_EQ(ScreenArea(480, 800), (Rect{0, 256, 480, 288})); // above and below
    EXPECT_EQ(WindowToScreen(960.0f, 540.0f, ScreenArea(1920, 1080)), (Vec2{400.0f, 240.0f}));
    EXPECT_LT(WindowToScreen(0.0f, 0.0f, ScreenArea(1920, 1080)).x, 0.0f); // on the bar
}
