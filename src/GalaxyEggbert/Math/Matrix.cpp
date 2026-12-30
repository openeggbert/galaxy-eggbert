#include <GalaxyEggbert/Math/Matrix.hpp>

#include <cmath>

namespace GalaxyEggbert::Math
{
    Mat4 operator*(const Mat4& a, const Mat4& b)
    {
        Mat4 result;
        for (int row = 0; row < 4; ++row)
        {
            for (int column = 0; column < 4; ++column)
            {
                const auto product = [&](int i) { return static_cast<double>(a.m[row][i]) * b.m[i][column]; };
                // Summed in pairs, in double: see Vector.hpp.
                result.m[row][column] =
                    static_cast<float>((product(0) + product(1)) + (product(2) + product(3)));
            }
        }
        return result;
    }

    Mat4 Transpose(const Mat4& matrix)
    {
        Mat4 result;
        for (int row = 0; row < 4; ++row)
        {
            for (int column = 0; column < 4; ++column)
            {
                result.m[row][column] = matrix.m[column][row];
            }
        }
        return result;
    }

    Mat4 Inverse(const Mat4& matrix)
    {
        // The adjugate divided by the determinant (Laplace expansion). Each 2 x 2 determinant is
        // rounded to float before it is used again, as in the recorded frames.
        const auto at = [&](int row, int column) { return static_cast<double>(matrix.m[row][column]); };
        const double a = at(0, 0), b = at(0, 1), c = at(0, 2), d = at(0, 3);
        const double e = at(1, 0), f = at(1, 1), g = at(1, 2), h = at(1, 3);
        const double i = at(2, 0), j = at(2, 1), k = at(2, 2), l = at(2, 3);
        const double n = at(3, 0), o = at(3, 1), p = at(3, 2), q = at(3, 3);
        const auto rounded = [](double value) { return static_cast<double>(static_cast<float>(value)); };

        // Rows 3 and 4.
        const double kq = rounded(k * q - l * p);
        const double jq = rounded(j * q - l * o);
        const double jp = rounded(j * p - k * o);
        const double iq = rounded(i * q - l * n);
        const double ip = rounded(i * p - k * n);
        const double io = rounded(i * o - j * n);

        const double cofactor0 = rounded(f * kq - g * jq + h * jp);
        const double cofactor1 = rounded(-(e * kq - g * iq + h * ip));
        const double cofactor2 = rounded(e * jq - f * iq + h * io);
        const double cofactor3 = rounded(-(e * jp - f * ip + g * io));
        const double scale = 1.0 / (a * cofactor0 + b * cofactor1 + c * cofactor2 + d * cofactor3);

        Mat4 result;
        const auto set = [&](int row, int column, double value) {
            result.m[row][column] = static_cast<float>(value * scale);
        };
        set(0, 0, cofactor0);
        set(1, 0, cofactor1);
        set(2, 0, cofactor2);
        set(3, 0, cofactor3);
        set(0, 1, -(b * kq - c * jq + d * jp));
        set(1, 1, a * kq - c * iq + d * ip);
        set(2, 1, -(a * jq - b * iq + d * io));
        set(3, 1, a * jp - b * ip + c * io);

        // Rows 2 and 4.
        const double gq = rounded(g * q - h * p);
        const double fq = rounded(f * q - h * o);
        const double fp = rounded(f * p - g * o);
        const double eq = rounded(e * q - h * n);
        const double ep = rounded(e * p - g * n);
        const double eo = rounded(e * o - f * n);
        set(0, 2, b * gq - c * fq + d * fp);
        set(1, 2, -(a * gq - c * eq + d * ep));
        set(2, 2, a * fq - b * eq + d * eo);
        set(3, 2, -(a * fp - b * ep + c * eo));

        // Rows 2 and 3.
        const double gl = rounded(g * l - h * k);
        const double fl = rounded(f * l - h * j);
        const double fk = rounded(f * k - g * j);
        const double el = rounded(e * l - h * i);
        const double ek = rounded(e * k - g * i);
        const double ej = rounded(e * j - f * i);
        set(0, 3, -(b * gl - c * fl + d * fk));
        set(1, 3, a * gl - c * el + d * ek);
        set(2, 3, -(a * fl - b * el + d * ej));
        set(3, 3, a * fk - b * ek + c * ej);
        return result;
    }

