#pragma once

#include "VecMath.h"
#include "Types.h"

namespace mb {

class Camera {
public:
    Camera() = default;

    const CameraState& getState() const { return state_; }
    void setState(const CameraState& state) { state_ = state; }

    bool isOrthographic() const { return state_.orthographic; }
    void setOrthographic(bool ortho) { state_.orthographic = ortho; }
    bool toggleOrthographic() { state_.orthographic = !state_.orthographic; return state_.orthographic; }

    void setAutoPerspective(bool enabled) { autoPerspective_ = enabled; }
    void setOrbitSensitivity(float s);
    void setInvertOrbitY(bool inv) { invertOrbitY_ = inv; }

    Vec3 getEyePosition() const;
    Vec3 getForward() const;
    Vec3 getRight() const;
    Vec3 getUp() const;

    void orbit(float dx, float dy);
    void pan(float dx, float dy);
    void zoom(float scaleFactor);
    void setPreset(CameraPreset preset);
    void focusOn(const AABB& box);

    Mat4 getViewMatrix() const;
    Mat4 getProjMatrix(float aspect) const;

    Ray screenToRay(float x, float y, float width, float height) const;
    bool projectToScreen(
        const Vec3& worldPos,
        float width,
        float height,
        Vec2& outScreen,
        float* outDepth = nullptr
    ) const;

private:
    CameraState state_{};
    bool autoPerspective_ = true;
    float orbitSensitivity_ = 1.0f;
    bool invertOrbitY_ = false;
};

} // namespace mb
