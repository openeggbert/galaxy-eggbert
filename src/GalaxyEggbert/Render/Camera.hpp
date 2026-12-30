#pragma once

#include <GalaxyEggbert/Math/Matrix.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>

namespace GalaxyEggbert::Render
{
    // Where the world is looked at from. Only the mathematics: what is drawn takes its matrices.
    class Camera
    {
    public:
        // Both must differ (std::invalid_argument).
        void SetLookAt(const Math::Vec3& position, const Math::Vec3& target, const Math::Vec3& up = {0.0f, 1.0f, 0.0f});
        // The vertical angle seen, in radians, and the picture's width divided by its height; nothing
        // nearer than nearPlane or farther than farPlane is drawn. Throws std::invalid_argument.
        void SetPerspective(float fieldOfView, float aspectRatio, float nearPlane, float farPlane);

        [[nodiscard]] const Math::Vec3& Position() const noexcept { return position_; }
        // Unit vectors: into the picture, to its right side and to its top.
        [[nodiscard]] const Math::Vec3& Forward() const noexcept { return forward_; }
        [[nodiscard]] const Math::Vec3& Right() const noexcept { return right_; }
        [[nodiscard]] const Math::Vec3& Up() const noexcept { return up_; }

        [[nodiscard]] float FieldOfView() const noexcept { return fieldOfView_; }
        [[nodiscard]] float AspectRatio() const noexcept { return aspectRatio_; }
        [[nodiscard]] float NearPlane() const noexcept { return nearPlane_; }
        [[nodiscard]] float FarPlane() const noexcept { return farPlane_; }

        [[nodiscard]] const Math::Mat4& View() const noexcept { return view_; }
        [[nodiscard]] const Math::Mat4& Projection() const noexcept { return projection_; }
        [[nodiscard]] Math::Mat4 ViewProjection() const { return view_ * projection_; }

    private:
        Math::Vec3 position_;
        Math::Vec3 forward_{0.0f, 0.0f, -1.0f};
        Math::Vec3 right_{1.0f, 0.0f, 0.0f};
        Math::Vec3 up_{0.0f, 1.0f, 0.0f};
        float fieldOfView_ = 0.785398163f; // 45 degrees
        float aspectRatio_ = 16.0f / 9.0f;
        float nearPlane_ = 0.1f;
        float farPlane_ = 1000.0f;
        Math::Mat4 view_ = Math::Mat4::Identity();
        Math::Mat4 projection_ = Math::Perspective(fieldOfView_, aspectRatio_, nearPlane_, farPlane_);
    };
}