    Mat4 Translation(const Vec3& offset)
    {
        Mat4 result = Mat4::Identity();
        result.m[3][0] = offset.x;
        result.m[3][1] = offset.y;
        result.m[3][2] = offset.z;
        return result;
    }

    Mat4 Scale(const Vec3& factors)
    {
        Mat4 result = Mat4::Identity();
        result.m[0][0] = factors.x;
        result.m[1][1] = factors.y;
        result.m[2][2] = factors.z;
        return result;
    }

    Mat4 RotationX(float angle)
    {
        const float cosine = std::cos(angle);
        const float sine = std::sin(angle);
        Mat4 result = Mat4::Identity();
        result.m[1][1] = cosine;
        result.m[1][2] = sine;
        result.m[2][1] = -sine;
        result.m[2][2] = cosine;
        return result;
    }

    Mat4 RotationY(float angle)
    {
        const float cosine = std::cos(angle);
        const float sine = std::sin(angle);
        Mat4 result = Mat4::Identity();
        result.m[0][0] = cosine;
        result.m[0][2] = -sine;
        result.m[2][0] = sine;
        result.m[2][2] = cosine;
        return result;
    }

    Mat4 RotationZ(float angle)
    {
        const float cosine = std::cos(angle);
        const float sine = std::sin(angle);
        Mat4 result = Mat4::Identity();
        result.m[0][0] = cosine;
        result.m[0][1] = sine;
        result.m[1][0] = -sine;
        result.m[1][1] = cosine;
        return result;
    }

    Mat4 Rotation(const Quat& q)
    {
        const float xx = q.x * q.x;
        const float yy = q.y * q.y;
        const float zz = q.z * q.z;
        const float xy = q.x * q.y;
        const float zw = q.z * q.w;
        const float zx = q.z * q.x;
        const float yw = q.y * q.w;
        const float yz = q.y * q.z;
        const float xw = q.x * q.w;
        Mat4 result = Mat4::Identity();
        result.m[0][0] = 1.0f - (2.0f * (yy + zz));
        result.m[0][1] = 2.0f * (xy + zw);
        result.m[0][2] = 2.0f * (zx - yw);
        result.m[1][0] = 2.0f * (xy - zw);
        result.m[1][1] = 1.0f - (2.0f * (zz + xx));
        result.m[1][2] = 2.0f * (yz + xw);
        result.m[2][0] = 2.0f * (zx + yw);
        result.m[2][1] = 2.0f * (yz - xw);
        result.m[2][2] = 1.0f - (2.0f * (yy + xx));
        return result;
    }

