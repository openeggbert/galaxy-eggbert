#include <GalaxyEggbert/Render/Camera.hpp>

#include <cmath>
#include <numbers>
#include <stdexcept>

namespace GalaxyEggbert::Render
{
    void Camera::SetLookAt(const Math::Vec3& position, const Math::Vec3& target, const Math::Vec3& up)
    {
        const Math::Vec3 direction = target - position;
        const float distance = Math::LengthSquared(direction);
        if (!std::isfinite(distance) || distance < 1e-12f)
        {
            throw std::invalid_argument("Camera: it cannot look at its own place");
        }
        // Looking straight along `up`, the picture's top points along Z instead.
        Math::Vec3 top = up;
        if (Math::LengthSquared(Math::Cross(direction, up)) == 0.0f)
        {
            top = {0.0f, 0.0f, direction.y > 0.0f ? 1.0f : -1.0f};
        }
        position_ = position;
        forward_ = Math::Normalize(direction);
        right_ = Math::Normalize(Math::Cross(forward_, top));
        up_ = Math::Cross(right_, forward_);
        view_ = Math::LookAt(position, target, top);
    }

    void Camera::SetPerspective(float fieldOfView, float aspectRatio, float nearPlane, float farPlane)
    {
        if (!(fieldOfView > 0.0f && fieldOfView < std::numbers::pi_v<float>) || !(aspectRatio > 0.0f) ||
            !(nearPlane > 0.0f && nearPlane < farPlane) || !std::isfinite(farPlane))
        {
            throw std::invalid_argument("Camera: this cannot be seen");
        }
        fieldOfView_ = fieldOfView;
        aspectRatio_ = aspectRatio;
        nearPlane_ = nearPlane;
        farPlane_ = farPlane;
        projection_ = Math::Perspective(fieldOfView, aspectRatio, nearPlane, farPlane);
    }
}
