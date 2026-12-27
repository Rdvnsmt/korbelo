#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace mb {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kEps = 1e-6f;

inline float degToRad(float d) { return d * (kPi / 180.0f); }
inline float radToDeg(float r) { return r * (180.0f / kPi); }

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    Vec2() = default;
    Vec2(float x_, float y_) : x(x_), y(y_) {}

    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    Vec2 operator/(float s) const { return {x / s, y / s}; }
    Vec2& operator+=(const Vec2& o) { x += o.x; y += o.y; return *this; }
    Vec2& operator-=(const Vec2& o) { x -= o.x; y -= o.y; return *this; }
};

inline float dot(const Vec2& a, const Vec2& b) { return a.x * b.x + a.y * b.y; }
inline float lengthSq(const Vec2& v) { return dot(v, v); }
inline float length(const Vec2& v) { return std::sqrt(lengthSq(v)); }

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    Vec3() = default;
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator*(const Vec3& o) const { return {x * o.x, y * o.y, z * o.z}; }
    Vec3 operator/(float s) const { float inv = (std::fabs(s) > kEps) ? (1.0f / s) : 0.0f; return {x * inv, y * inv, z * inv}; }

    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
    Vec3& operator/=(float s) { float inv = (std::fabs(s) > kEps) ? (1.0f / s) : 0.0f; x *= inv; y *= inv; z *= inv; return *this; }

    float& operator[](int i) { return (i == 0) ? x : (i == 1 ? y : z); }
    float operator[](int i) const { return (i == 0) ? x : (i == 1 ? y : z); }
};

inline Vec3 operator*(float s, const Vec3& v) { return {v.x * s, v.y * s, v.z * s}; }
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}
inline float lengthSq(const Vec3& v) { return dot(v, v); }
inline float length(const Vec3& v) { return std::sqrt(lengthSq(v)); }
inline Vec3 normalize(const Vec3& v) {
    float len = length(v);
    if (len <= kEps) return {0.0f, 0.0f, 0.0f};
    return v * (1.0f / len);
}
inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
inline Vec3 minVec(const Vec3& a, const Vec3& b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
}
inline Vec3 maxVec(const Vec3& a, const Vec3& b) {
    return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
}

struct Vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;

    Vec4() = default;
    Vec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
    Vec4(const Vec3& v, float w_) : x(v.x), y(v.y), z(v.z), w(w_) {}
};

// Column-major 4x4 matrix (OpenGL convention): m[col * 4 + row]
struct Mat4 {
    float m[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };

    static Mat4 identity() { return Mat4{}; }

    float& operator()(int row, int col) { return m[col * 4 + row]; }
    float operator()(int row, int col) const { return m[col * 4 + row]; }

    Mat4 operator*(const Mat4& b) const {
        Mat4 res;
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k) {
                    sum += (*this)(r, k) * b(k, c);
                }
                res(r, c) = sum;
            }
        }
        return res;
    }

    Vec4 operator*(const Vec4& v) const {
        return {
            m[0] * v.x + m[4] * v.y + m[8]  * v.z + m[12] * v.w,
            m[1] * v.x + m[5] * v.y + m[9]  * v.z + m[13] * v.w,
            m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * v.w,
            m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15] * v.w
        };
    }

    const float* data() const { return m; }
    float* data() { return m; }
};

inline Mat4 translate(const Vec3& t) {
    Mat4 r = Mat4::identity();
    r.m[12] = t.x;
    r.m[13] = t.y;
    r.m[14] = t.z;
    return r;
}

inline Mat4 scale(const Vec3& s) {
    Mat4 r = Mat4::identity();
    r.m[0] = s.x;
    r.m[5] = s.y;
    r.m[10] = s.z;
    return r;
}

inline Mat4 rotateX(float rad) {
    Mat4 r = Mat4::identity();
    float c = std::cos(rad), s = std::sin(rad);
    r(1, 1) = c;  r(1, 2) = -s;
    r(2, 1) = s;  r(2, 2) = c;
    return r;
}

inline Mat4 rotateY(float rad) {
    Mat4 r = Mat4::identity();
    float c = std::cos(rad), s = std::sin(rad);
    r(0, 0) = c;  r(0, 2) = s;
    r(2, 0) = -s; r(2, 2) = c;
    return r;
}

inline Mat4 rotateZ(float rad) {
    Mat4 r = Mat4::identity();
    float c = std::cos(rad), s = std::sin(rad);
    r(0, 0) = c;  r(0, 1) = -s;
    r(1, 0) = s;  r(1, 1) = c;
    return r;
}

inline Mat4 rotateEulerXYZ(const Vec3& deg) {
    return rotateZ(degToRad(deg.z)) * rotateY(degToRad(deg.y)) * rotateX(degToRad(deg.x));
}