    Mat4 LookAt(const Vec3& eye, const Vec3& target, const Vec3& up)
    {
        // In float throughout, unlike Vector.hpp's Dot and Cross: the camera's recorded frames.
        const auto dot = [](const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
        const auto cross = [](const Vec3& a, const Vec3& b) {
            return Vec3(a.y * b.z - b.y * a.z, -(a.x * b.z - b.x * a.z), a.x * b.y - b.x * a.y);
        };
        const auto normalize = [&](const Vec3& v) { return v * (1.0f / std::sqrt(dot(v, v))); };

        const Vec3 back = normalize(eye - target);
        const Vec3 right = normalize(cross(up, back));
        const Vec3 trueUp = cross(back, right);
        const Vec3 axes[3] = {right, trueUp, back};
        Mat4 result = Mat4::Identity();
        for (int column = 0; column < 3; ++column)
        {
            result.m[0][column] = axes[column].x;
            result.m[1][column] = axes[column].y;
            result.m[2][column] = axes[column].z;
            result.m[3][column] = -dot(axes[column], eye);
        }
        return result;
    }

    Mat4 Perspective(float verticalFov, float aspectRatio, float nearPlane, float farPlane)
    {
        const float height = 1.0f / std::tan(verticalFov * 0.5f);
        Mat4 result;
        result.m[0][0] = height / aspectRatio;
        result.m[1][1] = height;
        result.m[2][2] = farPlane / (nearPlane - farPlane);
        result.m[2][3] = -1.0f;
        result.m[3][2] = (nearPlane * farPlane) / (nearPlane - farPlane);
        return result;
    }

    Mat4 Orthographic(float width, float height, float nearPlane, float farPlane)
    {
        Mat4 result;
        result.m[0][0] = 2.0f / width;
        result.m[1][1] = 2.0f / height;
        result.m[2][2] = 1.0f / (nearPlane - farPlane);
        result.m[3][2] = nearPlane / (nearPlane - farPlane);
        result.m[3][3] = 1.0f;
        return result;
    }

    Mat4 OrthographicOffCenter(float left, float right, float bottom, float top, float nearPlane, float farPlane)
    {
        Mat4 result;
        result.m[0][0] = 2.0f / (right - left);
        result.m[1][1] = 2.0f / (top - bottom);
        result.m[2][2] = 1.0f / (nearPlane - farPlane);
        result.m[3][0] = (left + right) / (left - right);
        result.m[3][1] = (top + bottom) / (bottom - top);
        result.m[3][2] = nearPlane / (nearPlane - farPlane);
        result.m[3][3] = 1.0f;
        return result;
    }

    Vec3 TransformPoint(const Vec3& point, const Mat4& matrix)
    {
        const double x = point.x, y = point.y, z = point.z;
        const auto column = [&](int c) {
            return static_cast<float>((x * matrix.m[0][c] + y * matrix.m[1][c]) +
                                      (z * matrix.m[2][c] + matrix.m[3][c]));
        };
        return {column(0), column(1), column(2)};
    }

    Vec3 TransformDirection(const Vec3& direction, const Mat4& matrix)
    {
        const double x = direction.x, y = direction.y, z = direction.z;
        const auto column = [&](int c) {
            return static_cast<float>((x * matrix.m[0][c] + y * matrix.m[1][c]) + z * matrix.m[2][c]);
        };
        return {column(0), column(1), column(2)};
    }

    Vec4 Transform(const Vec4& vector, const Mat4& matrix)
    {
        const double x = vector.x, y = vector.y, z = vector.z, w = vector.w;
        const auto column = [&](int c) {
            return static_cast<float>(x * matrix.m[0][c] + y * matrix.m[1][c] + z * matrix.m[2][c] +
                                      w * matrix.m[3][c]);
        };
        return {column(0), column(1), column(2), column(3)};
    }

    Quat Slerp(const Quat& a, const Quat& b, float amount)
    {
        float cosine = (a.x * b.x) + (a.y * b.y) + (a.z * b.z) + (a.w * b.w);
        float sign = 1.0f;
        if (cosine < 0.0f)
        {
            // The other half of the sphere is the same rotation, nearer.
            sign = -1.0f;
            cosine = -cosine;
        }
        float fromA;
        float fromB;
        if (cosine > 0.999999f)
        {
            // Almost equal: the sine below would divide by zero.
            fromA = 1.0f - amount;
            fromB = amount * sign;
        }
        else
        {
            const float angle = std::acos(cosine);
            const float inverseSine = 1.0f / std::sin(angle);
            fromA = std::sin((1.0f - amount) * angle) * inverseSine;
            fromB = sign * (std::sin(amount * angle) * inverseSine);
        }
        return {(fromA * a.x) + (fromB * b.x), (fromA * a.y) + (fromB * b.y), (fromA * a.z) + (fromB * b.z),
                (fromA * a.w) + (fromB * b.w)};
    }
}
