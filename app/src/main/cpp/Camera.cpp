#include "Camera.h"

#include <algorithm>
#include <cmath>

namespace mb {

namespace {
constexpr float kMinPitch = -kPi * 0.5f;
constexpr float kMaxPitch = kPi * 0.5f;
constexpr float kMinDistance = 0.5f;
constexpr float kMaxDistance = 100.0f;
constexpr float kNearPlane = 0.1f;
constexpr float kFarPlane = 300.0f;
constexpr float kOrbitSensitivity = 0.007f;
constexpr float kPanSensitivity = 0.0018f;
} // namespace

Vec3 Camera::getEyePosition() const {
    const float cp = std::cos(state_.pitch);
    const float sp = std::sin(state_.pitch);
    const float cy = std::cos(state_.yaw);
    const float sy = std::sin(state_.yaw);
    const Vec3 offset{cp * sy, sp, cp * cy};
    return state_.target + offset * state_.distance;
}

Vec3 Camera::getForward() const {
    const float cp = std::cos(state_.pitch);
    const float sp = std::sin(state_.pitch);
    const float cy = std::cos(state_.yaw);
    const float sy = std::sin(state_.yaw);
    return Vec3{-cp * sy, -sp, -cp * cy};
}

Vec3 Camera::getRight() const {
    return Vec3{std::cos(state_.yaw), 0.0f, -std::sin(state_.yaw)};
}

Vec3 Camera::getUp() const {
    const float cp = std::cos(state_.pitch);
    const float sp = std::sin(state_.pitch);
    const float cy = std::cos(state_.yaw);
    const float sy = std::sin(state_.yaw);
    return Vec3{-sp * sy, cp, -sp * cy};
}

void Camera::setOrbitSensitivity(float s) {
    orbitSensitivity_ = std::clamp(s, 0.4f, 2.5f);
}

void Camera::orbit(float dx, float dy) {
    if (autoPerspective_ && state_.orthographic && (std::fabs(dx) + std::fabs(dy) > 0.5f)) {
        state_.orthographic = false; // Blender Auto-Perspective on orbit
    }
    const float sens = kOrbitSensitivity * orbitSensitivity_;
    const float dySigned = invertOrbitY_ ? -dy : dy;
    state_.yaw -= dx * sens;
    state_.pitch = std::clamp(state_.pitch + dySigned * sens, kMinPitch, kMaxPitch);
}

void Camera::pan(float dx, float dy) {
    const float scale = state_.distance * kPanSensitivity;
    const Vec3 right = getRight();
    const Vec3 up = getUp();
    state_.target = state_.target - right * (dx * scale) + up * (dy * scale);
}

void Camera::zoom(float scaleFactor) {
    if (scaleFactor <= kEps) return;
    state_.distance = std::clamp(state_.distance / scaleFactor, kMinDistance, kMaxDistance);
}

void Camera::setPreset(CameraPreset preset) {
    switch (preset) {
        case CameraPreset::PERSP:
            state_.yaw = 0.65f;
            state_.pitch = 0.45f;
            state_.distance = 6.5f;
            state_.target = {0.0f, 0.0f, 0.0f};
            state_.orthographic = false;
            break;
        case CameraPreset::FRONT: // Blender Numpad 1
            state_.yaw = 0.0f;
            state_.pitch = 0.0f;
            state_.orthographic = true;
            break;
        case CameraPreset::RIGHT: // Blender Numpad 3
            state_.yaw = kPi * 0.5f;
            state_.pitch = 0.0f;
            state_.orthographic = true;
            break;
        case CameraPreset::TOP: // Blender Numpad 7
            state_.yaw = 0.0f;
            state_.pitch = kMaxPitch;
            state_.orthographic = true;
            break;
        case CameraPreset::BACK: // Blender Ctrl+1
            state_.yaw = kPi;
            state_.pitch = 0.0f;
            state_.orthographic = true;
            break;
        case CameraPreset::LEFT: // Blender Ctrl+3
            state_.yaw = -kPi * 0.5f;
            state_.pitch = 0.0f;
            state_.orthographic = true;
            break;
        case CameraPreset::BOTTOM: // Blender Ctrl+7
            state_.yaw = 0.0f;
            state_.pitch = kMinPitch;
            state_.orthographic = true;
            break;
    }
}

void Camera::focusOn(const AABB& box) {
    if (!box.isValid()) {
        state_.target = {0.0f, 0.0f, 0.0f};
        state_.distance = 6.5f;
        return;
    }
    state_.target = box.center();
    const float radius = std::max(box.radius(), 0.25f);
    const float halfFovRad = degToRad(state_.fovDeg) * 0.5f;
    const float sinHalf = std::max(std::sin(halfFovRad), 0.1f);
    const float dist = (radius / sinHalf) * 1.4f;
    state_.distance = std::clamp(dist, kMinDistance, kMaxDistance);
}

Mat4 Camera::getViewMatrix() const {
    return lookAt(getEyePosition(), state_.target, getUp());
}

Mat4 Camera::getProjMatrix(float aspect) const {
    const float safeAspect = (aspect > kEps) ? aspect : 1.0f;
    if (state_.orthographic) {
        const float halfH = std::max(state_.distance * std::tan(degToRad(state_.fovDeg) * 0.5f), 0.1f);
        const float halfW = halfH * safeAspect;
        return ortho(-halfW, halfW, -halfH, halfH, -500.0f, 500.0f);
    }
    return perspective(state_.fovDeg, safeAspect, kNearPlane, kFarPlane);
}

Ray Camera::screenToRay(float x, float y, float width, float height) const {
    const float safeW = (width > 1.0f) ? width : 1.0f;
    const float safeH = (height > 1.0f) ? height : 1.0f;
    const float ndcX = (2.0f * x / safeW) - 1.0f;
    const float ndcY = 1.0f - (2.0f * y / safeH);

    const Mat4 vp = getProjMatrix(safeW / safeH) * getViewMatrix();
    bool ok = false;
    const Mat4 invVP = inverse(vp, &ok);
    if (!ok) {
        return Ray{getEyePosition(), getForward()};
    }

    const Vec4 nearClip{ndcX, ndcY, -1.0f, 1.0f};
    const Vec4 farClip{ndcX, ndcY, 1.0f, 1.0f};
    const Vec4 nearW = invVP * nearClip;
    const Vec4 farW = invVP * farClip;

    const float nearInvW = (std::fabs(nearW.w) > kEps) ? (1.0f / nearW.w) : 1.0f;
    const float farInvW = (std::fabs(farW.w) > kEps) ? (1.0f / farW.w) : 1.0f;

    const Vec3 nearPt{nearW.x * nearInvW, nearW.y * nearInvW, nearW.z * nearInvW};
    const Vec3 farPt{farW.x * farInvW, farW.y * farInvW, farW.z * farInvW};
    const Vec3 dir = normalize(farPt - nearPt);
    return Ray{nearPt, (lengthSq(dir) > kEps) ? dir : getForward()};
}

bool Camera::projectToScreen(
    const Vec3& worldPos,
    float width,
    float height,
    Vec2& outScreen,
    float* outDepth
) const {
    const float safeW = (width > 1.0f) ? width : 1.0f;
    const float safeH = (height > 1.0f) ? height : 1.0f;
    const Mat4 vp = getProjMatrix(safeW / safeH) * getViewMatrix();
    const Vec4 clip = vp * Vec4(worldPos, 1.0f);
    if (clip.w <= kEps) {
        return false;
    }
    const float invW = 1.0f / clip.w;
    const float ndcX = clip.x * invW;
    const float ndcY = clip.y * invW;
    const float ndcZ = clip.z * invW;

    outScreen.x = (ndcX * 0.5f + 0.5f) * safeW;
    outScreen.y = (0.5f - ndcY * 0.5f) * safeH;
    if (outDepth) {
        *outDepth = ndcZ;
    }
    return ndcZ >= -1.0f && ndcZ <= 1.0f;
}

} // namespace mb