inline Mat4 perspective(float fovDeg, float aspect, float nearZ, float farZ) {
    Mat4 r{};
    for (float& x : r.m) x = 0.0f;
    float f = 1.0f / std::tan(degToRad(fovDeg) * 0.5f);
    float safeAspect = (aspect > kEps) ? aspect : 1.0f;
    r(0, 0) = f / safeAspect;
    r(1, 1) = f;
    r(2, 2) = (farZ + nearZ) / (nearZ - farZ);
    r(2, 3) = (2.0f * farZ * nearZ) / (nearZ - farZ);
    r(3, 2) = -1.0f;
    return r;
}

inline Mat4 ortho(float left, float right, float bottom, float top, float nearZ, float farZ) {
    Mat4 r = Mat4::identity();
    const float rl = (std::fabs(right - left) > kEps) ? (right - left) : 1.0f;
    const float tb = (std::fabs(top - bottom) > kEps) ? (top - bottom) : 1.0f;
    const float fn = (std::fabs(farZ - nearZ) > kEps) ? (farZ - nearZ) : 1.0f;
    r(0, 0) = 2.0f / rl;
    r(1, 1) = 2.0f / tb;
    r(2, 2) = -2.0f / fn;
    r(0, 3) = -(right + left) / rl;
    r(1, 3) = -(top + bottom) / tb;
    r(2, 3) = -(farZ + nearZ) / fn;
    return r;
}

inline Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& up) {
    Vec3 f = normalize(target - eye);
    Vec3 s = normalize(cross(f, up));
    if (lengthSq(s) <= kEps) {
        s = normalize(cross(f, Vec3{0.0f, 0.0f, 1.0f}));
    }
    Vec3 u = cross(s, f);
    Mat4 r = Mat4::identity();
    r(0, 0) = s.x;  r(0, 1) = s.y;  r(0, 2) = s.z;  r(0, 3) = -dot(s, eye);
    r(1, 0) = u.x;  r(1, 1) = u.y;  r(1, 2) = u.z;  r(1, 3) = -dot(u, eye);
    r(2, 0) = -f.x; r(2, 1) = -f.y; r(2, 2) = -f.z; r(2, 3) = dot(f, eye);
    return r;
}

inline Mat4 transpose(const Mat4& a) {
    Mat4 r;
    for (int c = 0; c < 4; ++c) {
        for (int row = 0; row < 4; ++row) {
            r(row, c) = a(c, row);
        }
    }
    return r;
}

