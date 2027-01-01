#pragma once

#include "VecMath.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace mb {

// Integer values MUST match com.korbelo.app.EngineBridge constants verbatim.
enum class SelectionMode : int32_t {
    OBJECT = 0,
    VERTEX = 1,
    EDGE = 2,
    FACE = 3,
    PAINT = 4,
    SCULPT = 5
};

enum class SculptBrush : int32_t {
    DRAW = 0,
    GRAB = 1,
    SMOOTH = 2,
    INFLATE = 3,
    FLATTEN = 4,
    CREASE = 5,
    CLAY_STRIPS = 6,
    PINCH = 7,
    MASK = 8
};

enum class ShadingMode : int32_t {
    CLAY = 0,
    MATCAP_SILVER = 1,
    MATCAP_CERAMIC = 2,
    FACE_ORIENTATION = 3
};

enum class ToolType : int32_t {
    SELECT = 0,
    MOVE = 1,
    ROTATE = 2,
    SCALE = 3
};

enum class PrimitiveType : int32_t {
    CUBE = 0,
    SPHERE = 1,
    CYLINDER = 2,
    CONE = 3,
    PLANE = 4,
    TORUS = 5
};

enum class GizmoAxis : int32_t {
    NONE = 0,
    X = 1,
    Y = 2,
    Z = 3,
    FREE = 4, // Uniform XYZ scale
    XY = 5,   // Planar X+Y (locks Z)
    XZ = 6,   // Planar X+Z (locks Y — ideal for scaling circles/cylinders!)
    YZ = 7    // Planar Y+Z (locks X)
};

enum class CameraPreset : int32_t {
    PERSP = 0,
    FRONT = 1,
    RIGHT = 2,
    TOP = 3,
    BACK = 4,
    LEFT = 5,
    BOTTOM = 6
};

enum class ModalOpKind : int32_t {
    NONE = 0,
    EXTRUDE = 1,
    INSET = 2,
    BEVEL = 3,
    EXTRUDE_ALONG_NORMALS = 4,
    EXTRUDE_INDIVIDUAL = 5,
    EXTRUDE_SCALE = 6,
    LOOP_CUT = 7
};

enum class PivotMode : int32_t {
    MEDIAN = 0,
    INDIVIDUAL = 1
};

enum class LastOpKind : int32_t {
    NONE = 0,
    SUBDIVIDE = 1,
    TO_SPHERE = 2,
    DECIMATE = 3,
    BRIDGE = 4,
    SMOOTH = 5,
    BEVEL = 6,
    INSET = 7,
    EXTRUDE = 8,
    LOOP_CUT = 9,
    CIRCLE = 10,
    ADD_PRIMITIVE = 11
};

struct EdgeKey {
    uint32_t a = 0;
    uint32_t b = 0;

    EdgeKey() = default;
    EdgeKey(uint32_t v0, uint32_t v1) : a(v0 < v1 ? v0 : v1), b(v0 < v1 ? v1 : v0) {}

    bool operator==(const EdgeKey& o) const { return a == o.a && b == o.b; }
    bool operator<(const EdgeKey& o) const {
        return (a != o.a) ? (a < o.a) : (b < o.b);
    }
};

struct EdgeKeyHash {
    size_t operator()(const EdgeKey& k) const {
        uint64_t combined = (static_cast<uint64_t>(k.a) << 32) | static_cast<uint64_t>(k.b);
        return std::hash<uint64_t>{}(combined);
    }
};

constexpr uint32_t kDefaultClayColorRGBA = 0xC8CDD5FF;

struct Face {
    std::vector<uint32_t> indices;
    uint32_t colorRGBA = kDefaultClayColorRGBA;
    bool selected = false;
    std::vector<Vec2> uvs = {};
};

struct Transform {
    Vec3 position{0.0f, 0.0f, 0.0f};
    Vec3 rotationDeg{0.0f, 0.0f, 0.0f};
    Vec3 scale{1.0f, 1.0f, 1.0f};

    Mat4 toMatrix() const {
        return translate(position) * rotateEulerXYZ(rotationDeg) * mb::scale(scale);
    }
};

// Interleaved vertex layout: 13 floats (52 bytes)
struct RenderVertex {
    float px = 0.0f, py = 0.0f, pz = 0.0f;
    float nx = 0.0f, ny = 1.0f, nz = 0.0f;
    float r = 0.8f, g = 0.8f, b = 0.8f, a = 1.0f;
    float selected = 0.0f;
    float u = 0.0f, v = 0.0f;
};

// Interleaved line layout: 7 floats (28 bytes)
struct LineVertex {
    float px = 0.0f, py = 0.0f, pz = 0.0f;
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
};

// Interleaved point layout: 8 floats (32 bytes)
struct PointVertex {
    float px = 0.0f, py = 0.0f, pz = 0.0f;
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
    float size = 8.0f;
};

struct RenderMeshData {
    std::vector<RenderVertex> triangles;
    std::vector<LineVertex> wireEdges;
    std::vector<PointVertex> vertices;
};

struct CameraState {
    Vec3 target{0.0f, 0.0f, 0.0f};
    float yaw = 0.65f;
    float pitch = 0.45f;
    float distance = 6.5f;
    float fovDeg = 45.0f;
    bool orthographic = false;
};

struct SceneStats {
    uint32_t objectCount = 0;
    uint32_t totalVertices = 0;
    uint32_t totalFaces = 0;
    uint32_t totalTriangles = 0;
    uint32_t selectedCount = 0;
};

struct ExportOptions {
    bool applyMirror = true;
    bool onlyVisible = true;
    bool triangulate = true;
    float scale = 1.0f;
    bool useTextureAtlas = true;
    std::vector<int32_t> selectedObjectIds;
};

} // namespace mb
