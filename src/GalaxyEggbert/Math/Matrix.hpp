#pragma once

#include <GalaxyEggbert/Math/Quaternion.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>

// The game's 4 x 4 matrices.
//
// Conventions, the same everywhere in the game:
//  - a vector is a row and stands on the left: p' = p * world * view * projection;
//  - right-handed, +Y up, the camera looks down -Z;
//  - the rows of a rigid matrix are its right, up and back directions and its position;
//  - a projection gives a depth of 0 (near) to 1 (far). OpenGL wants -1 to 1: the vertex shaders
//    convert it (z' = 2z - w), never this code.
//
// m[row][column] is stored row after row. OpenGL reads that same memory as the columns of the
// transposed matrix, which is just what "matrix * column vector" in a shader needs: upload Data()
// without asking OpenGL to transpose.
namespace GalaxyEggbert::Math
{
    struct Mat4
    {
        float m[4][4] = {};

        [[nodiscard]] static constexpr Mat4 Identity()
        {
            Mat4 result;
            for (int i = 0; i < 4; ++i)
            {
                result.m[i][i] = 1.0f;
            }
            return result;
        }

        [[nodiscard]] constexpr Vec3 Row(int row) const { return {m[row][0], m[row][1], m[row][2]}; }

        [[nodiscard]] constexpr Vec3 Right() const { return Row(0); }
        [[nodiscard]] constexpr Vec3 Up() const { return Row(1); }
        [[nodiscard]] constexpr Vec3 Backward() const { return Row(2); }
        [[nodiscard]] constexpr Vec3 Forward() const { return -Row(2); }
        [[nodiscard]] constexpr Vec3 Translation() const { return Row(3); }

        // 16 floats, ready for glUniformMatrix4fv with no transposition.
        [[nodiscard]] const float* Data() const { return &m[0][0]; }

        friend constexpr bool operator==(const Mat4&, const Mat4&) = default;
    };

    [[nodiscard]] Mat4 operator*(const Mat4& a, const Mat4& b);

    [[nodiscard]] Mat4 Transpose(const Mat4& matrix);
    [[nodiscard]] Mat4 Inverse(const Mat4& matrix);

    [[nodiscard]] Mat4 Translation(const Vec3& offset);
    [[nodiscard]] inline Mat4 Translation(float x, float y, float z) { return Translation(Vec3(x, y, z)); }
    [[nodiscard]] Mat4 Scale(const Vec3& factors);
    [[nodiscard]] inline Mat4 Scale(float x, float y, float z) { return Scale(Vec3(x, y, z)); }
    [[nodiscard]] inline Mat4 Scale(float factor) { return Scale(Vec3(factor)); }

    // Angles are in radians.
    [[nodiscard]] Mat4 RotationX(float angle);
    [[nodiscard]] Mat4 RotationY(float angle);
    [[nodiscard]] Mat4 RotationZ(float angle);
    [[nodiscard]] Mat4 Rotation(const Quat& rotation);

    [[nodiscard]] Mat4 LookAt(const Vec3& eye, const Vec3& target, const Vec3& up);
    // Precondition: 0 < verticalFov < pi and 0 < nearPlane < farPlane.
    [[nodiscard]] Mat4 Perspective(float verticalFov, float aspectRatio, float nearPlane, float farPlane);
    [[nodiscard]] Mat4 Orthographic(float width, float height, float nearPlane, float farPlane);
    [[nodiscard]] Mat4 OrthographicOffCenter(float left, float right, float bottom, float top, float nearPlane,
                                             float farPlane);

    // A point: the matrix's translation counts.
    [[nodiscard]] Vec3 TransformPoint(const Vec3& point, const Mat4& matrix);
    // A direction: it does not.
    [[nodiscard]] Vec3 TransformDirection(const Vec3& direction, const Mat4& matrix);
    [[nodiscard]] Vec4 Transform(const Vec4& vector, const Mat4& matrix);
}