inline Mat4 inverse(const Mat4& mat, bool* outOk = nullptr) {
    const float* m = mat.m;
    float inv[16];

    inv[0] = m[5]  * m[10] * m[15] - m[5]  * m[11] * m[14] - m[9]  * m[6]  * m[15]
           + m[9]  * m[7]  * m[14] + m[13] * m[6]  * m[11] - m[13] * m[7]  * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4]  * m[11] * m[14] + m[8]  * m[6]  * m[15]
           - m[8]  * m[7]  * m[14] - m[12] * m[6]  * m[11] + m[12] * m[7]  * m[10];
    inv[8] = m[4]  * m[9]  * m[15] - m[4]  * m[11] * m[13] - m[8]  * m[5]  * m[15]
           + m[8]  * m[7]  * m[13] + m[12] * m[5]  * m[11] - m[12] * m[7]  * m[9];
    inv[12] = -m[4]* m[9]  * m[14] + m[4]  * m[10] * m[13] + m[8]  * m[5]  * m[14]
            - m[8] * m[6]  * m[13] - m[12] * m[5]  * m[10] + m[12] * m[6]  * m[9];

    inv[1] = -m[1] * m[10] * m[15] + m[1]  * m[11] * m[14] + m[9]  * m[2]  * m[15]
           - m[9]  * m[3]  * m[14] - m[13] * m[2]  * m[11] + m[13] * m[3]  * m[10];
    inv[5] = m[0]  * m[10] * m[15] - m[0]  * m[11] * m[14] - m[8]  * m[2]  * m[15]
           + m[8]  * m[3]  * m[14] + m[12] * m[2]  * m[11] - m[12] * m[3]  * m[10];
    inv[9] = -m[0] * m[9]  * m[15] + m[0]  * m[11] * m[13] + m[8]  * m[1]  * m[15]
           - m[8]  * m[3]  * m[13] - m[12] * m[1]  * m[11] + m[12] * m[3]  * m[9];
    inv[13] = m[0] * m[9]  * m[14] - m[0]  * m[10] * m[13] - m[8]  * m[1]  * m[14]
            + m[8] * m[2]  * m[13] + m[12] * m[1]  * m[10] - m[12] * m[2]  * m[9];

    inv[2] = m[1]  * m[6]  * m[15] - m[1]  * m[7]  * m[14] - m[5]  * m[2]  * m[15]
           + m[5]  * m[3]  * m[14] + m[13] * m[2]  * m[7]  - m[13] * m[3]  * m[6];
    inv[6] = -m[0] * m[6]  * m[15] + m[0]  * m[7]  * m[14] + m[4]  * m[2]  * m[15]
           - m[4]  * m[3]  * m[14] - m[12] * m[2]  * m[7]  + m[12] * m[3]  * m[6];
    inv[10] = m[0] * m[5]  * m[15] - m[0]  * m[7]  * m[13] - m[4]  * m[1]  * m[15]
            + m[4] * m[3]  * m[13] + m[12] * m[1]  * m[7]  - m[12] * m[3]  * m[5];
    inv[14] = -m[0]* m[5]  * m[14] + m[0]  * m[6]  * m[13] + m[4]  * m[1]  * m[14]
            - m[4] * m[2]  * m[13] - m[12] * m[1]  * m[6]  + m[12] * m[2]  * m[5];

    inv[3] = -m[1] * m[6]  * m[11] + m[1]  * m[7]  * m[10] + m[5]  * m[2]  * m[11]
           - m[5]  * m[3]  * m[10] - m[9]  * m[2]  * m[7]  + m[9]  * m[3]  * m[6];
    inv[7] = m[0]  * m[6]  * m[11] - m[0]  * m[7]  * m[10] - m[4]  * m[2]  * m[11]
           + m[4]  * m[3]  * m[10] + m[8]  * m[2]  * m[7]  - m[8]  * m[3]  * m[6];
    inv[11] = -m[0]* m[5]  * m[11] + m[0]  * m[7]  * m[9]  + m[4]  * m[1]  * m[11]
            - m[4] * m[3]  * m[9]  - m[8]  * m[1]  * m[7]  + m[8]  * m[3]  * m[5];
    inv[15] = m[0] * m[5]  * m[10] - m[0]  * m[6]  * m[9]  - m[4]  * m[1]  * m[10]
            + m[4] * m[2]  * m[9]  + m[8]  * m[1]  * m[6]  - m[8]  * m[2]  * m[5];

    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (std::fabs(det) < 1e-12f) {
        if (outOk) *outOk = false;
        return Mat4::identity();
    }
    if (outOk) *outOk = true;
    float invDet = 1.0f / det;
    Mat4 out;
    for (int i = 0; i < 16; ++i) out.m[i] = inv[i] * invDet;
    return out;
}

inline Vec3 transformPoint(const Mat4& mat, const Vec3& p) {
    Vec4 r = mat * Vec4(p, 1.0f);
    if (std::fabs(r.w) > kEps && std::fabs(r.w - 1.0f) > kEps) {
        return {r.x / r.w, r.y / r.w, r.z / r.w};
    }
    return {r.x, r.y, r.z};
}

inline Vec3 transformDir(const Mat4& mat, const Vec3& d) {
    Vec4 r = mat * Vec4(d, 0.0f);
    return {r.x, r.y, r.z};
}

inline Mat4 normalMatrix(const Mat4& model) {
    bool ok = false;
    Mat4 inv = inverse(model, &ok);
    if (!ok) return Mat4::identity();
    return transpose(inv);
}

struct ColorRGBA {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;

    static ColorRGBA fromU32(uint32_t rgba) {
        return {
            static_cast<float>((rgba >> 24) & 0xFF) / 255.0f,
            static_cast<float>((rgba >> 16) & 0xFF) / 255.0f,
            static_cast<float>((rgba >> 8)  & 0xFF) / 255.0f,
            static_cast<float>(rgba & 0xFF) / 255.0f
        };
    }

    uint32_t toU32() const {
        auto clampByte = [](float v) -> uint32_t {
            int i = static_cast<int>(std::round(std::clamp(v, 0.0f, 1.0f) * 255.0f));
            return static_cast<uint32_t>(std::clamp(i, 0, 255));
        };
        return (clampByte(r) << 24) | (clampByte(g) << 16) | (clampByte(b) << 8) | clampByte(a);
    }
};

struct Ray {
    Vec3 origin;
    Vec3 dir; // assumed normalized

    Vec3 at(float t) const { return origin + dir * t; }
};

struct AABB {
    Vec3 min{ std::numeric_limits<float>::max(),  std::numeric_limits<float>::max(),  std::numeric_limits<float>::max()};
    Vec3 max{-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()};

    bool isValid() const {
        return min.x <= max.x && min.y <= max.y && min.z <= max.z;
    }

    void expand(const Vec3& p) {
        min = minVec(min, p);
        max = maxVec(max, p);
    }

    void expand(const AABB& other) {
        if (!other.isValid()) return;
        expand(other.min);
        expand(other.max);
    }

    Vec3 center() const {
        if (!isValid()) return {0.0f, 0.0f, 0.0f};
        return (min + max) * 0.5f;
    }

    Vec3 size() const {
        if (!isValid()) return {0.0f, 0.0f, 0.0f};
        return max - min;
    }

    float radius() const {
        if (!isValid()) return 1.0f;
        return length(size()) * 0.5f;
    }
};

// Moller-Trumbore ray-triangle intersection (double-sided when cullBackface == false)
inline bool rayIntersectsTriangle(
    const Ray& ray,
    const Vec3& v0,
    const Vec3& v1,
    const Vec3& v2,
    float& outT,
    bool cullBackface = false
) {
    Vec3 e1 = v1 - v0;
    Vec3 e2 = v2 - v0;
    Vec3 h = cross(ray.dir, e2);
    float a = dot(e1, h);
    if (cullBackface) {
        if (a < kEps) return false;
    } else {
        if (std::fabs(a) < kEps) return false;
    }
    float f = 1.0f / a;
    Vec3 s = ray.origin - v0;
    float u = f * dot(s, h);
    if (u < 0.0f || u > 1.0f) return false;
    Vec3 q = cross(s, e1);
    float v = f * dot(ray.dir, q);
    if (v < 0.0f || u + v > 1.0f) return false;
    float t = f * dot(e2, q);
    if (t > kEps) {
        outT = t;
        return true;
    }
    return false;
}

inline bool rayIntersectsPlane(
    const Ray& ray,
    const Vec3& planePoint,
    const Vec3& planeNormal,
    float& outT,
    Vec3& outHit
) {
    float denom = dot(planeNormal, ray.dir);
    if (std::fabs(denom) < kEps) return false;
    float t = dot(planePoint - ray.origin, planeNormal) / denom;
    if (t < 0.0f) return false;
    outT = t;
    outHit = ray.at(t);
    return true;
}

inline bool rayIntersectsAABB(const Ray& ray, const AABB& box, float& outTMin) {
    if (!box.isValid()) return false;
    float tmin = -std::numeric_limits<float>::infinity();
    float tmax =  std::numeric_limits<float>::infinity();

    for (int i = 0; i < 3; ++i) {
        if (std::fabs(ray.dir[i]) < kEps) {
            if (ray.origin[i] < box.min[i] || ray.origin[i] > box.max[i]) return false;
        } else {
            float invD = 1.0f / ray.dir[i];
            float t0 = (box.min[i] - ray.origin[i]) * invD;
            float t1 = (box.max[i] - ray.origin[i]) * invD;
            if (t0 > t1) std::swap(t0, t1);
            tmin = std::max(tmin, t0);
            tmax = std::min(tmax, t1);
            if (tmax < tmin) return false;
        }
    }
    if (tmax < 0.0f) return false;
    outTMin = (tmin >= 0.0f) ? tmin : tmax;
    return true;
}

inline float pointToSegmentDist(const Vec2& p, const Vec2& a, const Vec2& b) {
    Vec2 ab = b - a;
    float len2 = lengthSq(ab);
    if (len2 <= kEps) return length(p - a);
    float t = std::clamp(dot(p - a, ab) / len2, 0.0f, 1.0f);
    Vec2 proj = a + ab * t;
    return length(p - proj);
}

inline float rayToSegmentDist(
    const Ray& ray,
    const Vec3& a,
    const Vec3& b,
    float* outRayT = nullptr,
    float* outSegT = nullptr
) {
    Vec3 d1 = ray.dir;
    Vec3 d2 = b - a;
    Vec3 r = ray.origin - a;
    float a11 = dot(d1, d1);
    float e = dot(d2, d2);
    float f = dot(d2, r);
    float s = 0.0f;
    float t = 0.0f;

    if (a11 <= kEps && e <= kEps) {
        s = t = 0.0f;
    } else if (a11 <= kEps) {
        s = 0.0f;
        t = std::clamp(f / e, 0.0f, 1.0f);
    } else {
        float c = dot(d1, r);
        if (e <= kEps) {
            t = 0.0f;
            s = std::max(0.0f, -c / a11);
        } else {
            float b12 = dot(d1, d2);
            float denom = a11 * e - b12 * b12;
            if (denom > kEps) {
                s = std::max(0.0f, (b12 * f - c * e) / denom);
            } else {
                s = 0.0f;
            }
            t = (b12 * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = std::max(0.0f, -c / a11);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = std::max(0.0f, (b12 - c) / a11);
            }
        }
    }

    if (outRayT) *outRayT = s;
    if (outSegT) *outSegT = t;
    Vec3 c1 = ray.origin + d1 * s;
    Vec3 c2 = a + d2 * t;
    return length(c1 - c2);
}

} // namespace mb
