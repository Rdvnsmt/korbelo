#include "Engine.h"

#include "Exporter.h"
#include "Importer.h"
#include "ProjectIO.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace mb {

namespace {

constexpr float kVertexPickRadiusPx = 32.0f;
constexpr float kEdgePickRadiusPx = 24.0f;

Vec3 rotateAroundAxis(const Vec3& v, const Vec3& axis, float rad) {
    const Vec3 k = normalize(axis);
    if (lengthSq(k) <= kEps) return v;
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    return v * c + cross(k, v) * s + k * (dot(k, v) * (1.0f - c));
}

bool computeRotationAngleDelta(
    const Vec3& origin,
    const Vec3& axisDir,
    const Vec3& startHit,
    const Vec3& curHit,
    float& outRad
) {
    Vec3 v0 = startHit - origin;
    Vec3 v1 = curHit - origin;
    v0 = v0 - axisDir * dot(v0, axisDir);
    v1 = v1 - axisDir * dot(v1, axisDir);
    const float l0 = lengthSq(v0);
    const float l1 = lengthSq(v1);
    if (l0 < kEps || l1 < kEps) return false;
    v0 = v0 * (1.0f / std::sqrt(l0));
    v1 = v1 * (1.0f / std::sqrt(l1));
    const float sinA = dot(cross(v0, v1), axisDir);
    const float cosA = std::clamp(dot(v0, v1), -1.0f, 1.0f);
    outRad = std::atan2(sinA, cosA);
    return true;
}

} // namespace

Engine::Engine() {
    if (scene_.getObjects().empty()) {
        scene_.addPrimitive(PrimitiveType::CUBE);
    }
}

void Engine::onSurfaceCreated() {
    std::lock_guard<std::mutex> lock(mutex_);
    renderer_.onSurfaceCreated();
}

void Engine::onSurfaceChanged(int width, int height) {
    std::lock_guard<std::mutex> lock(mutex_);
    width_ = (width > 1) ? width : 1;
    height_ = (height > 1) ? height : 1;
    renderer_.onSurfaceChanged(width_, height_);
}

void Engine::render() {
    std::lock_guard<std::mutex> lock(mutex_);

    GizmoRenderState gizmo{};
    if (modalKind_ == ModalOpKind::NONE && tool_ != ToolType::SELECT &&
        selectionMode_ != SelectionMode::PAINT && selectionMode_ != SelectionMode::SCULPT) {
        const SceneObject* active = scene_.getActiveObject();
        Vec3 origin{};
        Vec3 localPivot{};
        if (active && active->visible && computeGizmoOrigin(active, origin, localPivot)) {
            gizmo.visible = true;
            gizmo.tool = tool_;
            gizmo.origin = origin;
            gizmo.activeAxis = (dragKind_ == DragKind::GIZMO) ? dragAxis_ : hoveredAxis_;
            gizmo.scale = std::max(camera_.getState().distance * 0.16f, 0.25f);
            gizmo.camRight = camera_.getRight();
            gizmo.camUp = camera_.getUp();
        }
    }

    const SelectionMode renderMode = (modalKind_ == ModalOpKind::LOOP_CUT) ? SelectionMode::EDGE : selectionMode_;
    const SculptCursorState cursor = (selectionMode_ == SelectionMode::SCULPT) ? sculptCursor_ : SculptCursorState{};
    renderer_.render(scene_, camera_, renderMode, showWireframe_, xrayMode_, gizmo, showGrid_, cursor, shadingMode_, refImage_);
}

Vec3 Engine::axisVector(GizmoAxis axis) {
    switch (axis) {
        case GizmoAxis::X: return {1.0f, 0.0f, 0.0f};
        case GizmoAxis::Y: return {0.0f, 1.0f, 0.0f};
        case GizmoAxis::Z: return {0.0f, 0.0f, 1.0f};
        default: return {0.0f, 0.0f, 0.0f};
    }
}

bool Engine::computeGizmoOrigin(const SceneObject* obj, Vec3& outOrigin, Vec3& outLocalPivot) const {
    if (!obj) return false;

    if (selectionMode_ == SelectionMode::OBJECT || selectionMode_ == SelectionMode::PAINT ||
        selectionMode_ == SelectionMode::SCULPT) {
        outLocalPivot = {0.0f, 0.0f, 0.0f};
        outOrigin = obj->transform.position;
        return true;
    }

    const auto selVerts = obj->mesh.getSelectedVertexIndices(selectionMode_);
    if (selVerts.empty()) return false;

    Vec3 sum{0.0f, 0.0f, 0.0f};
    size_t count = 0;
    for (uint32_t idx : selVerts) {
        if (idx < obj->mesh.vertices.size()) {
            sum += obj->mesh.vertices[idx];
            ++count;
        }
    }
    if (count == 0) return false;

    outLocalPivot = sum / static_cast<float>(count);
    outOrigin = transformPoint(obj->transform.toMatrix(), outLocalPivot);
    return true;
}

GizmoAxis Engine::hitTestGizmo(const Ray& ray, const Vec3& origin, float gizmoScale) const {
    GizmoAxis bestAxis = GizmoAxis::NONE;
    float bestDist = std::numeric_limits<float>::max();

    const GizmoAxis axes[3] = {GizmoAxis::X, GizmoAxis::Y, GizmoAxis::Z};

    if (tool_ == ToolType::ROTATE) {
        const float radius = gizmoScale * 0.85f;
        const float threshold = gizmoScale * 0.16f;
        const int segments = 24;

        for (GizmoAxis axis : axes) {
            Vec3 u{}, v{};
            if (axis == GizmoAxis::X) { u = {0.0f, 1.0f, 0.0f}; v = {0.0f, 0.0f, 1.0f}; }
            else if (axis == GizmoAxis::Y) { u = {0.0f, 0.0f, 1.0f}; v = {1.0f, 0.0f, 0.0f}; }
            else { u = {1.0f, 0.0f, 0.0f}; v = {0.0f, 1.0f, 0.0f}; }

            for (int i = 0; i < segments; ++i) {
                const float a0 = kTwoPi * static_cast<float>(i) / static_cast<float>(segments);
                const float a1 = kTwoPi * static_cast<float>(i + 1) / static_cast<float>(segments);
                const Vec3 p0 = origin + (u * std::cos(a0) + v * std::sin(a0)) * radius;
                const Vec3 p1 = origin + (u * std::cos(a1) + v * std::sin(a1)) * radius;
                const float d = rayToSegmentDist(ray, p0, p1);
                if (d < threshold && d < bestDist) {
                    bestDist = d;
                    bestAxis = axis;
                }
            }
        }
    } else {
        // 1. Center uniform scale ring (SCALE mode only)
        if (tool_ == ToolType::SCALE) {
            const Vec3 camNormal = -camera_.getForward();
            float t = 0.0f;
            Vec3 hit{};
            if (rayIntersectsPlane(ray, origin, camNormal, t, hit)) {
                if (length(hit - origin) <= gizmoScale * 0.26f) {
                    return GizmoAxis::FREE;
                }
            }
        }

        // 2. Planar 2-axis handles: XY, XZ, YZ (for both SCALE and MOVE)
        struct PlaneDef {
            GizmoAxis axis;
            Vec3 normal;
            Vec3 u;
            Vec3 v;
        };
        const PlaneDef planes[3] = {
            {GizmoAxis::XY, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
            {GizmoAxis::XZ, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
            {GizmoAxis::YZ, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}
        };
        const float pMin = gizmoScale * 0.24f;
        const float pMax = gizmoScale * 0.64f;
        float bestPlaneT = std::numeric_limits<float>::max();
        GizmoAxis bestPlaneAxis = GizmoAxis::NONE;

        for (const auto& pd : planes) {
            float t = 0.0f;
            Vec3 hit{};
            if (!rayIntersectsPlane(ray, origin, pd.normal, t, hit)) continue;
            const Vec3 rel = hit - origin;
            const float cu = dot(rel, pd.u);
            const float cv = dot(rel, pd.v);
            if (cu >= pMin && cu <= pMax && cv >= pMin && cv <= pMax) {
                if (t < bestPlaneT) {
                    bestPlaneT = t;
                    bestPlaneAxis = pd.axis;
                }
            }
        }
        if (bestPlaneAxis != GizmoAxis::NONE) {
            return bestPlaneAxis;
        }

        // 3. Single axes fallback: X, Y, Z
        const float threshold = gizmoScale * 0.22f;
        for (GizmoAxis axis : axes) {
            const Vec3 tip = origin + axisVector(axis) * gizmoScale;
            const float d = rayToSegmentDist(ray, origin, tip);
            if (d < threshold && d < bestDist) {
                bestDist = d;
                bestAxis = axis;
            }
        }
    }

    return bestAxis;
}

bool Engine::raycastFaceOnMesh(
    const EditableMesh& mesh,
    const Mat4& model,
    const Ray& worldRay,
    size_t& outFaceIndex,
    float& outWorldDist,
    Vec3* outLocalHit
) const {
    bool ok = false;
    const Mat4 invModel = inverse(model, &ok);
    if (!ok) return false;

    const Vec3 localOrigin = transformPoint(invModel, worldRay.origin);
    const Vec3 localDir = normalize(transformDir(invModel, worldRay.dir));
    if (lengthSq(localDir) <= kEps) return false;

    const Ray localRay{localOrigin, localDir};

    // Fast AABB rejection
    const AABB box = mesh.computeAABB();
    if (!box.isValid()) return false;
    float boxT = 0.0f;
    if (!rayIntersectsAABB(localRay, box, boxT)) return false;

    bool hitAny = false;
    float bestWorldDist = std::numeric_limits<float>::max();
    size_t bestFace = 0;
    Vec3 bestLocalHit{0.0f, 0.0f, 0.0f};

    const size_t vertCount = mesh.vertices.size();
    for (size_t fi = 0; fi < mesh.faces.size(); ++fi) {
        const auto& idx = mesh.faces[fi].indices;
        if (idx.size() < 3) continue;
        const uint32_t i0 = idx[0];
        if (i0 >= vertCount) continue;
        const Vec3& v0 = mesh.vertices[i0];
        for (size_t i = 1; i + 1 < idx.size(); ++i) {
            const uint32_t i1 = idx[i];
            const uint32_t i2 = idx[i + 1];
            if (i1 >= vertCount || i2 >= vertCount) continue;
            const Vec3& v1 = mesh.vertices[i1];
            const Vec3& v2 = mesh.vertices[i2];
            float t = 0.0f;
            if (rayIntersectsTriangle(localRay, v0, v1, v2, t, false)) {
                const Vec3 localHit = localRay.at(t);
                const Vec3 worldHit = transformPoint(model, localHit);
                const float worldDist = length(worldHit - worldRay.origin);
                if (worldDist < bestWorldDist) {
                    bestWorldDist = worldDist;
                    bestFace = fi;
                    bestLocalHit = localHit;
                    hitAny = true;
                }
            }
        }
    }

    if (hitAny) {
        outFaceIndex = bestFace;
        outWorldDist = bestWorldDist;
        if (outLocalHit) {
            *outLocalHit = bestLocalHit;
        }
    }
    return hitAny;
}

bool Engine::raycastFace(
    const SceneObject& obj,
    const Ray& worldRay,
    size_t& outFaceIndex,
    float& outWorldDist
) const {
    return raycastFaceOnMesh(obj.mesh, obj.transform.toMatrix(), worldRay, outFaceIndex, outWorldDist, nullptr);
}

bool Engine::pickObject(const Ray& worldRay, int32_t& outObjId, size_t& outFaceIndex) const {
    bool found = false;
    float bestDist = std::numeric_limits<float>::max();
    int32_t bestId = -1;
    size_t bestFace = 0;

    for (const auto& obj : scene_.getObjects()) {
        if (!obj.visible) continue;
        size_t fi = 0;
        float dist = 0.0f;
        if (raycastFace(obj, worldRay, fi, dist) && dist < bestDist) {
            bestDist = dist;
            bestId = obj.id;
            bestFace = fi;
            found = true;
        }
    }

    if (found) {
        outObjId = bestId;
        outFaceIndex = bestFace;
    }
    return found;
}

bool Engine::pickPaintTarget(const Ray& worldRay, int32_t& outObjId, size_t& outFaceIndex) const {
    // Prefer active object if hit
    const SceneObject* active = scene_.getActiveObject();
    if (active && active->visible) {
        size_t fi = 0;
        float dist = 0.0f;
        if (raycastFace(*active, worldRay, fi, dist)) {
            outObjId = active->id;
            outFaceIndex = fi;
            return true;
        }
    }
    return pickObject(worldRay, outObjId, outFaceIndex);
}

bool Engine::pickVertexScreen(
    const SceneObject& obj,
    float x,
    float y,
    float radiusPx,
    size_t& outVertIndex
) const {
    const Mat4 model = obj.transform.toMatrix();
    const Vec2 cursor{x, y};
    float bestDist = radiusPx;
    float bestDepth = std::numeric_limits<float>::max();
    bool found = false;
    size_t bestIdx = 0;

    for (size_t i = 0; i < obj.mesh.vertices.size(); ++i) {
        const Vec3 wp = transformPoint(model, obj.mesh.vertices[i]);
        Vec2 sp{};
        float depth = 0.0f;
        if (!camera_.projectToScreen(wp, static_cast<float>(width_), static_cast<float>(height_), sp, &depth)) {
            continue;
        }
        const float d = length(sp - cursor);
        if (d <= bestDist) {
            if (!found || d + 2.0f < bestDist || (std::fabs(d - bestDist) <= 2.0f && depth < bestDepth)) {
                bestDist = d;
                bestDepth = depth;
                bestIdx = i;
                found = true;
            }
        }
    }

    if (found) {
        outVertIndex = bestIdx;
    }
    return found;
}

bool Engine::pickEdgeScreen(
    const SceneObject& obj,
    float x,
    float y,
    float radiusPx,
    EdgeKey& outEdge
) const {
    return pickEdgeScreenOnMesh(obj.mesh, obj.transform.toMatrix(), x, y, radiusPx, outEdge, nullptr);
}

bool Engine::pickEdgeScreenOnMesh(
    const EditableMesh& mesh,
    const Mat4& model,
    float x,
    float y,
    float radiusPx,
    EdgeKey& outEdge,
    float* outSlideT
) const {
    const Vec2 cursor{x, y};
    const auto edges = mesh.getUniqueEdges();
    float bestDist = radiusPx;
    float bestDepth = std::numeric_limits<float>::max();
    bool found = false;
    EdgeKey bestEdge{};
    Vec2 bestA{}, bestB{};

    for (const auto& e : edges) {
        if (e.a >= mesh.vertices.size() || e.b >= mesh.vertices.size()) continue;
        Vec2 sa{}, sb{};
        float da = 0.0f, db = 0.0f;
        if (!camera_.projectToScreen(transformPoint(model, mesh.vertices[e.a]), static_cast<float>(width_), static_cast<float>(height_), sa, &da)) {
            continue;
        }
        if (!camera_.projectToScreen(transformPoint(model, mesh.vertices[e.b]), static_cast<float>(width_), static_cast<float>(height_), sb, &db)) {
            continue;
        }
        const float d = pointToSegmentDist(cursor, sa, sb);
        const float edgeDepth = 0.5f * (da + db);
        if (d <= bestDist) {
            if (!found || d + 4.0f < bestDist || (std::fabs(d - bestDist) <= 4.0f && edgeDepth < bestDepth)) {
                bestDist = d;
                bestDepth = edgeDepth;
                bestEdge = e;
                bestA = sa;
                bestB = sb;
                found = true;
            }
        }
    }

    if (found) {
        outEdge = bestEdge;
        if (outSlideT) {
            const Vec2 ab = bestB - bestA;
            const float abLenSq = lengthSq(ab);
            float t = (abLenSq > kEps) ? std::clamp(dot(cursor - bestA, ab) / abLenSq, 0.05f, 0.95f) : 0.5f;
            if (std::fabs(t - 0.50f) < 0.045f) t = 0.50f;
            *outSlideT = t;
        }
    }
    return found;
}

bool Engine::pickLoopCutEdgeOnMesh(
    const EditableMesh& mesh,
    const Mat4& model,
    float x,
    float y,
    float fallbackRadiusPx,
    EdgeKey& outEdge
) const {
    const Vec2 cursor{x, y};
    const float fw = static_cast<float>(width_);
    const float fh = static_cast<float>(height_);
    const Ray worldRay = camera_.screenToRay(x, y, fw, fh);

    // 1. Front-most face raycast first (matches Blender Loop Cut UX)
    size_t hitFace = 0;
    float hitDist = 0.0f;
    Vec3 localHit{0.0f, 0.0f, 0.0f};
    if (raycastFaceOnMesh(mesh, model, worldRay, hitFace, hitDist, &localHit)) {
        const auto& idx = mesh.faces[hitFace].indices;
        if (idx.size() == 4) {
            bool foundScreen = false;
            float bestScreenDist = std::numeric_limits<float>::max();
            EdgeKey bestScreenEdge{};

            bool foundLocal = false;
            float bestLocalDist = std::numeric_limits<float>::max();
            EdgeKey bestLocalEdge{};

            for (int i = 0; i < 4; ++i) {
                const uint32_t va = idx[i];
                const uint32_t vb = idx[(i + 1) % 4];
                if (va >= mesh.vertices.size() || vb >= mesh.vertices.size() || va == vb) continue;

                const EdgeKey ek(va, vb);
                const Vec3& la = mesh.vertices[va];
                const Vec3& lb = mesh.vertices[vb];

                // 3D fallback distance
                const Vec3 lab = lb - la;
                const float labLenSq = lengthSq(lab);
                const float lt = (labLenSq > kEps) ? std::clamp(dot(localHit - la, lab) / labLenSq, 0.0f, 1.0f) : 0.5f;
                const float ld = length(localHit - (la + lab * lt));
                if (ld < bestLocalDist) {
                    bestLocalDist = ld;
                    bestLocalEdge = ek;
                    foundLocal = true;
                }

                // Preferred 2D screen distance on the hit quad
                Vec2 sa{}, sb{};
                if (camera_.projectToScreen(transformPoint(model, la), fw, fh, sa) &&
                    camera_.projectToScreen(transformPoint(model, lb), fw, fh, sb)) {
                    const float sd = pointToSegmentDist(cursor, sa, sb);
                    if (sd < bestScreenDist) {
                        bestScreenDist = sd;
                        bestScreenEdge = ek;
                        foundScreen = true;
                    }
                }
            }

            if (foundScreen) {
                outEdge = bestScreenEdge;
                return true;
            }
            if (foundLocal) {
                outEdge = bestLocalEdge;
                return true;
            }
        }
    }

    // 2. Fallback: nearest visible edge belonging to at least one quad face
    std::map<EdgeKey, std::vector<size_t>> quadEdgeFaces;
    for (size_t fi = 0; fi < mesh.faces.size(); ++fi) {
        const auto& idx = mesh.faces[fi].indices;
        if (idx.size() != 4) continue;
        for (int i = 0; i < 4; ++i) {
            const uint32_t va = idx[i];
            const uint32_t vb = idx[(i + 1) % 4];
            if (va < mesh.vertices.size() && vb < mesh.vertices.size() && va != vb) {
                quadEdgeFaces[EdgeKey(va, vb)].push_back(fi);
            }
        }
    }
    if (quadEdgeFaces.empty()) return false;

    const Vec3 camPos = camera_.getEyePosition();
    const Mat4 nmat = normalMatrix(model);

    bool found = false;
    float bestDist = fallbackRadiusPx;
    float bestDepth = std::numeric_limits<float>::max();
    EdgeKey bestEdge{};

    for (const auto& kv : quadEdgeFaces) {
        const EdgeKey& e = kv.first;
        const Vec3 wA = transformPoint(model, mesh.vertices[e.a]);
        const Vec3 wB = transformPoint(model, mesh.vertices[e.b]);

        Vec2 sa{}, sb{};
        float da = 0.0f, db = 0.0f;
        if (!camera_.projectToScreen(wA, fw, fh, sa, &da)) continue;
        if (!camera_.projectToScreen(wB, fw, fh, sb, &db)) continue;

        const float d = pointToSegmentDist(cursor, sa, sb);
        if (d > fallbackRadiusPx) continue;

        if (!xrayMode_) {
            bool anyFrontFacing = false;
            for (size_t fi : kv.second) {
                const Vec3 ln = mesh.computeFaceNormal(fi);
                const Vec3 wn = normalize(transformDir(nmat, ln));
                const Vec3 wc = transformPoint(model, mesh.computeFaceCentroid(fi));
                if (dot(wn, camPos - wc) >= -0.05f) {
                    anyFrontFacing = true;
                    break;
                }
            }
            if (!anyFrontFacing) continue;

            const Vec3 midWorld = (wA + wB) * 0.5f;
            const Vec3 toMid = midWorld - camPos;
            const float midDist = length(toMid);
            if (midDist > 0.05f) {
                const Ray occRay{camPos, toMid / midDist};
                size_t occFace = 0;
                float occDist = 0.0f;
                if (raycastFaceOnMesh(mesh, model, occRay, occFace, occDist, nullptr) && occDist < midDist - 0.03f) {
                    continue;
                }
            }
        }

        const float edgeDepth = 0.5f * (da + db);
        if (!found || d + 4.0f < bestDist || (std::fabs(d - bestDist) <= 4.0f && edgeDepth < bestDepth)) {
            bestDist = d;
            bestDepth = edgeDepth;
            bestEdge = e;
            found = true;
        }
    }

    if (found) {
        outEdge = bestEdge;
    }
    return found;
}

void Engine::pickVerticesScreenAll(
    const SceneObject& obj,
    float x,
    float y,
    float radiusPx,
    std::vector<size_t>& outVerts
) const {
    outVerts.clear();
    const Mat4 model = obj.transform.toMatrix();
    const Vec2 cursor{x, y};
    for (size_t i = 0; i < obj.mesh.vertices.size(); ++i) {
        const Vec3 wp = transformPoint(model, obj.mesh.vertices[i]);
        Vec2 sp{};
        if (!camera_.projectToScreen(wp, static_cast<float>(width_), static_cast<float>(height_), sp)) {
            continue;
        }
        if (length(sp - cursor) <= radiusPx) {
            outVerts.push_back(i);
        }
    }
}

void Engine::pickEdgesScreenAll(
    const SceneObject& obj,
    float x,
    float y,
    float radiusPx,
    std::vector<EdgeKey>& outEdges
) const {
    outEdges.clear();
    const Mat4 model = obj.transform.toMatrix();
    const Vec2 cursor{x, y};
    for (const auto& e : obj.mesh.getUniqueEdges()) {
        if (e.a >= obj.mesh.vertices.size() || e.b >= obj.mesh.vertices.size()) continue;
        Vec2 sa{}, sb{};
        if (!camera_.projectToScreen(transformPoint(model, obj.mesh.vertices[e.a]), static_cast<float>(width_), static_cast<float>(height_), sa)) {
            continue;
        }
        if (!camera_.projectToScreen(transformPoint(model, obj.mesh.vertices[e.b]), static_cast<float>(width_), static_cast<float>(height_), sb)) {
            continue;
        }
        if (pointToSegmentDist(cursor, sa, sb) <= radiusPx) {
            outEdges.push_back(e);
        }
    }
}

void Engine::raycastFacesAll(
    const SceneObject& obj,
    const Ray& worldRay,
    std::vector<size_t>& outFaces
) const {
    outFaces.clear();
    const Mat4 model = obj.transform.toMatrix();
    bool ok = false;
    const Mat4 invModel = inverse(model, &ok);
    if (!ok) return;

    const Vec3 localOrigin = transformPoint(invModel, worldRay.origin);
    const Vec3 localDir = normalize(transformDir(invModel, worldRay.dir));
    if (lengthSq(localDir) <= kEps) return;
    const Ray localRay{localOrigin, localDir};

    const AABB box = obj.mesh.computeAABB();
    if (!box.isValid()) return;
    float boxT = 0.0f;
    if (!rayIntersectsAABB(localRay, box, boxT)) return;

    const size_t vertCount = obj.mesh.vertices.size();
    for (size_t fi = 0; fi < obj.mesh.faces.size(); ++fi) {
        const auto& idx = obj.mesh.faces[fi].indices;
        if (idx.size() < 3) continue;
        const uint32_t i0 = idx[0];
        if (i0 >= vertCount) continue;
        const Vec3& v0 = obj.mesh.vertices[i0];
        for (size_t i = 1; i + 1 < idx.size(); ++i) {
            const uint32_t i1 = idx[i];
            const uint32_t i2 = idx[i + 1];
            if (i1 >= vertCount || i2 >= vertCount) continue;
            float t = 0.0f;
            if (rayIntersectsTriangle(localRay, v0, obj.mesh.vertices[i1], obj.mesh.vertices[i2], t, false)) {
                outFaces.push_back(fi);
                break;
            }
        }
    }
}

void Engine::applyPaintAt(float x, float y, bool pushUndoIfNeeded) {
    const Ray ray = camera_.screenToRay(x, y, static_cast<float>(width_), static_cast<float>(height_));
    int32_t objId = -1;
    size_t faceIdx = 0;
    if (!pickPaintTarget(ray, objId, faceIdx)) return;

    SceneObject* obj = scene_.findObject(objId);
    if (!obj) return;

    if (pushUndoIfNeeded && !dragPushedUndo_) {
        scene_.pushUndo();
        dragPushedUndo_ = true;
    }
    obj->mesh.paintFace(faceIdx, paintColorRGBA_, obj->mirrorX);
}

void Engine::applyBrushSelectAt(float x, float y) {
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return;
    active->mesh.ensureSelectionArrays();

    const Ray ray = camera_.screenToRay(x, y, static_cast<float>(width_), static_cast<float>(height_));
    if (selectionMode_ == SelectionMode::VERTEX) {
        if (xrayMode_) {
            std::vector<size_t> hits;
            pickVerticesScreenAll(*active, x, y, kVertexPickRadiusPx, hits);
            bool changed = false;
            for (size_t vi : hits) {
                if (!active->mesh.selectedVertices[vi]) {
                    active->mesh.selectedVertices[vi] = true;
                    changed = true;
                }
            }
            if (changed) active->mesh.markDirty();
        } else {
            size_t vIdx = 0;
            if (pickVertexScreen(*active, x, y, kVertexPickRadiusPx, vIdx)) {
                if (!active->mesh.selectedVertices[vIdx]) {
                    active->mesh.selectedVertices[vIdx] = true;
                    active->mesh.markDirty();
                }
            }
        }
    } else if (selectionMode_ == SelectionMode::EDGE) {
        if (xrayMode_) {
            std::vector<EdgeKey> hits;
            pickEdgesScreenAll(*active, x, y, kEdgePickRadiusPx, hits);
            bool changed = false;
            for (const EdgeKey& e : hits) {
                if (active->mesh.selectedEdges.insert(e).second) {
                    changed = true;
                }
            }
            if (changed) active->mesh.markDirty();
        } else {
            EdgeKey edge{};
            if (pickEdgeScreen(*active, x, y, kEdgePickRadiusPx, edge)) {
                if (active->mesh.selectedEdges.insert(edge).second) {
                    active->mesh.markDirty();
                }
            }
        }
    } else if (selectionMode_ == SelectionMode::FACE) {
        if (xrayMode_) {
            std::vector<size_t> hits;
            raycastFacesAll(*active, ray, hits);
            bool changed = false;
            for (size_t fi : hits) {
                if (!active->mesh.faces[fi].selected) {
                    active->mesh.faces[fi].selected = true;
                    changed = true;
                }
            }
            if (changed) active->mesh.markDirty();
        } else {
            size_t fIdx = 0;
            float dist = 0.0f;
            if (raycastFace(*active, ray, fIdx, dist)) {
                if (!active->mesh.faces[fIdx].selected) {
                    active->mesh.faces[fIdx].selected = true;
                    active->mesh.markDirty();
                }
            }
        }
    }
}

bool Engine::isWorldPointVisible(
    const SceneObject& obj,
    const Vec3& worldPt,
    float screenX,
    float screenY
) const {
    if (xrayMode_) return true;
    const Ray ray = camera_.screenToRay(screenX, screenY, static_cast<float>(width_), static_cast<float>(height_));
    const float targetDist = length(worldPt - ray.origin);
    size_t hitFace = 0;
    float hitDist = 0.0f;
    if (!raycastFace(obj, ray, hitFace, hitDist)) return true;
    return hitDist >= (targetDist - 0.04f);
}

void Engine::boxSelect(float x0, float y0, float x1, float y1, bool multiSelect) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) return;
    if (selectionMode_ == SelectionMode::PAINT) return;

    const float minX = std::min(x0, x1);
    const float maxX = std::max(x0, x1);
    const float minY = std::min(y0, y1);
    const float maxY = std::max(y0, y1);
    const float wf = static_cast<float>(width_);
    const float hf = static_cast<float>(height_);

    auto insideBox = [&](const Vec2& p) -> bool {
        return p.x >= minX && p.x <= maxX && p.y >= minY && p.y <= maxY;
    };

    if (selectionMode_ == SelectionMode::OBJECT) {
        int32_t bestId = -1;
        float bestDepth = std::numeric_limits<float>::max();
        for (const auto& obj : scene_.getObjects()) {
            if (!obj.visible) continue;
            const Mat4 model = obj.transform.toMatrix();
            bool hit = false;
            float objDepth = std::numeric_limits<float>::max();

            const AABB box = obj.mesh.computeAABB();
            if (box.isValid()) {
                const Vec3 wc = transformPoint(model, (box.min + box.max) * 0.5f);
                Vec2 sp{};
                float depth = 0.0f;
                if (camera_.projectToScreen(wc, wf, hf, sp, &depth) && insideBox(sp)) {
                    hit = true;
                    objDepth = std::min(objDepth, depth);
                }
            }
            if (!hit) {
                for (const Vec3& v : obj.mesh.vertices) {
                    const Vec3 wp = transformPoint(model, v);
                    Vec2 sp{};
                    float depth = 0.0f;
                    if (camera_.projectToScreen(wp, wf, hf, sp, &depth) && insideBox(sp)) {
                        hit = true;
                        objDepth = std::min(objDepth, depth);
                        break;
                    }
                }
            }
            if (hit && objDepth < bestDepth) {
                bestDepth = objDepth;
                bestId = obj.id;
            }
        }
        if (bestId >= 0) {
            scene_.setActiveObjectId(bestId);
        } else if (!multiSelect) {
            scene_.setActiveObjectId(-1);
        }
        return;
    }

    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return;
    active->mesh.ensureSelectionArrays();

    if (!multiSelect) {
        active->mesh.clearSelection();
    }

    const Mat4 model = active->transform.toMatrix();
    bool changed = false;

    if (selectionMode_ == SelectionMode::VERTEX) {
        for (size_t i = 0; i < active->mesh.vertices.size(); ++i) {
            const Vec3 wp = transformPoint(model, active->mesh.vertices[i]);
            Vec2 sp{};
            if (!camera_.projectToScreen(wp, wf, hf, sp)) continue;
            if (!insideBox(sp)) continue;
            if (!isWorldPointVisible(*active, wp, sp.x, sp.y)) continue;
            if (!active->mesh.selectedVertices[i]) {
                active->mesh.selectedVertices[i] = true;
                changed = true;
            }
        }
    } else if (selectionMode_ == SelectionMode::EDGE) {
        for (const EdgeKey& e : active->mesh.getUniqueEdges()) {
            if (e.a >= active->mesh.vertices.size() || e.b >= active->mesh.vertices.size()) continue;
            const Vec3 wa = transformPoint(model, active->mesh.vertices[e.a]);
            const Vec3 wb = transformPoint(model, active->mesh.vertices[e.b]);
            const Vec3 wm = (wa + wb) * 0.5f;
            Vec2 sa{}, sb{}, sm{};
            const bool okA = camera_.projectToScreen(wa, wf, hf, sa);
            const bool okB = camera_.projectToScreen(wb, wf, hf, sb);
            const bool okM = camera_.projectToScreen(wm, wf, hf, sm);
            bool selected = false;
            if (okM && insideBox(sm) && isWorldPointVisible(*active, wm, sm.x, sm.y)) {
                selected = true;
            } else if (okA && insideBox(sa) && isWorldPointVisible(*active, wa, sa.x, sa.y)) {
                selected = true;
            } else if (okB && insideBox(sb) && isWorldPointVisible(*active, wb, sb.x, sb.y)) {
                selected = true;
            }
            if (selected && active->mesh.selectedEdges.insert(e).second) {
                changed = true;
            }
        }
    } else if (selectionMode_ == SelectionMode::FACE) {
        for (size_t fi = 0; fi < active->mesh.faces.size(); ++fi) {
            const Vec3 wc = transformPoint(model, active->mesh.computeFaceCentroid(fi));
            Vec2 sp{};
            if (!camera_.projectToScreen(wc, wf, hf, sp)) continue;
            if (!insideBox(sp)) continue;
            if (!isWorldPointVisible(*active, wc, sp.x, sp.y)) continue;
            if (!active->mesh.faces[fi].selected) {
                active->mesh.faces[fi].selected = true;
                changed = true;
            }
        }
    }

    if (changed) {
        active->mesh.markDirty();
    }
}

void Engine::applyModalDeltaLocked(float x, float y) {
    SceneObject* active = scene_.getActiveObject();
    if (!active || modalKind_ == ModalOpKind::NONE) return;

    const float sensMul = (precisionModEnabled_ && !snapIncrementEnabled_) ? 0.2f : 1.0f;
    auto snapStep = [](float v, float step) -> float {
        return std::round(v / step) * step;
    };

    if (modalKind_ == ModalOpKind::EXTRUDE) {
        Vec3 baseCenter{0.0f, 0.0f, 0.0f};
        if (!modalExtrudeBasePositions_.empty()) {
            for (const Vec3& p : modalExtrudeBasePositions_) baseCenter += p;
            baseCenter /= static_cast<float>(modalExtrudeBasePositions_.size());
        }
        const Vec3 worldOrigin = transformPoint(active->transform.toMatrix(), baseCenter);
        Vec2 sp0{}, sp1{};
        Vec2 screenDir{0.0f, -1.0f};
        if (camera_.projectToScreen(worldOrigin, static_cast<float>(width_), static_cast<float>(height_), sp0) &&
            camera_.projectToScreen(worldOrigin + modalExtrudeWorldNormal_, static_cast<float>(width_), static_cast<float>(height_), sp1)) {
            const Vec2 diff = sp1 - sp0;
            if (length(diff) >= 8.0f) {
                screenDir = diff / length(diff);
            }
        }
        const Vec2 dragVec{x - dragStartScreen_.x, y - dragStartScreen_.y};
        const float worldPerPx = std::max(camera_.getState().distance * 0.0028f, 0.002f) * sensMul;
        float val = modalDragStartValue_ + dot(dragVec, screenDir) * worldPerPx;
        if (snapIncrementEnabled_) {
            val = snapStep(val, precisionModEnabled_ ? 0.05f : 0.25f);
        }
        modalValue_ = val;
        for (size_t i = 0; i < modalExtrudeVerts_.size(); ++i) {
            const uint32_t vi = modalExtrudeVerts_[i];
            if (vi < active->mesh.vertices.size()) {
                active->mesh.vertices[vi] = modalExtrudeBasePositions_[i] + modalExtrudeLocalNormal_ * modalValue_;
            }
        }
        active->mesh.markDirty();
    } else if (modalKind_ == ModalOpKind::INSET) {
        const float delta = ((x - dragStartScreen_.x) - (y - dragStartScreen_.y)) * 0.0022f * sensMul;
        float val = modalDragStartValue_ + delta;
        if (snapIncrementEnabled_) {
            val = snapStep(val, precisionModEnabled_ ? 0.01f : 0.05f);
        }
        modalValue_ = std::clamp(val, 0.01f, 0.95f);
        active->mesh = modalBaseMesh_;
        active->mesh.insetSelectedFaces(modalValue_, modalInsetIndividual_, modalInsetDepth_);
    } else if (modalKind_ == ModalOpKind::BEVEL) {
        const float delta = ((x - dragStartScreen_.x) - (y - dragStartScreen_.y)) * 0.0018f * sensMul;
        float val = modalDragStartValue_ + delta;
        if (snapIncrementEnabled_) {
            val = snapStep(val, precisionModEnabled_ ? 0.01f : 0.05f);
        }
        modalValue_ = std::clamp(val, 0.01f, 0.60f);
        active->mesh = modalBaseMesh_;
        active->mesh.bevelSelected(modalValue_, selectionMode_, 1, true, 0.5f);
    } else if (modalKind_ == ModalOpKind::EXTRUDE_ALONG_NORMALS ||
               modalKind_ == ModalOpKind::EXTRUDE_INDIVIDUAL) {
        const float worldPerPx = std::max(camera_.getState().distance * 0.0028f, 0.002f) * sensMul;
        const float delta = ((x - dragStartScreen_.x) - (y - dragStartScreen_.y)) * worldPerPx;
        float val = modalDragStartValue_ + delta;
        if (snapIncrementEnabled_) {
            val = snapStep(val, precisionModEnabled_ ? 0.05f : 0.25f);
        }
        modalValue_ = val;
        for (size_t i = 0; i < modalExtrudeVerts_.size(); ++i) {
            const uint32_t vi = modalExtrudeVerts_[i];
            if (vi < active->mesh.vertices.size() && i < modalExtrudeVertDirs_.size()) {
                active->mesh.vertices[vi] = modalExtrudeBasePositions_[i] + modalExtrudeVertDirs_[i] * modalValue_;
            }
        }
        active->mesh.markDirty();
    } else if (modalKind_ == ModalOpKind::EXTRUDE_SCALE) {
        const float delta = ((x - dragStartScreen_.x) - (y - dragStartScreen_.y)) * 0.004f * sensMul;
        float val = modalDragStartValue_ + delta;
        if (snapIncrementEnabled_) {
            val = snapStep(val, precisionModEnabled_ ? 0.02f : 0.10f);
        }
        modalValue_ = std::clamp(val, 0.05f, 5.0f);
        for (size_t i = 0; i < modalExtrudeVerts_.size(); ++i) {
            const uint32_t vi = modalExtrudeVerts_[i];
            if (vi < active->mesh.vertices.size()) {
                active->mesh.vertices[vi] = modalScalePivot_ + (modalExtrudeBasePositions_[i] - modalScalePivot_) * modalValue_;
            }
        }
        active->mesh.markDirty();
    } else if (modalKind_ == ModalOpKind::LOOP_CUT && modalLoopCutHasSeed_) {
        const Vec2 dragVec{x - dragStartScreen_.x, y - dragStartScreen_.y};
        float delta = (dragVec.x - dragVec.y) * 0.0022f * sensMul;
        if (modalLoopCutSeed_.a < modalBaseMesh_.vertices.size() &&
            modalLoopCutSeed_.b < modalBaseMesh_.vertices.size()) {
            const Mat4 model = active->transform.toMatrix();
            Vec2 sa{}, sb{};
            if (camera_.projectToScreen(transformPoint(model, modalBaseMesh_.vertices[modalLoopCutSeed_.a]), static_cast<float>(width_), static_cast<float>(height_), sa) &&
                camera_.projectToScreen(transformPoint(model, modalBaseMesh_.vertices[modalLoopCutSeed_.b]), static_cast<float>(width_), static_cast<float>(height_), sb)) {
                const Vec2 edgeVec = sb - sa;
                const float edgeLen = length(edgeVec);
                if (edgeLen >= 12.0f) {
                    const Vec2 edgeDir = edgeVec / edgeLen;
                    delta = (dot(dragVec, edgeDir) / std::max(edgeLen, 80.0f)) * sensMul;
                }
            }
        }
        float slide = std::clamp(modalDragStartValue_ + delta, 0.05f, 0.95f);
        if (snapIncrementEnabled_) {
            slide = std::clamp(snapStep(slide, precisionModEnabled_ ? 0.01f : 0.05f), 0.05f, 0.95f);
        } else if (std::fabs(slide - 0.50f) < 0.025f) {
            slide = 0.50f;
        }
        modalValue_ = slide;
        active->mesh = modalBaseMesh_;
        active->mesh.loopCutWithSpread(modalLoopCutSeed_, modalValue_, modalLoopCutSpread_, modalLoopCutSegments_, true);
    }
}

void Engine::stylusDown(float x, float y, float pressure, bool multiSelect) {
    std::lock_guard<std::mutex> lock(mutex_);

    // 0. Active interactive modal op (Extrude / Inset / Bevel / Loop Cut)
    if (modalKind_ != ModalOpKind::NONE) {
        if (modalKind_ == ModalOpKind::LOOP_CUT) {
            SceneObject* active = scene_.getActiveObject();
            if (!active || !active->visible) return;
            EdgeKey picked{};
            const bool pickedOk = pickLoopCutEdgeOnMesh(
                modalBaseMesh_,
                active->transform.toMatrix(),
                x,
                y,
                kEdgePickRadiusPx * 1.8f,
                picked
            );
            if (!modalLoopCutHasSeed_) {
                if (!pickedOk) {
                    return;
                }
                modalLoopCutSeed_ = picked;
                modalValue_ = 0.5f;
                modalDragStartValue_ = 0.5f;
                modalLoopCutSpread_ = 0.0f;
                modalLoopCutSegments_ = 1;
                active->mesh = modalBaseMesh_;
                if (!active->mesh.loopCutWithSpread(modalLoopCutSeed_, modalValue_, modalLoopCutSpread_, modalLoopCutSegments_, true)) {
                    active->mesh = modalBaseMesh_;
                    return;
                }
                modalLoopCutHasSeed_ = true;
                modalLoopCutJustPicked_ = true;
                dragKind_ = DragKind::MODAL_OP;
                dragStartScreen_ = {x, y};
                modalDidDrag_ = false;
                return;
            }
            if (pickedOk && !(picked == modalLoopCutSeed_)) {
                const EdgeKey prevSeed = modalLoopCutSeed_;
                const float prevValue = modalValue_;
                active->mesh = modalBaseMesh_;
                if (active->mesh.loopCutWithSpread(picked, 0.5f, modalLoopCutSpread_, modalLoopCutSegments_, true)) {
                    modalLoopCutSeed_ = picked;
                    modalValue_ = 0.5f;
                    modalDragStartValue_ = 0.5f;
                    modalLoopCutJustPicked_ = true;
                    dragKind_ = DragKind::MODAL_OP;
                    dragStartScreen_ = {x, y};
                    modalDidDrag_ = false;
                    return;
                }
                active->mesh = modalBaseMesh_;
                active->mesh.loopCutWithSpread(prevSeed, prevValue, modalLoopCutSpread_, modalLoopCutSegments_, true);
            }
            modalLoopCutJustPicked_ = false;
            dragKind_ = DragKind::MODAL_OP;
            dragStartScreen_ = {x, y};
            modalDragStartValue_ = modalValue_;
            modalDidDrag_ = false;
            return;
        }
        modalLoopCutJustPicked_ = false;
        dragKind_ = DragKind::MODAL_OP;
        dragStartScreen_ = {x, y};
        modalDragStartValue_ = modalValue_;
        modalDidDrag_ = false;
        return;
    }

    dragKind_ = DragKind::NONE;
    dragAxis_ = GizmoAxis::NONE;
    dragPushedUndo_ = false;

    const Ray ray = camera_.screenToRay(x, y, static_cast<float>(width_), static_cast<float>(height_));

    // 1. Paint mode
    if (selectionMode_ == SelectionMode::PAINT) {
        dragKind_ = DragKind::PAINT;
        applyPaintAt(x, y, true);
        return;
    }

    // 1a. Sculpt mode (Level 1)
    if (selectionMode_ == SelectionMode::SCULPT) {
        SceneObject* activeObj = scene_.getActiveObject();
        if (!activeObj || !activeObj->visible) return;
        Vec3 localHit{}, localNormal{};
        if (!updateSculptCursorAtLocked(x, y, &localHit, &localNormal)) return;

        scene_.pushUndo();
        dragPushedUndo_ = true;
        dragKind_ = DragKind::SCULPT;
        sculptLastScreen_ = {x, y};

        if (sculptBrush_ == SculptBrush::GRAB) {
            sculptGrabStartVerts_ = activeObj->mesh.vertices;
            sculptGrabStartWorld_ = sculptCursor_.center;
            sculptGrabPlaneNormal_ = -camera_.getForward();
            sculptGrabWeights_.clear();
            sculptGrabSymWeights_.clear();
            const float r = std::max(sculptRadius_, 0.01f);
            const float rSq = r * r;
            const Vec3 symHit{-localHit.x, localHit.y, localHit.z};
            for (uint32_t i = 0; i < static_cast<uint32_t>(sculptGrabStartVerts_.size()); ++i) {
                float maskFactor = 1.0f;
                if (i < activeObj->mesh.sculptMask.size()) {
                    maskFactor = 1.0f - std::clamp(activeObj->mesh.sculptMask[i], 0.0f, 1.0f);
                }
                if (maskFactor <= 0.01f) continue;
                const float dSq = lengthSq(sculptGrabStartVerts_[i] - localHit);
                if (dSq < rSq) {
                    const float t = dSq / rSq;
                    sculptGrabWeights_.emplace_back(i, (1.0f - t) * (1.0f - t) * maskFactor);
                }
                if (sculptSymmetryX_) {
                    const float sSq = lengthSq(sculptGrabStartVerts_[i] - symHit);
                    if (sSq < rSq) {
                        const float t = sSq / rSq;
                        sculptGrabSymWeights_.emplace_back(i, (1.0f - t) * (1.0f - t) * maskFactor);
                    }
                }
            }
        } else {
            const float p = (pressure > 0.01f) ? std::clamp(pressure, 0.15f, 1.0f) : 0.75f;
            applySculptDabAtLocked(x, y, p);
        }
        return;
    }

    // 1b. Brush-select drag mode (swipe to multi-select)
    SceneObject* active = scene_.getActiveObject();
    if (brushSelectEnabled_ && tool_ == ToolType::SELECT && active && active->visible &&
        (selectionMode_ == SelectionMode::VERTEX ||
         selectionMode_ == SelectionMode::EDGE ||
         selectionMode_ == SelectionMode::FACE)) {
        if (!multiSelect) {
            active->mesh.clearSelection();
        }
        dragKind_ = DragKind::BRUSH_SELECT;
        applyBrushSelectAt(x, y);
        return;
    }

    // 2. Gizmo hit-test (if transform tool active and selection exists)
    if (tool_ != ToolType::SELECT && active && active->visible) {
        Vec3 origin{};
        Vec3 localPivot{};
        if (computeGizmoOrigin(active, origin, localPivot)) {
            const float gScale = std::max(camera_.getState().distance * 0.16f, 0.25f);
            const GizmoAxis hitAxis = hitTestGizmo(ray, origin, gScale);
            if (hitAxis != GizmoAxis::NONE) {
                scene_.pushUndo();
                dragPushedUndo_ = true;
                dragKind_ = DragKind::GIZMO;
                dragAxis_ = hitAxis;
                hoveredAxis_ = hitAxis;
                dragOrigin_ = origin;
                dragLocalPivot_ = localPivot;
                dragStartScreen_ = {x, y};
                dragGizmoScale_ = gScale;
                dragStartTransform_ = active->transform;
                dragSelectedVertIndices_ = active->mesh.getSelectedVertexIndices(selectionMode_);
                dragStartVertices_ = active->mesh.vertices;
                dragVertPivots_.assign(dragSelectedVertIndices_.size(), dragLocalPivot_);

                if (pivotMode_ == PivotMode::INDIVIDUAL && selectionMode_ != SelectionMode::OBJECT && !dragSelectedVertIndices_.empty()) {
                    std::unordered_map<uint32_t, std::vector<uint32_t>> adj;
                    std::unordered_set<uint32_t> selSet(dragSelectedVertIndices_.begin(), dragSelectedVertIndices_.end());
                    for (const Face& f : active->mesh.faces) {
                        const size_t n = f.indices.size();
                        for (size_t i = 0; i < n; ++i) {
                            uint32_t a = f.indices[i];
                            uint32_t b = f.indices[(i + 1) % n];
                            if (selSet.count(a) && selSet.count(b)) {
                                adj[a].push_back(b);
                                adj[b].push_back(a);
                            }
                        }
                    }
                    std::unordered_map<uint32_t, Vec3> vertPivot;
                    std::unordered_set<uint32_t> visited;
                    for (uint32_t startV : dragSelectedVertIndices_) {
                        if (visited.count(startV)) continue;
                        std::vector<uint32_t> comp;
                        std::vector<uint32_t> stack{startV};
                        visited.insert(startV);
                        while (!stack.empty()) {
                            uint32_t u = stack.back();
                            stack.pop_back();
                            comp.push_back(u);
                            auto it = adj.find(u);
                            if (it != adj.end()) {
                                for (uint32_t w : it->second) {
                                    if (!visited.count(w)) {
                                        visited.insert(w);
                                        stack.push_back(w);
                                    }
                                }
                            }
                        }
                        Vec3 c{0.0f, 0.0f, 0.0f};
                        for (uint32_t u : comp) {
                            if (u < dragStartVertices_.size()) c += dragStartVertices_[u];
                        }
                        c = c * (1.0f / static_cast<float>(std::max<size_t>(comp.size(), 1)));
                        for (uint32_t u : comp) vertPivot[u] = c;
                    }
                    for (size_t k = 0; k < dragSelectedVertIndices_.size(); ++k) {
                        auto it = vertPivot.find(dragSelectedVertIndices_[k]);
                        if (it != vertPivot.end()) dragVertPivots_[k] = it->second;
                    }
                }

                const Vec3 camFwd = camera_.getForward();

                if (hitAxis == GizmoAxis::XY) {
                    dragPlaneNormal_ = {0.0f, 0.0f, 1.0f};
                } else if (hitAxis == GizmoAxis::XZ) {
                    dragPlaneNormal_ = {0.0f, 1.0f, 0.0f};
                } else if (hitAxis == GizmoAxis::YZ) {
                    dragPlaneNormal_ = {1.0f, 0.0f, 0.0f};
                } else if (hitAxis == GizmoAxis::FREE) {
                    dragPlaneNormal_ = -camFwd;
                } else if (tool_ == ToolType::ROTATE) {
                    dragPlaneNormal_ = axisVector(hitAxis);
                } else {
                    const Vec3 axisDir = axisVector(hitAxis);
                    Vec3 perp = cross(axisDir, camFwd);
                    Vec3 n = normalize(cross(perp, axisDir));
                    dragPlaneNormal_ = (lengthSq(n) > kEps) ? n : -camFwd;
                }

                float t = 0.0f;
                if (!rayIntersectsPlane(ray, dragOrigin_, dragPlaneNormal_, t, dragStartHit_)) {
                    dragStartHit_ = dragOrigin_;
                }
                return;
            }
        }
    }

    // 3. Element picking
    if (selectionMode_ == SelectionMode::OBJECT) {
        int32_t objId = -1;
        size_t faceIdx = 0;
        if (pickObject(ray, objId, faceIdx)) {
            scene_.setActiveObjectId(objId);
        } else if (!multiSelect) {
            scene_.setActiveObjectId(-1);
        }
        return;
    }

    if (!active || !active->visible) return;
    active->mesh.ensureSelectionArrays();

    if (selectionMode_ == SelectionMode::VERTEX) {
        if (xrayMode_) {
            std::vector<size_t> hits;
            pickVerticesScreenAll(*active, x, y, kVertexPickRadiusPx, hits);
            if (!hits.empty()) {
                if (!multiSelect) {
                    active->mesh.clearSelection();
                }
                for (size_t vIdx : hits) {
                    active->mesh.selectedVertices[vIdx] = multiSelect ? !active->mesh.selectedVertices[vIdx] : true;
                }
                active->mesh.markDirty();
            } else if (!multiSelect) {
                active->mesh.clearSelection();
            }
        } else {
            size_t vIdx = 0;
            if (pickVertexScreen(*active, x, y, kVertexPickRadiusPx, vIdx)) {
                if (!multiSelect) {
                    active->mesh.clearSelection();
                }
                active->mesh.selectedVertices[vIdx] = multiSelect ? !active->mesh.selectedVertices[vIdx] : true;
                active->mesh.markDirty();
            } else if (!multiSelect) {
                active->mesh.clearSelection();
            }
        }
    } else if (selectionMode_ == SelectionMode::EDGE) {
        if (xrayMode_) {
            std::vector<EdgeKey> hits;
            pickEdgesScreenAll(*active, x, y, kEdgePickRadiusPx, hits);
            if (!hits.empty()) {
                if (!multiSelect) {
                    active->mesh.clearSelection();
                }
                for (const EdgeKey& edge : hits) {
                    auto it = active->mesh.selectedEdges.find(edge);
                    if (it == active->mesh.selectedEdges.end()) {
                        active->mesh.selectedEdges.insert(edge);
                    } else if (multiSelect) {
                        active->mesh.selectedEdges.erase(it);
                    }
                }
                active->mesh.markDirty();
            } else if (!multiSelect) {
                active->mesh.clearSelection();
            }
        } else {
            EdgeKey edge{};
            if (pickEdgeScreen(*active, x, y, kEdgePickRadiusPx, edge)) {
                if (!multiSelect) {
                    active->mesh.clearSelection();
                }
                auto it = active->mesh.selectedEdges.find(edge);
                if (it == active->mesh.selectedEdges.end()) {
                    active->mesh.selectedEdges.insert(edge);
                } else if (multiSelect) {
                    active->mesh.selectedEdges.erase(it);
                }
                active->mesh.markDirty();
            } else if (!multiSelect) {
                active->mesh.clearSelection();
            }
        }
    } else if (selectionMode_ == SelectionMode::FACE) {
        if (xrayMode_) {
            std::vector<size_t> hits;
            raycastFacesAll(*active, ray, hits);
            if (!hits.empty()) {
                if (!multiSelect) {
                    active->mesh.clearSelection();
                }
                for (size_t fIdx : hits) {
                    active->mesh.faces[fIdx].selected = multiSelect ? !active->mesh.faces[fIdx].selected : true;
                }
                active->mesh.markDirty();
            } else if (!multiSelect) {
                active->mesh.clearSelection();
            }
        } else {
            size_t fIdx = 0;
            float dist = 0.0f;
            if (raycastFace(*active, ray, fIdx, dist)) {
                if (!multiSelect) {
                    active->mesh.clearSelection();
                }
                active->mesh.faces[fIdx].selected = multiSelect ? !active->mesh.faces[fIdx].selected : true;
                active->mesh.markDirty();
            } else if (!multiSelect) {
                active->mesh.clearSelection();
            }
        }
    }
}

void Engine::updateGizmoDrag(float x, float y) {
    SceneObject* active = scene_.getActiveObject();
    if (!active || dragAxis_ == GizmoAxis::NONE) return;

    const Ray ray = camera_.screenToRay(x, y, static_cast<float>(width_), static_cast<float>(height_));
    const Vec3 axisDir = axisVector(dragAxis_);
    const int axisIdx = (dragAxis_ == GizmoAxis::X) ? 0 : (dragAxis_ == GizmoAxis::Y ? 1 : 2);

    auto snapStep = [](float v, float step) -> float {
        return std::round(v / step) * step;
    };
    auto gizmoAxisName = [](GizmoAxis a) -> const char* {
        switch (a) {
            case GizmoAxis::X: return "X";
            case GizmoAxis::Y: return "Y";
            case GizmoAxis::Z: return "Z";
            case GizmoAxis::XY: return "XY";
            case GizmoAxis::XZ: return "XZ";
            case GizmoAxis::YZ: return "YZ";
            case GizmoAxis::FREE: return "XYZ";
            default: return "";
        }
    };
    char hudBuf[96];

    if (tool_ == ToolType::MOVE) {
        float t = 0.0f;
        Vec3 hit{};
        if (!rayIntersectsPlane(ray, dragOrigin_, dragPlaneNormal_, t, hit)) return;

        Vec3 worldDelta{0.0f, 0.0f, 0.0f};
        float singleDelta = 0.0f;
        const bool isPlanar = (dragAxis_ == GizmoAxis::XY || dragAxis_ == GizmoAxis::XZ || dragAxis_ == GizmoAxis::YZ);
        if (isPlanar) {
            worldDelta = hit - dragStartHit_;
        } else {
            singleDelta = dot(hit - dragStartHit_, axisDir);
            worldDelta = axisDir * singleDelta;
        }
        if (precisionModEnabled_ && !snapIncrementEnabled_) {
            worldDelta = worldDelta * 0.2f;
            singleDelta *= 0.2f;
        }
        if (snapIncrementEnabled_) {
            const float step = precisionModEnabled_ ? 0.05f : 0.25f;
            worldDelta.x = snapStep(worldDelta.x, step);
            worldDelta.y = snapStep(worldDelta.y, step);
            worldDelta.z = snapStep(worldDelta.z, step);
            singleDelta = snapStep(singleDelta, step);
        }
        if (isPlanar) {
            const float a = (dragAxis_ == GizmoAxis::YZ) ? worldDelta.y : worldDelta.x;
            const float b = (dragAxis_ == GizmoAxis::XY) ? worldDelta.y : worldDelta.z;
            std::snprintf(hudBuf, sizeof(hudBuf), "MOVE|%s|%+.2f, %+.2f", gizmoAxisName(dragAxis_), a, b);
        } else {
            std::snprintf(hudBuf, sizeof(hudBuf), "MOVE|%s|%+.2f", gizmoAxisName(dragAxis_), singleDelta);
        }
        gizmoHudText_ = hudBuf;

        if (selectionMode_ == SelectionMode::OBJECT) {
            active->transform.position = dragStartTransform_.position + worldDelta;
        } else {
            bool ok = false;
            const Mat4 invModel = inverse(dragStartTransform_.toMatrix(), &ok);
            const Vec3 localDelta = ok ? transformDir(invModel, worldDelta) : worldDelta;
            for (uint32_t idx : dragSelectedVertIndices_) {
                if (idx < active->mesh.vertices.size() && idx < dragStartVertices_.size()) {
                    active->mesh.vertices[idx] = dragStartVertices_[idx] + localDelta;
                }
            }
            active->mesh.markDirty();
        }
    } else if (tool_ == ToolType::ROTATE) {
        float angleRad = 0.0f;
        float t = 0.0f;
        Vec3 hit{};
        const bool planeHit = std::fabs(dot(camera_.getForward(), dragPlaneNormal_)) > 0.15f
            && rayIntersectsPlane(ray, dragOrigin_, dragPlaneNormal_, t, hit);

        if (!planeHit || !computeRotationAngleDelta(dragOrigin_, axisDir, dragStartHit_, hit, angleRad)) {
            angleRad = (x - dragStartScreen_.x) * 0.01f;
        }
        if (precisionModEnabled_ && !snapIncrementEnabled_) {
            angleRad *= 0.2f;
        }

        float angleDeg = radToDeg(angleRad);
        if (snapIncrementEnabled_) {
            const float stepDeg = precisionModEnabled_ ? 5.0f : 15.0f;
            angleDeg = snapStep(angleDeg, stepDeg);
            angleRad = degToRad(angleDeg);
            std::snprintf(hudBuf, sizeof(hudBuf), "ROTATE|%s|%+.0f°", gizmoAxisName(dragAxis_), angleDeg);
        } else {
            std::snprintf(hudBuf, sizeof(hudBuf), "ROTATE|%s|%+.1f°", gizmoAxisName(dragAxis_), angleDeg);
        }
        gizmoHudText_ = hudBuf;
        if (selectionMode_ == SelectionMode::OBJECT) {
            active->transform.rotationDeg = dragStartTransform_.rotationDeg;
            active->transform.rotationDeg[axisIdx] += angleDeg;
        } else {
            bool ok = false;
            const Mat4 invModel = inverse(dragStartTransform_.toMatrix(), &ok);
            const Vec3 localAxis = ok ? normalize(transformDir(invModel, axisDir)) : axisDir;
            for (size_t k = 0; k < dragSelectedVertIndices_.size(); ++k) {
                uint32_t idx = dragSelectedVertIndices_[k];
                if (idx < active->mesh.vertices.size() && idx < dragStartVertices_.size()) {
                    const Vec3 pivot = (pivotMode_ == PivotMode::INDIVIDUAL && k < dragVertPivots_.size())
                        ? dragVertPivots_[k]
                        : dragLocalPivot_;
                    const Vec3 rel = dragStartVertices_[idx] - pivot;
                    active->mesh.vertices[idx] = pivot + rotateAroundAxis(rel, localAxis, angleRad);
                }
            }
            active->mesh.markDirty();
        }
    } else if (tool_ == ToolType::SCALE) {
        if (dragAxis_ == GizmoAxis::FREE ||
            dragAxis_ == GizmoAxis::XY ||
            dragAxis_ == GizmoAxis::XZ ||
            dragAxis_ == GizmoAxis::YZ) {
            Vec2 gizmoScreen{static_cast<float>(width_) * 0.5f, static_cast<float>(height_) * 0.5f};
            camera_.projectToScreen(dragOrigin_, static_cast<float>(width_), static_cast<float>(height_), gizmoScreen);
            const float startDist = std::max(length(dragStartScreen_ - gizmoScreen), 28.0f);
            const float curDist = length(Vec2{x, y} - gizmoScreen);
            float factor = std::clamp(curDist / startDist, 0.05f, 20.0f);
            if (precisionModEnabled_ && !snapIncrementEnabled_) {
                factor = std::clamp(1.0f + (factor - 1.0f) * 0.2f, 0.05f, 20.0f);
            }
            if (snapIncrementEnabled_) {
                const float step = precisionModEnabled_ ? 0.02f : 0.10f;
                factor = std::clamp(snapStep(factor, step), 0.05f, 20.0f);
            }

            Vec3 s{1.0f, 1.0f, 1.0f};
            if (dragAxis_ == GizmoAxis::FREE) s = {factor, factor, factor};
            else if (dragAxis_ == GizmoAxis::XY) s = {factor, factor, 1.0f};
            else if (dragAxis_ == GizmoAxis::XZ) s = {factor, 1.0f, factor};
            else if (dragAxis_ == GizmoAxis::YZ) s = {1.0f, factor, factor};

            if (selectionMode_ == SelectionMode::OBJECT) {
                active->transform.scale.x = std::max(dragStartTransform_.scale.x * s.x, 0.05f);
                active->transform.scale.y = std::max(dragStartTransform_.scale.y * s.y, 0.05f);
                active->transform.scale.z = std::max(dragStartTransform_.scale.z * s.z, 0.05f);
            } else {
                for (size_t k = 0; k < dragSelectedVertIndices_.size(); ++k) {
                    uint32_t idx = dragSelectedVertIndices_[k];
                    if (idx < active->mesh.vertices.size() && idx < dragStartVertices_.size()) {
                        const Vec3 pivot = (pivotMode_ == PivotMode::INDIVIDUAL && k < dragVertPivots_.size())
                            ? dragVertPivots_[k]
                            : dragLocalPivot_;
                        Vec3 rel = dragStartVertices_[idx] - pivot;
                        rel.x *= s.x;
                        rel.y *= s.y;
                        rel.z *= s.z;
                        active->mesh.vertices[idx] = pivot + rel;
                    }
                }
                active->mesh.markDirty();
            }
            std::snprintf(hudBuf, sizeof(hudBuf), "SCALE|%s|%.2fx", gizmoAxisName(dragAxis_), factor);
            gizmoHudText_ = hudBuf;
            return;
        }

        float t = 0.0f;
        Vec3 hit{};
        if (!rayIntersectsPlane(ray, dragOrigin_, dragPlaneNormal_, t, hit)) return;

        const float delta = dot(hit - dragStartHit_, axisDir);
        float factor = std::clamp(1.0f + delta / std::max(dragGizmoScale_, 0.25f), 0.05f, 20.0f);
        if (precisionModEnabled_ && !snapIncrementEnabled_) {
            factor = std::clamp(1.0f + (factor - 1.0f) * 0.2f, 0.05f, 20.0f);
        }
        if (snapIncrementEnabled_) {
            const float step = precisionModEnabled_ ? 0.02f : 0.10f;
            factor = std::clamp(snapStep(factor, step), 0.05f, 20.0f);
        }
        std::snprintf(hudBuf, sizeof(hudBuf), "SCALE|%s|%.2fx", gizmoAxisName(dragAxis_), factor);
        gizmoHudText_ = hudBuf;

        if (selectionMode_ == SelectionMode::OBJECT) {
            active->transform.scale = dragStartTransform_.scale;
            active->transform.scale[axisIdx] = std::max(dragStartTransform_.scale[axisIdx] * factor, 0.05f);
        } else {
            for (size_t k = 0; k < dragSelectedVertIndices_.size(); ++k) {
                uint32_t idx = dragSelectedVertIndices_[k];
                if (idx < active->mesh.vertices.size() && idx < dragStartVertices_.size()) {
                    const Vec3 pivot = (pivotMode_ == PivotMode::INDIVIDUAL && k < dragVertPivots_.size())
                        ? dragVertPivots_[k]
                        : dragLocalPivot_;
                    Vec3 rel = dragStartVertices_[idx] - pivot;
                    rel[axisIdx] *= factor;
                    active->mesh.vertices[idx] = pivot + rel;
                }
            }
            active->mesh.markDirty();
        }
    }
}

void Engine::stylusMove(float x, float y, float pressure) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (dragKind_ == DragKind::SCULPT) {
        SceneObject* activeObj = scene_.getActiveObject();
        if (!activeObj || !activeObj->visible) return;
        if (sculptBrush_ == SculptBrush::GRAB) {
            const Ray ray = camera_.screenToRay(x, y, static_cast<float>(width_), static_cast<float>(height_));
            float t = 0.0f;
            Vec3 hit{};
            if (!rayIntersectsPlane(ray, sculptGrabStartWorld_, sculptGrabPlaneNormal_, t, hit)) return;
            const Vec3 worldDelta = hit - sculptGrabStartWorld_;
            bool ok = false;
            const Mat4 invModel = inverse(activeObj->transform.toMatrix(), &ok);
            const Vec3 localDelta = ok ? transformDir(invModel, worldDelta) : worldDelta;
            const Vec3 symDelta{-localDelta.x, localDelta.y, localDelta.z};
            const float s = std::clamp(sculptStrength_, 0.05f, 1.0f);
            activeObj->mesh.vertices = sculptGrabStartVerts_;
            for (const auto& [vi, w] : sculptGrabWeights_) {
                if (vi < activeObj->mesh.vertices.size()) {
                    activeObj->mesh.vertices[vi] += localDelta * (w * s);
                }
            }
            if (sculptSymmetryX_) {
                for (const auto& [vi, w] : sculptGrabSymWeights_) {
                    if (vi < activeObj->mesh.vertices.size()) {
                        activeObj->mesh.vertices[vi] += symDelta * (w * s);
                    }
                }
            }
            sculptCursor_.center = hit;
            activeObj->mesh.markDirty();
            return;
        }
        const float dist = length(Vec2{x, y} - sculptLastScreen_);
        if (dist < 5.0f) return;
        const int steps = std::clamp(static_cast<int>(dist / 10.0f), 1, 4);
        const float p = (pressure > 0.01f) ? std::clamp(pressure, 0.15f, 1.0f) : 0.75f;
        const Vec2 start = sculptLastScreen_;
        for (int i = 1; i <= steps; ++i) {
            const float a = static_cast<float>(i) / static_cast<float>(steps);
            applySculptDabAtLocked(start.x + (x - start.x) * a, start.y + (y - start.y) * a, p);
        }
        sculptLastScreen_ = {x, y};
        return;
    }
    if (dragKind_ == DragKind::MODAL_OP && modalKind_ != ModalOpKind::NONE) {
        if (modalKind_ == ModalOpKind::LOOP_CUT && !modalDidDrag_) {
            if (length(Vec2{x, y} - dragStartScreen_) < 8.0f) {
                return;
            }
        }
        modalDidDrag_ = true;
        applyModalDeltaLocked(x, y);
        return;
    }

    if (dragKind_ == DragKind::BRUSH_SELECT) {
        applyBrushSelectAt(x, y);
    } else if (dragKind_ == DragKind::PAINT) {
        applyPaintAt(x, y, true);
    } else if (dragKind_ == DragKind::GIZMO) {
        updateGizmoDrag(x, y);
    }
}

void Engine::stylusUp(float /*x*/, float /*y*/) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (dragKind_ == DragKind::MODAL_OP) {
        dragKind_ = DragKind::NONE;
        if (modalKind_ == ModalOpKind::LOOP_CUT) {
            // Keep Loop Cut in live slide preview after picking OR sliding so the user can
            // lift stylus/finger and tap ⌖ Ortala (0.5), adjust Spread/Segments, slide again,
            // or tap ✓ Onayla. Only a clean stationary tap AFTER the loop is already placed confirms.
            if (!modalDidDrag_ && !modalLoopCutJustPicked_) {
                confirmModalOpLocked();
            }
        } else {
            if (modalDidDrag_ || !modalLoopCutJustPicked_) {
                confirmModalOpLocked();
            }
        }
        modalLoopCutJustPicked_ = false;
        return;
    }
    dragKind_ = DragKind::NONE;
    dragAxis_ = GizmoAxis::NONE;
    hoveredAxis_ = GizmoAxis::NONE;
    dragPushedUndo_ = false;
    dragSelectedVertIndices_.clear();
    dragStartVertices_.clear();
    gizmoHudText_.clear();
}

void Engine::orbit(float dx, float dy) {
    std::lock_guard<std::mutex> lock(mutex_);
    camera_.orbit(dx, dy);
}

void Engine::pan(float dx, float dy) {
    std::lock_guard<std::mutex> lock(mutex_);
    camera_.pan(dx, dy);
}

void Engine::zoom(float scaleFactor) {
    std::lock_guard<std::mutex> lock(mutex_);
    camera_.zoom(scaleFactor);
}

void Engine::setCameraPreset(int preset) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (preset >= 0 && preset <= 6) {
        camera_.setPreset(static_cast<CameraPreset>(preset));
    }
}

bool Engine::toggleOrthographic() {
    std::lock_guard<std::mutex> lock(mutex_);
    return camera_.toggleOrthographic();
}

void Engine::setOrthographic(bool ortho) {
    std::lock_guard<std::mutex> lock(mutex_);
    camera_.setOrthographic(ortho);
}

void Engine::focusSelected() {
    std::lock_guard<std::mutex> lock(mutex_);
    const SceneObject* active = scene_.getActiveObject();
    if (!active) {
        camera_.focusOn(AABB{});
        return;
    }
    const AABB localBox = active->mesh.computeAABB();
    if (!localBox.isValid()) {
        camera_.focusOn(AABB{});
        return;
    }
    const Mat4 model = active->transform.toMatrix();
    AABB worldBox{};
    const Vec3 mn = localBox.min;
    const Vec3 mx = localBox.max;
    for (int ix = 0; ix < 2; ++ix) {
        for (int iy = 0; iy < 2; ++iy) {
            for (int iz = 0; iz < 2; ++iz) {
                const Vec3 corner{
                    ix ? mx.x : mn.x,
                    iy ? mx.y : mn.y,
                    iz ? mx.z : mn.z
                };
                worldBox.expand(transformPoint(model, corner));
            }
        }
    }
    camera_.focusOn(worldBox);
}

void Engine::setSelectionMode(int mode) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) {
        cancelModalOpLocked();
    }
    if (mode >= 0 && mode <= 5) {
        selectionMode_ = static_cast<SelectionMode>(mode);
        if (selectionMode_ != SelectionMode::SCULPT) {
            sculptCursor_.visible = false;
        }
    }
}

void Engine::setTool(int tool) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (tool >= 0 && tool <= 3) {
        tool_ = static_cast<ToolType>(tool);
    }
}

void Engine::setPaintColor(uint32_t rgba) {
    std::lock_guard<std::mutex> lock(mutex_);
    paintColorRGBA_ = rgba;
}

void Engine::setWireframe(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    showWireframe_ = enabled;
}

void Engine::setXRay(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    xrayMode_ = enabled;
}

void Engine::setBrushSelect(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    brushSelectEnabled_ = enabled;
}

void Engine::setShowGrid(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    showGrid_ = enabled;
}

void Engine::setViewportBgColor(float r, float g, float b) {
    std::lock_guard<std::mutex> lock(mutex_);
    renderer_.setViewportBgColor(r, g, b);
}

void Engine::setMaxUndoSteps(int limit) {
    std::lock_guard<std::mutex> lock(mutex_);
    scene_.setMaxUndoSteps(static_cast<size_t>(std::max(1, limit)));
}

void Engine::setAutoPerspective(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    camera_.setAutoPerspective(enabled);
}

void Engine::setOrbitSensitivity(float s) {
    std::lock_guard<std::mutex> lock(mutex_);
    camera_.setOrbitSensitivity(s);
}

void Engine::setInvertOrbitY(bool inv) {
    std::lock_guard<std::mutex> lock(mutex_);
    camera_.setInvertOrbitY(inv);
}

int32_t Engine::addPrimitive(int type) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (type < 0 || type > 5) return -1;
    const auto ptype = static_cast<PrimitiveType>(type);
    const int32_t id = scene_.addPrimitive(ptype);
    clearLastOpLocked();
    if (id >= 0) {
        switch (ptype) {
            case PrimitiveType::CYLINDER:
            case PrimitiveType::CONE:
                lastOpKind_ = LastOpKind::ADD_PRIMITIVE;
                lastOpObjId_ = id;
                lastOpF1_ = static_cast<float>(type);
                lastOpF2_ = 0.0f;
                lastOpI1_ = 16;
                lastOpI2_ = 0;
                break;
            case PrimitiveType::SPHERE:
                lastOpKind_ = LastOpKind::ADD_PRIMITIVE;
                lastOpObjId_ = id;
                lastOpF1_ = static_cast<float>(type);
                lastOpF2_ = 0.0f;
                lastOpI1_ = 16; // segments
                lastOpI2_ = 12; // rings
                break;
            case PrimitiveType::TORUS:
                lastOpKind_ = LastOpKind::ADD_PRIMITIVE;
                lastOpObjId_ = id;
                lastOpF1_ = static_cast<float>(type);
                lastOpF2_ = 0.0f;
                lastOpI1_ = 20; // majorSeg
                lastOpI2_ = 12; // minorSeg
                break;
            default:
                break;
        }
    }
    return id;
}

void Engine::selectObject(int32_t id) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (scene_.getActiveObjectId() != id) {
        clearLastOpLocked();
    }
    scene_.setActiveObjectId(id);
}

void Engine::setObjectVisible(int32_t id, bool visible) {
    std::lock_guard<std::mutex> lock(mutex_);
    scene_.setObjectVisible(id, visible);
}

void Engine::deleteObject(int32_t id) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) {
        cancelModalOpLocked();
    }
    clearLastOpLocked();
    scene_.deleteObject(id);
}

int32_t Engine::duplicateActive() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (selectionMode_ == SelectionMode::OBJECT || selectionMode_ == SelectionMode::PAINT ||
        selectionMode_ == SelectionMode::SCULPT) {
        clearLastOpLocked();
        int32_t id = scene_.duplicateActive();
        if (id >= 0 && selectionMode_ == SelectionMode::OBJECT) {
            tool_ = ToolType::MOVE;
        }
        return id;
    }
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return -1;
    scene_.pushUndo();
    if (active->mesh.duplicateSelected(selectionMode_)) {
        tool_ = ToolType::MOVE;
        return active->id;
    }
    scene_.undo();
    return -1;
}

int32_t Engine::joinAllVisible() {
    std::lock_guard<std::mutex> lock(mutex_);
    clearLastOpLocked();
    return scene_.joinAllVisible();
}

int32_t Engine::separateSelectedFaces() {
    std::lock_guard<std::mutex> lock(mutex_);
    clearLastOpLocked();
    return scene_.separateSelectedFaces();
}

void Engine::renameObject(int32_t id, const std::string& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    scene_.renameObject(id, name);
}

void Engine::setActiveMirrorX(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    scene_.setActiveMirrorX(enabled);
}

void Engine::applyActiveMirrorX() {
    std::lock_guard<std::mutex> lock(mutex_);
    scene_.applyActiveMirrorX();
}

void Engine::setActiveSmoothShading(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    scene_.setActiveSmoothShading(enabled);
}

bool Engine::setActiveSubsurf(bool enabled, int levels, bool simple) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    scene_.pushUndo();
    if (!scene_.setActiveSubsurf(enabled, levels, simple)) {
        scene_.undo();
        return false;
    }
    clearLastOpLocked();
    return true;
}

bool Engine::applyActiveSubsurf() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    scene_.pushUndo();
    if (!scene_.applyActiveSubsurf()) {
        scene_.undo();
        return false;
    }
    clearLastOpLocked();
    return true;
}

bool Engine::setActiveAutoSmoothAngle(float angleDeg) {
    std::lock_guard<std::mutex> lock(mutex_);
    return scene_.setActiveAutoSmoothAngle(angleDeg);
}

bool Engine::setActiveSolidify(bool enabled, float thickness) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    return scene_.setActiveSolidify(enabled, thickness);
}

bool Engine::applyActiveSolidify() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    scene_.pushUndo();
    if (!scene_.applyActiveSolidify()) {
        scene_.undo();
        return false;
    }
    clearLastOpLocked();
    return true;
}

bool Engine::applyActiveTransform() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    scene_.pushUndo();
    if (!scene_.applyActiveTransform()) {
        scene_.undo();
        return false;
    }
    clearLastOpLocked();
    return true;
}

bool Engine::setActiveOrigin(int mode) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    scene_.pushUndo();
    if (!scene_.setActiveOrigin(mode)) {
        scene_.undo();
        return false;
    }
    clearLastOpLocked();
    return true;
}

bool Engine::isolateObject(int32_t id) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    return scene_.isolateObject(id);
}

void Engine::setPivotMode(int mode) {
    std::lock_guard<std::mutex> lock(mutex_);
    pivotMode_ = (mode == static_cast<int>(PivotMode::INDIVIDUAL))
        ? PivotMode::INDIVIDUAL
        : PivotMode::MEDIAN;
}

void Engine::setSculptBrush(int brush) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (brush >= 0 && brush <= 8) {
        sculptBrush_ = static_cast<SculptBrush>(brush);
    }
}

void Engine::setSculptParams(float radius, float strength, bool invert, bool symmetryX) {
    std::lock_guard<std::mutex> lock(mutex_);
    sculptRadius_ = std::clamp(radius, 0.05f, 1.50f);
    sculptStrength_ = std::clamp(strength, 0.05f, 1.00f);
    sculptInvert_ = invert;
    sculptSymmetryX_ = symmetryX;
    sculptCursor_.invert = invert;
    sculptCursor_.symmetryX = symmetryX;
}

void Engine::stylusHover(float x, float y) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (selectionMode_ != SelectionMode::SCULPT || x < 0.0f || y < 0.0f) {
        sculptCursor_.visible = false;
        return;
    }
    updateSculptCursorAtLocked(x, y);
}

bool Engine::updateSculptCursorAtLocked(float x, float y, Vec3* outLocalHit, Vec3* outLocalNormal) {
    SceneObject* activeObj = scene_.getActiveObject();
    if (!activeObj || !activeObj->visible) {
        sculptCursor_.visible = false;
        return false;
    }
    const Ray ray = camera_.screenToRay(x, y, static_cast<float>(width_), static_cast<float>(height_));
    const Mat4 model = activeObj->transform.toMatrix();
    size_t faceIdx = 0;
    float worldDist = 0.0f;
    Vec3 localHit{};
    if (!raycastFaceOnMesh(activeObj->mesh, model, ray, faceIdx, worldDist, &localHit)) {
        sculptCursor_.visible = false;
        return false;
    }
    const Vec3 localNormal = normalize(activeObj->mesh.computeFaceNormal(faceIdx));
    const float maxScale = std::max({std::fabs(activeObj->transform.scale.x),
                                     std::fabs(activeObj->transform.scale.y),
                                     std::fabs(activeObj->transform.scale.z), 0.05f});
    sculptCursor_.visible = true;
    sculptCursor_.center = transformPoint(model, localHit);
    sculptCursor_.normal = normalize(transformDir(model, localNormal));
    sculptCursor_.radius = sculptRadius_ * maxScale;
    sculptCursor_.invert = sculptInvert_;
    sculptCursor_.symmetryX = sculptSymmetryX_;
    const Vec3 symLocal{-localHit.x, localHit.y, localHit.z};
    const Vec3 symLocalN{-localNormal.x, localNormal.y, localNormal.z};
    sculptCursor_.symCenter = transformPoint(model, symLocal);
    sculptCursor_.symNormal = normalize(transformDir(model, symLocalN));
    if (outLocalHit) *outLocalHit = localHit;
    if (outLocalNormal) *outLocalNormal = localNormal;
    return true;
}

bool Engine::applySculptDabAtLocked(float x, float y, float pressure) {
    SceneObject* activeObj = scene_.getActiveObject();
    if (!activeObj || !activeObj->visible) return false;
    Vec3 localHit{}, localNormal{};
    if (!updateSculptCursorAtLocked(x, y, &localHit, &localNormal)) return false;
    const float effStrength = std::clamp(sculptStrength_ * pressure, 0.01f, 1.0f);
    bool changed = activeObj->mesh.applySculptDab(
        sculptBrush_, localHit, localNormal, sculptRadius_, effStrength, sculptInvert_
    );
    if (sculptSymmetryX_) {
        const Vec3 symLocal{-localHit.x, localHit.y, localHit.z};
        const Vec3 symNormal{-localNormal.x, localNormal.y, localNormal.z};
        if (activeObj->mesh.applySculptDab(
                sculptBrush_, symLocal, symNormal, sculptRadius_, effStrength, sculptInvert_)) {
            changed = true;
        }
    }
    return changed;
}

bool Engine::setSelectedEdgeCrease(float crease) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    scene_.pushUndo();
    if (!active->mesh.setSelectedEdgeCrease(crease, selectionMode_)) {
        scene_.undo();
        return false;
    }
    clearLastOpLocked();
    return true;
}

void Engine::extrude(float amount) {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active) return;
    scene_.pushUndo();
    active->mesh.extrudeSelectedFaces(amount);
}

void Engine::inset(float amount, bool individual, float depth) {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active) return;
    scene_.pushUndo();
    active->mesh.insetSelectedFaces(amount, individual, depth);
}

void Engine::bevel(float amount, int segments, bool clampOverlap) {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active) return;
    scene_.pushUndo();
    active->mesh.bevelSelected(amount, selectionMode_, segments, clampOverlap, 0.5f);
}

void Engine::clearLastOpLocked() {
    lastOpKind_ = LastOpKind::NONE;
    lastOpObjId_ = -1;
    lastOpBaseMesh_ = EditableMesh{};
    lastOpLoopCutSeed_ = {};
    lastOpF1_ = 0.0f;
    lastOpF2_ = 0.0f;
    lastOpI1_ = 1;
    lastOpI2_ = 0;
}

void Engine::confirmModalOpLocked() {
    SceneObject* active = scene_.getActiveObject();
    if (active && active->visible) {
        if (modalKind_ == ModalOpKind::EXTRUDE ||
            modalKind_ == ModalOpKind::EXTRUDE_ALONG_NORMALS ||
            modalKind_ == ModalOpKind::EXTRUDE_INDIVIDUAL) {
            lastOpKind_ = LastOpKind::EXTRUDE;
            lastOpObjId_ = active->id;
            lastOpMode_ = selectionMode_;
            lastOpBaseMesh_ = modalBaseMesh_;
            lastOpF1_ = modalValue_;
            lastOpF2_ = 0.0f;
            lastOpI1_ = 0;
            lastOpI2_ = 0;
        } else if (modalKind_ == ModalOpKind::INSET) {
            lastOpKind_ = LastOpKind::INSET;
            lastOpObjId_ = active->id;
            lastOpMode_ = selectionMode_;
            lastOpBaseMesh_ = modalBaseMesh_;
            lastOpF1_ = modalValue_;
            lastOpF2_ = modalInsetDepth_;
            lastOpI1_ = modalInsetIndividual_ ? 1 : 0;
            lastOpI2_ = 0;
        } else if (modalKind_ == ModalOpKind::BEVEL) {
            lastOpKind_ = LastOpKind::BEVEL;
            lastOpObjId_ = active->id;
            lastOpMode_ = selectionMode_;
            lastOpBaseMesh_ = modalBaseMesh_;
            lastOpF1_ = modalValue_;
            lastOpF2_ = 0.5f;
            lastOpI1_ = 1;
            lastOpI2_ = 1;
        } else if (modalKind_ == ModalOpKind::LOOP_CUT && modalLoopCutHasSeed_) {
            // Automatic handover to Edge Select mode so user can immediately Bevel the new loop!
            selectionMode_ = SelectionMode::EDGE;
            lastOpKind_ = LastOpKind::LOOP_CUT;
            lastOpObjId_ = active->id;
            lastOpMode_ = SelectionMode::EDGE;
            lastOpBaseMesh_ = modalBaseMesh_;
            lastOpLoopCutSeed_ = modalLoopCutSeed_;
            lastOpF1_ = modalValue_;
            lastOpF2_ = modalLoopCutSpread_;
            lastOpI1_ = modalLoopCutSegments_;
            lastOpI2_ = 1;
        }
    }
    modalKind_ = ModalOpKind::NONE;
    modalValue_ = 0.0f;
    modalDragStartValue_ = 0.0f;
    modalDidDrag_ = false;
    modalBaseMesh_ = EditableMesh{};
    modalExtrudeVerts_.clear();
    modalExtrudeBasePositions_.clear();
    modalExtrudeVertDirs_.clear();
    modalLoopCutHasSeed_ = false;
    modalLoopCutJustPicked_ = false;
    modalLoopCutSeed_ = {};
    modalLoopCutSpread_ = 0.0f;
    modalLoopCutSegments_ = 1;
    modalInsetIndividual_ = false;
    modalInsetDepth_ = 0.0f;
}

void Engine::cancelModalOpLocked() {
    if (modalKind_ == ModalOpKind::NONE) return;
    modalKind_ = ModalOpKind::NONE;
    modalValue_ = 0.0f;
    modalDragStartValue_ = 0.0f;
    modalDidDrag_ = false;
    modalBaseMesh_ = EditableMesh{};
    modalExtrudeVerts_.clear();
    modalExtrudeBasePositions_.clear();
    modalExtrudeVertDirs_.clear();
    modalLoopCutHasSeed_ = false;
    modalLoopCutJustPicked_ = false;
    modalLoopCutSeed_ = {};
    modalLoopCutSpread_ = 0.0f;
    modalLoopCutSegments_ = 1;
    modalInsetIndividual_ = false;
    modalInsetDepth_ = 0.0f;
    scene_.undo();
}

bool Engine::beginModalOp(int opKind) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) {
        confirmModalOpLocked();
    }
    if (opKind < 1 || opKind > 7) return false;
    const ModalOpKind kind = static_cast<ModalOpKind>(opKind);

    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;

    size_t selectedFacesCount = 0;
    for (const Face& f : active->mesh.faces) {
        if (f.selected && f.indices.size() >= 3) ++selectedFacesCount;
    }

    if (kind == ModalOpKind::EXTRUDE ||
        kind == ModalOpKind::INSET ||
        kind == ModalOpKind::EXTRUDE_ALONG_NORMALS ||
        kind == ModalOpKind::EXTRUDE_INDIVIDUAL ||
        kind == ModalOpKind::EXTRUDE_SCALE) {
        if (selectedFacesCount == 0) return false;
    } else if (kind == ModalOpKind::BEVEL) {
        if (selectionMode_ == SelectionMode::OBJECT) {
            if (active->mesh.faces.empty()) return false;
        } else if (selectionMode_ == SelectionMode::VERTEX) {
            bool anyVert = false;
            for (bool b : active->mesh.selectedVertices) {
                if (b) { anyVert = true; break; }
            }
            if (!anyVert) return false;
        } else if (active->mesh.selectedEdges.empty() && selectedFacesCount == 0) {
            return false;
        }
    }

    scene_.pushUndo();
    modalBaseMesh_ = active->mesh;
    modalKind_ = kind;
    modalValue_ = 0.0f;
    modalDragStartValue_ = 0.0f;
    modalDidDrag_ = false;
    modalExtrudeVerts_.clear();
    modalExtrudeBasePositions_.clear();
    modalExtrudeVertDirs_.clear();

    if (kind == ModalOpKind::EXTRUDE) {
        Vec3 avgNormal{0.0f, 0.0f, 0.0f};
        for (size_t fi = 0; fi < active->mesh.faces.size(); ++fi) {
            if (active->mesh.faces[fi].selected && active->mesh.faces[fi].indices.size() >= 3) {
                avgNormal += active->mesh.computeFaceNormal(fi);
            }
        }
        modalExtrudeLocalNormal_ = (lengthSq(avgNormal) > kEps * kEps)
            ? normalize(avgNormal)
            : Vec3{0.0f, 1.0f, 0.0f};

        const Mat4 nMat = normalMatrix(active->transform.toMatrix());
        const Vec3 worldN = transformDir(nMat, modalExtrudeLocalNormal_);
        modalExtrudeWorldNormal_ = (lengthSq(worldN) > kEps * kEps)
            ? normalize(worldN)
            : Vec3{0.0f, 1.0f, 0.0f};

        if (!active->mesh.extrudeSelectedFaces(0.0f)) {
            cancelModalOpLocked();
            return false;
        }

        std::set<uint32_t> uniqueVerts;
        for (const Face& f : active->mesh.faces) {
            if (!f.selected) continue;
            for (uint32_t vi : f.indices) {
                if (vi < active->mesh.vertices.size()) uniqueVerts.insert(vi);
            }
        }
        modalExtrudeVerts_.assign(uniqueVerts.begin(), uniqueVerts.end());
        modalExtrudeBasePositions_.reserve(modalExtrudeVerts_.size());
        for (uint32_t vi : modalExtrudeVerts_) {
            modalExtrudeBasePositions_.push_back(active->mesh.vertices[vi]);
        }
        modalValue_ = 0.0f;
    } else if (kind == ModalOpKind::EXTRUDE_ALONG_NORMALS) {
        if (!active->mesh.extrudeSelectedFaces(0.0f)) {
            cancelModalOpLocked();
            return false;
        }
        std::vector<Vec3> nSum(active->mesh.vertices.size(), {0.0f, 0.0f, 0.0f});
        std::set<uint32_t> uniqueVerts;
        for (size_t fi = 0; fi < active->mesh.faces.size(); ++fi) {
            if (!active->mesh.faces[fi].selected) continue;
            Vec3 fn = active->mesh.computeFaceNormal(fi);
            for (uint32_t vi : active->mesh.faces[fi].indices) {
                if (vi < active->mesh.vertices.size()) {
                    uniqueVerts.insert(vi);
                    nSum[vi] += fn;
                }
            }
        }
        modalExtrudeVerts_.assign(uniqueVerts.begin(), uniqueVerts.end());
        modalExtrudeBasePositions_.reserve(modalExtrudeVerts_.size());
        modalExtrudeVertDirs_.reserve(modalExtrudeVerts_.size());
        for (uint32_t vi : modalExtrudeVerts_) {
            modalExtrudeBasePositions_.push_back(active->mesh.vertices[vi]);
            Vec3 d = (lengthSq(nSum[vi]) > kEps * kEps) ? normalize(nSum[vi]) : Vec3{0.0f, 1.0f, 0.0f};
            modalExtrudeVertDirs_.push_back(d);
        }
        modalValue_ = 0.0f;
    } else if (kind == ModalOpKind::EXTRUDE_INDIVIDUAL) {
        if (!active->mesh.extrudeIndividualFaces(0.0f)) {
            cancelModalOpLocked();
            return false;
        }
        for (size_t fi = 0; fi < active->mesh.faces.size(); ++fi) {
            if (!active->mesh.faces[fi].selected) continue;
            Vec3 fn = active->mesh.computeFaceNormal(fi);
            if (lengthSq(fn) <= kEps * kEps) fn = {0.0f, 1.0f, 0.0f};
            else fn = normalize(fn);
            for (uint32_t vi : active->mesh.faces[fi].indices) {
                if (vi < active->mesh.vertices.size()) {
                    modalExtrudeVerts_.push_back(vi);
                    modalExtrudeBasePositions_.push_back(active->mesh.vertices[vi]);
                    modalExtrudeVertDirs_.push_back(fn);
                }
            }
        }
        modalValue_ = 0.0f;
    } else if (kind == ModalOpKind::EXTRUDE_SCALE) {
        if (!active->mesh.extrudeSelectedFaces(0.0f)) {
            cancelModalOpLocked();
            return false;
        }
        std::set<uint32_t> uniqueVerts;
        for (const Face& f : active->mesh.faces) {
            if (!f.selected) continue;
            for (uint32_t vi : f.indices) {
                if (vi < active->mesh.vertices.size()) uniqueVerts.insert(vi);
            }
        }
        modalExtrudeVerts_.assign(uniqueVerts.begin(), uniqueVerts.end());
        modalExtrudeBasePositions_.reserve(modalExtrudeVerts_.size());
        modalScalePivot_ = {0.0f, 0.0f, 0.0f};
        for (uint32_t vi : modalExtrudeVerts_) {
            const Vec3 p = active->mesh.vertices[vi];
            modalExtrudeBasePositions_.push_back(p);
            modalScalePivot_ += p;
        }
        if (!modalExtrudeBasePositions_.empty()) {
            modalScalePivot_ /= static_cast<float>(modalExtrudeBasePositions_.size());
        }
        modalValue_ = 1.0f;
    } else if (kind == ModalOpKind::INSET) {
        modalValue_ = 0.08f;
        modalInsetIndividual_ = false;
        modalInsetDepth_ = 0.0f;
        active->mesh = modalBaseMesh_;
        if (!active->mesh.insetSelectedFaces(modalValue_, modalInsetIndividual_, modalInsetDepth_)) {
            cancelModalOpLocked();
            return false;
        }
    } else if (kind == ModalOpKind::BEVEL) {
        modalValue_ = 0.06f;
        active->mesh = modalBaseMesh_;
        if (!active->mesh.bevelSelected(modalValue_, selectionMode_)) {
            cancelModalOpLocked();
            return false;
        }
    } else if (kind == ModalOpKind::LOOP_CUT) {
        const bool hasQuad = std::any_of(
            active->mesh.faces.begin(),
            active->mesh.faces.end(),
            [](const Face& f) { return f.indices.size() == 4; }
        );
        if (!hasQuad) {
            cancelModalOpLocked();
            return false;
        }
        modalLoopCutHasSeed_ = false;
        modalLoopCutJustPicked_ = false;
        modalLoopCutSeed_ = {};
        modalLoopCutSpread_ = 0.0f;
        modalLoopCutSegments_ = 1;
        modalValue_ = 0.0f;
        modalDragStartValue_ = 0.5f;
    }

    return true;
}

void Engine::confirmModalOp() {
    std::lock_guard<std::mutex> lock(mutex_);
    confirmModalOpLocked();
}

void Engine::cancelModalOp() {
    std::lock_guard<std::mutex> lock(mutex_);
    cancelModalOpLocked();
}

bool Engine::resetOrConfirmDefaultModalOp() {
    std::lock_guard<std::mutex> lock(mutex_);

    // Active gizmo drag (Move / Rotate / Scale): restore start transform/vertices
    if (dragKind_ == DragKind::GIZMO) {
        SceneObject* active = scene_.getActiveObject();
        if (active) {
            active->transform = dragStartTransform_;
            if (dragStartVertices_.size() == active->mesh.vertices.size()) {
                active->mesh.vertices = dragStartVertices_;
                active->mesh.markDirty();
            }
        }
        const bool hadUndo = dragPushedUndo_;
        dragKind_ = DragKind::NONE;
        dragAxis_ = GizmoAxis::NONE;
        hoveredAxis_ = GizmoAxis::NONE;
        dragPushedUndo_ = false;
        dragSelectedVertIndices_.clear();
        dragStartVertices_.clear();
        gizmoHudText_.clear();
        if (hadUndo) {
            scene_.undo();
        }
        return true;
    }

    if (modalKind_ == ModalOpKind::NONE) {
        return false;
    }

    SceneObject* active = scene_.getActiveObject();
    switch (modalKind_) {
        case ModalOpKind::LOOP_CUT:
            if (!modalLoopCutHasSeed_) {
                // Stage 1 (loop pick): right-click / Esc cancels the tool
                cancelModalOpLocked();
                return true;
            }
            // Stage 2 (slide): snap to exact center t = 0.5 and confirm
            modalValue_ = 0.5f;
            if (active && active->visible) {
                active->mesh = modalBaseMesh_;
                active->mesh.loopCutWithSpread(
                    modalLoopCutSeed_,
                    0.5f,
                    modalLoopCutSpread_,
                    modalLoopCutSegments_,
                    true
                );
            }
            dragKind_ = DragKind::NONE;
            confirmModalOpLocked();
            return true;

        case ModalOpKind::EXTRUDE:
        case ModalOpKind::EXTRUDE_ALONG_NORMALS:
        case ModalOpKind::EXTRUDE_INDIVIDUAL:
            modalValue_ = 0.0f;
            if (active && active->visible) {
                for (size_t i = 0; i < modalExtrudeVerts_.size() && i < modalExtrudeBasePositions_.size(); ++i) {
                    const uint32_t vi = modalExtrudeVerts_[i];
                    if (vi < active->mesh.vertices.size()) {
                        active->mesh.vertices[vi] = modalExtrudeBasePositions_[i];
                    }
                }
                active->mesh.markDirty();
            }
            dragKind_ = DragKind::NONE;
            confirmModalOpLocked();
            return true;

        case ModalOpKind::EXTRUDE_SCALE:
            modalValue_ = 1.0f;
            if (active && active->visible) {
                for (size_t i = 0; i < modalExtrudeVerts_.size() && i < modalExtrudeBasePositions_.size(); ++i) {
                    const uint32_t vi = modalExtrudeVerts_[i];
                    if (vi < active->mesh.vertices.size()) {
                        active->mesh.vertices[vi] = modalExtrudeBasePositions_[i];
                    }
                }
                active->mesh.markDirty();
            }
            dragKind_ = DragKind::NONE;
            confirmModalOpLocked();
            return true;

        case ModalOpKind::INSET:
            modalValue_ = 0.08f;
            modalInsetDepth_ = 0.0f;
            if (active && active->visible) {
                active->mesh = modalBaseMesh_;
                active->mesh.insetSelectedFaces(modalValue_, modalInsetIndividual_, 0.0f);
            }
            dragKind_ = DragKind::NONE;
            confirmModalOpLocked();
            return true;

        case ModalOpKind::BEVEL:
            modalValue_ = 0.06f;
            if (active && active->visible) {
                active->mesh = modalBaseMesh_;
                active->mesh.bevelSelected(modalValue_, selectionMode_);
            }
            dragKind_ = DragKind::NONE;
            confirmModalOpLocked();
            return true;

        default:
            return false;
    }
}

void Engine::setModalLoopCutParams(float spread, int segments) {
    std::lock_guard<std::mutex> lock(mutex_);
    modalLoopCutSpread_ = std::clamp(spread, 0.0f, 0.50f);
    modalLoopCutSegments_ = std::clamp(segments, 1, 8);
    if (modalKind_ == ModalOpKind::LOOP_CUT && modalLoopCutHasSeed_) {
        SceneObject* active = scene_.getActiveObject();
        if (active && active->visible) {
            active->mesh = modalBaseMesh_;
            active->mesh.loopCutWithSpread(
                modalLoopCutSeed_,
                modalValue_,
                modalLoopCutSpread_,
                modalLoopCutSegments_,
                true
            );
        }
    }
}

void Engine::setModalInsetParams(float thickness, float depth, bool individual) {
    std::lock_guard<std::mutex> lock(mutex_);
    modalValue_ = std::clamp(thickness, 0.01f, 0.95f);
    modalInsetDepth_ = std::clamp(depth, -1.0f, 1.0f);
    modalInsetIndividual_ = individual;
    if (modalKind_ == ModalOpKind::INSET) {
        SceneObject* active = scene_.getActiveObject();
        if (active && active->visible) {
            active->mesh = modalBaseMesh_;
            active->mesh.insetSelectedFaces(modalValue_, modalInsetIndividual_, modalInsetDepth_);
        }
    }
}

std::string Engine::getModalInfo() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ == ModalOpKind::NONE) return "";
    const char* prefix = "EXTRUDE";
    switch (modalKind_) {
        case ModalOpKind::INSET: prefix = "INSET"; break;
        case ModalOpKind::BEVEL: prefix = "BEVEL"; break;
        case ModalOpKind::EXTRUDE_ALONG_NORMALS: prefix = "EXTRUDE_NORMALS"; break;
        case ModalOpKind::EXTRUDE_INDIVIDUAL: prefix = "EXTRUDE_INDIVIDUAL"; break;
        case ModalOpKind::EXTRUDE_SCALE: prefix = "EXTRUDE_SCALE"; break;
        case ModalOpKind::LOOP_CUT:
            prefix = modalLoopCutHasSeed_ ? "LOOP_CUT" : "LOOP_CUT_PICK";
            break;
        default: prefix = "EXTRUDE"; break;
    }
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s|%.2f", prefix, modalValue_);
    return std::string(buf);
}

std::string Engine::getGizmoHudInfo() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return gizmoHudText_;
}

bool Engine::fillSelected() {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    scene_.pushUndo();
    if (active->mesh.fillSelected(selectionMode_)) {
        return true;
    }
    scene_.undo();
    return false;
}

bool Engine::gridFillSelected() {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    scene_.pushUndo();
    if (active->mesh.gridFillSelected(selectionMode_)) {
        return true;
    }
    scene_.undo();
    return false;
}

bool Engine::subdivide(int cuts, float smoothness) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    cuts = std::clamp(cuts, 1, 6);
    smoothness = std::clamp(smoothness, 0.0f, 1.0f);
    EditableMesh base = active->mesh;
    scene_.pushUndo();
    if (!active->mesh.subdivideSelectedFaces(cuts, smoothness)) {
        scene_.undo();
        return false;
    }
    lastOpKind_ = LastOpKind::SUBDIVIDE;
    lastOpObjId_ = active->id;
    lastOpMode_ = selectionMode_;
    lastOpBaseMesh_ = std::move(base);
    lastOpF1_ = smoothness;
    lastOpF2_ = 0.0f;
    lastOpI1_ = cuts;
    lastOpI2_ = 0;
    return true;
}

bool Engine::toSphere(float factor) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    factor = std::clamp(factor, 0.0f, 1.0f);
    EditableMesh base = active->mesh;
    scene_.pushUndo();
    if (!active->mesh.toSphereSelected(factor, selectionMode_)) {
        scene_.undo();
        return false;
    }
    lastOpKind_ = LastOpKind::TO_SPHERE;
    lastOpObjId_ = active->id;
    lastOpMode_ = selectionMode_;
    lastOpBaseMesh_ = std::move(base);
    lastOpF1_ = factor;
    lastOpF2_ = 0.0f;
    lastOpI1_ = 0;
    lastOpI2_ = 0;
    return true;
}

bool Engine::smoothVertices(float factor, int iterations) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    factor = std::clamp(factor, 0.0f, 1.0f);
    iterations = std::clamp(iterations, 1, 10);
    EditableMesh base = active->mesh;
    scene_.pushUndo();
    if (!active->mesh.smoothSelected(factor, iterations, selectionMode_)) {
        scene_.undo();
        return false;
    }
    lastOpKind_ = LastOpKind::SMOOTH;
    lastOpObjId_ = active->id;
    lastOpMode_ = selectionMode_;
    lastOpBaseMesh_ = std::move(base);
    lastOpF1_ = factor;
    lastOpF2_ = 0.0f;
    lastOpI1_ = iterations;
    lastOpI2_ = 0;
    return true;
}

bool Engine::decimate(float ratio) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    ratio = std::clamp(ratio, 0.05f, 1.0f);
    EditableMesh base = active->mesh;
    scene_.pushUndo();
    if (!active->mesh.decimate(ratio)) {
        scene_.undo();
        return false;
    }
    lastOpKind_ = LastOpKind::DECIMATE;
    lastOpObjId_ = active->id;
    lastOpMode_ = selectionMode_;
    lastOpBaseMesh_ = std::move(base);
    lastOpF1_ = ratio;
    lastOpF2_ = 0.0f;
    lastOpI1_ = 0;
    lastOpI2_ = 0;
    return true;
}

bool Engine::circleSelected(float influence, float radiusScale, bool flatten, bool regular) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    influence = std::clamp(influence, 0.0f, 1.0f);
    radiusScale = std::clamp(radiusScale, 0.25f, 2.0f);
    EditableMesh base = active->mesh;
    scene_.pushUndo();
    if (!active->mesh.circleSelected(selectionMode_, influence, radiusScale, flatten, regular)) {
        scene_.undo();
        return false;
    }
    lastOpKind_ = LastOpKind::CIRCLE;
    lastOpObjId_ = active->id;
    lastOpMode_ = selectionMode_;
    lastOpBaseMesh_ = std::move(base);
    lastOpF1_ = influence;
    lastOpF2_ = radiusScale;
    lastOpI1_ = flatten ? 1 : 0;
    lastOpI2_ = regular ? 1 : 0;
    return true;
}

bool Engine::bridgeEdgeLoops(int cuts, int twist, bool cubic, float strength) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    cuts = std::clamp(cuts, 0, 12);
    twist = std::clamp(twist, -16, 16);
    strength = std::clamp(strength, 0.0f, 2.0f);
    EditableMesh base = active->mesh;
    scene_.pushUndo();
    if (!active->mesh.bridgeEdgeLoops(selectionMode_, cuts, twist, cubic, strength)) {
        scene_.undo();
        return false;
    }
    lastOpKind_ = LastOpKind::BRIDGE;
    lastOpObjId_ = active->id;
    lastOpMode_ = selectionMode_;
    lastOpBaseMesh_ = std::move(base);
    lastOpF1_ = strength;
    lastOpF2_ = cubic ? 1.0f : 0.0f;
    lastOpI1_ = cuts;
    lastOpI2_ = twist;
    return true;
}

bool Engine::triangulate() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    scene_.pushUndo();
    if (!active->mesh.triangulateSelected(selectionMode_)) {
        scene_.undo();
        return false;
    }
    clearLastOpLocked();
    return true;
}

bool Engine::trisToQuads(float maxAngleDeg) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    scene_.pushUndo();
    if (!active->mesh.trisToQuads(maxAngleDeg, selectionMode_)) {
        scene_.undo();
        return false;
    }
    clearLastOpLocked();
    return true;
}

bool Engine::flipNormals() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    scene_.pushUndo();
    if (!active->mesh.flipNormals(selectionMode_)) {
        scene_.undo();
        return false;
    }
    clearLastOpLocked();
    return true;
}

bool Engine::connectVertices() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    scene_.pushUndo();
    if (!active->mesh.connectSelectedVertices(selectionMode_)) {
        scene_.undo();
        return false;
    }
    clearLastOpLocked();
    return true;
}

bool Engine::dissolveSelected() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    scene_.pushUndo();
    if (!active->mesh.dissolveSelected(selectionMode_)) {
        scene_.undo();
        return false;
    }
    clearLastOpLocked();
    return true;
}

bool Engine::hasSelectedVertexPair() const {
    std::lock_guard<std::mutex> lock(mutex_);
    const SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    int count = 0;
    const size_t lim = std::min(active->mesh.selectedVertices.size(), active->mesh.vertices.size());
    for (size_t i = 0; i < lim; ++i) {
        if (active->mesh.selectedVertices[i]) {
            if (++count >= 2) return true;
        }
    }
    return false;
}

bool Engine::snapScreenToVertexLocked(
    float x,
    float y,
    float radiusPx,
    float& outX,
    float& outY,
    int32_t* outVertIdx
) const {
    const SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible || active->mesh.vertices.empty()) return false;

    const Mat4 model = active->transform.toMatrix();
    const float wf = static_cast<float>(width_);
    const float hf = static_cast<float>(height_);
    const Vec2 cursor{x, y};

    float bestDist = radiusPx;
    float bestDepth = std::numeric_limits<float>::max();
    bool found = false;
    Vec2 bestSp{x, y};
    int32_t bestIdx = -1;

    for (size_t i = 0; i < active->mesh.vertices.size(); ++i) {
        const Vec3 wp = transformPoint(model, active->mesh.vertices[i]);
        Vec2 sp{};
        float depth = 0.0f;
        if (!camera_.projectToScreen(wp, wf, hf, sp, &depth)) continue;

        const float d = length(sp - cursor);
        if (d > radiusPx) continue;
        if (!xrayMode_ && !isWorldPointVisible(*active, wp, sp.x, sp.y)) continue;

        if (!found || d + 3.0f < bestDist || (std::fabs(d - bestDist) <= 3.0f && depth < bestDepth)) {
            bestDist = d;
            bestDepth = depth;
            bestSp = sp;
            bestIdx = static_cast<int32_t>(i);
            found = true;
        }
    }

    if (found) {
        outX = bestSp.x;
        outY = bestSp.y;
        if (outVertIdx) *outVertIdx = bestIdx;
    }
    return found;
}

bool Engine::snapScreenToVertex(float x, float y, float radiusPx, float& outX, float& outY) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return snapScreenToVertexLocked(x, y, radiusPx, outX, outY, nullptr);
}

bool Engine::knifeCutLine(float x0, float y0, float x1, float y1, bool snapStart, bool snapEnd) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) confirmModalOpLocked();
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;

    int32_t v0Idx = -1;
    int32_t v1Idx = -1;
    if (snapStart) {
        float sx = x0, sy = y0;
        if (snapScreenToVertexLocked(x0, y0, kVertexPickRadiusPx, sx, sy, &v0Idx)) {
            x0 = sx;
            y0 = sy;
        }
    }
    if (snapEnd) {
        float sx = x1, sy = y1;
        if (snapScreenToVertexLocked(x1, y1, kVertexPickRadiusPx, sx, sy, &v1Idx)) {
            x1 = sx;
            y1 = sy;
        }
    }

    const float dx = x1 - x0;
    const float dy = y1 - y0;
    if (std::hypot(dx, dy) < 8.0f) return false;

    const float wf = static_cast<float>(width_);
    const float hf = static_cast<float>(height_);
    const Ray r0 = camera_.screenToRay(x0, y0, wf, hf);
    const Ray r1 = camera_.screenToRay(x1, y1, wf, hf);
    const float d = std::max(camera_.getState().distance, 1.0f);

    const Mat4 model = active->transform.toMatrix();
    bool invOk = false;
    const Mat4 invModel = inverse(model, &invOk);
    if (!invOk) return false;
    const Mat4 nMat = normalMatrix(model);

    Vec3 lp0{};
    Vec3 localPlaneN{};
    const Vec3 localViewDir = normalize(transformDir(invModel, camera_.getForward()));

    if (v0Idx >= 0 && v1Idx >= 0 && v0Idx != v1Idx &&
        static_cast<size_t>(v0Idx) < active->mesh.vertices.size() &&
        static_cast<size_t>(v1Idx) < active->mesh.vertices.size()) {
        lp0 = active->mesh.vertices[static_cast<size_t>(v0Idx)];
        const Vec3 lp1 = active->mesh.vertices[static_cast<size_t>(v1Idx)];
        localPlaneN = cross(lp1 - lp0, localViewDir);
    } else if (v0Idx >= 0 && static_cast<size_t>(v0Idx) < active->mesh.vertices.size()) {
        lp0 = active->mesh.vertices[static_cast<size_t>(v0Idx)];
        const Vec3 wp0 = transformPoint(model, lp0);
        const float depthAtV = std::max(dot(wp0 - r1.origin, r1.dir), 0.1f);
        const Vec3 lp1 = transformPoint(invModel, r1.origin + r1.dir * depthAtV);
        localPlaneN = cross(lp1 - lp0, localViewDir);
    } else if (v1Idx >= 0 && static_cast<size_t>(v1Idx) < active->mesh.vertices.size()) {
        lp0 = active->mesh.vertices[static_cast<size_t>(v1Idx)];
        const Vec3 wp1 = transformPoint(model, lp0);
        const float depthAtV = std::max(dot(wp1 - r0.origin, r0.dir), 0.1f);
        const Vec3 lp1 = transformPoint(invModel, r0.origin + r0.dir * depthAtV);
        localPlaneN = cross(lp1 - lp0, localViewDir);
    } else {
        const Vec3 wp0 = r0.origin + r0.dir * d;
        const Vec3 wp1 = r1.origin + r1.dir * d;
        const Vec3 wp2 = r0.origin + r0.dir * (d + 1.0f);
        lp0 = transformPoint(invModel, wp0);
        const Vec3 lp1 = transformPoint(invModel, wp1);
        const Vec3 lp2 = transformPoint(invModel, wp2);
        localPlaneN = cross(lp1 - lp0, lp2 - lp0);
    }

    if (lengthSq(localPlaneN) <= kEps * kEps) return false;
    localPlaneN = normalize(localPlaneN);

    auto orient2D = [](const Vec2& a, const Vec2& b, const Vec2& c) -> float {
        return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    };
    auto segIntersect2D = [&](const Vec2& a, const Vec2& b, const Vec2& c, const Vec2& e) -> bool {
        const float d1 = orient2D(c, e, a);
        const float d2 = orient2D(c, e, b);
        const float d3 = orient2D(a, b, c);
        const float d4 = orient2D(a, b, e);
        if (((d1 > 0.0f && d2 < 0.0f) || (d1 < 0.0f && d2 > 0.0f)) &&
            ((d3 > 0.0f && d4 < 0.0f) || (d3 < 0.0f && d4 > 0.0f))) {
            return true;
        }
        return false;
    };

    const Vec2 cutA{x0, y0};
    const Vec2 cutB{x1, y1};
    const Vec3 camEye = camera_.getEyePosition();
    const Vec3 camBack = -camera_.getForward();
    const bool isOrtho = camera_.isOrthographic();

    std::vector<bool> faceMask(active->mesh.faces.size(), false);
    bool matchedSharedFace = false;

    // Fast path: when both endpoints snap to vertices belonging to the same face(s),
    // restrict the cut STRICTLY to those shared face(s) — never slice the rest of the plane!
    if (v0Idx >= 0 && v1Idx >= 0 && v0Idx != v1Idx) {
        const uint32_t u0 = static_cast<uint32_t>(v0Idx);
        const uint32_t u1 = static_cast<uint32_t>(v1Idx);
        for (size_t fi = 0; fi < active->mesh.faces.size(); ++fi) {
            const auto& idx = active->mesh.faces[fi].indices;
            const size_t fn = idx.size();
            if (fn < 3) continue;
            int p0 = -1, p1 = -1;
            for (size_t i = 0; i < fn; ++i) {
                if (idx[i] == u0) p0 = static_cast<int>(i);
                if (idx[i] == u1) p1 = static_cast<int>(i);
            }
            if (p0 >= 0 && p1 >= 0 && p0 != p1) {
                const int diff = std::abs(p0 - p1);
                const bool nonAdj = (diff > 1 && diff < static_cast<int>(fn) - 1);
                if (nonAdj) {
                    faceMask[fi] = true;
                    matchedSharedFace = true;
                }
            }
        }
    }

    if (!matchedSharedFace) {
        // Bounded 2D segment-vs-polygon interior test (trims endpoints slightly inward so
        // touching a vertex from outside the segment does NOT trigger adjacent faces).
        const float segLen = length(cutB - cutA);
        const Vec2 segDir = (cutB - cutA) / std::max(segLen, 1e-4f);
        const float trim = std::min(3.5f, segLen * 0.04f);
        const Vec2 cutAIn = cutA + segDir * trim;
        const Vec2 cutBIn = cutB - segDir * trim;
        const Vec2 cutMid = (cutA + cutB) * 0.5f;

        auto pointInPoly2D = [](const Vec2& pt, const std::vector<Vec2>& poly) -> bool {
            bool inside = false;
            const size_t n = poly.size();
            for (size_t i = 0, j = n - 1; i < n; j = i++) {
                const bool cond = ((poly[i].y > pt.y) != (poly[j].y > pt.y)) &&
                    (pt.x < (poly[j].x - poly[i].x) * (pt.y - poly[i].y) /
                        ((poly[j].y - poly[i].y) + (poly[j].y >= poly[i].y ? 1e-6f : -1e-6f)) + poly[i].x);
                if (cond) inside = !inside;
            }
            return inside;
        };

        std::vector<Vec2> poly;
        for (size_t fi = 0; fi < active->mesh.faces.size(); ++fi) {
            const Face& f = active->mesh.faces[fi];
            const size_t fn = f.indices.size();
            if (fn < 3) continue;

            if (!xrayMode_) {
                const Vec3 worldN = transformDir(nMat, active->mesh.computeFaceNormal(fi));
                const Vec3 worldC = transformPoint(model, active->mesh.computeFaceCentroid(fi));
                const Vec3 toCam = isOrtho ? camBack : (camEye - worldC);
                if (dot(worldN, toCam) < -0.05f) continue;
            }

            poly.clear();
            poly.reserve(fn);
            bool allProjected = true;
            for (size_t i = 0; i < fn; ++i) {
                Vec2 sp{};
                if (!camera_.projectToScreen(transformPoint(model, active->mesh.vertices[f.indices[i]]), wf, hf, sp)) {
                    allProjected = false;
                    break;
                }
                poly.push_back(sp);
            }
            if (!allProjected || poly.size() < 3) continue;

            bool crosses = pointInPoly2D(cutAIn, poly) ||
                pointInPoly2D(cutMid, poly) ||
                pointInPoly2D(cutBIn, poly);
            if (!crosses) {
                for (size_t i = 0; i < fn; ++i) {
                    if (segIntersect2D(cutAIn, cutBIn, poly[i], poly[(i + 1) % fn])) {
                        crosses = true;
                        break;
                    }
                }
            }
            faceMask[fi] = crosses;
        }
    }

    scene_.pushUndo();
    if (!active->mesh.knifeCutByPlane(lp0, localPlaneN, faceMask)) {
        scene_.undo();
        return false;
    }
    clearLastOpLocked();
    return true;
}

bool Engine::getProjectedAxesAtScreen(float x, float y, float outDirs[6]) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 0; i < 6; ++i) outDirs[i] = 0.0f;
    if (width_ <= 1 || height_ <= 1) return false;

    const float wf = static_cast<float>(width_);
    const float hf = static_cast<float>(height_);
    const SceneObject* active = scene_.getActiveObject();
    const bool hasActive = (active != nullptr && active->visible);
    const Mat4 model = hasActive ? active->transform.toMatrix() : Mat4::identity();
    const Vec3 anchorFallback = hasActive ? active->transform.position : Vec3{0.0f, 0.0f, 0.0f};

    const Ray r = camera_.screenToRay(x, y, wf, hf);
    Vec3 worldOrigin = r.origin + r.dir * std::max(camera_.getState().distance, 1.0f);
    bool gotHit = false;
    if (hasActive) {
        size_t hitFace = 0;
        float hitT = 0.0f;
        if (raycastFaceOnMesh(active->mesh, model, r, hitFace, hitT) && hitT > 0.0f) {
            worldOrigin = r.origin + r.dir * hitT;
            gotHit = true;
        }
    }
    if (!gotHit) {
        const Vec3 camFwd = camera_.getForward();
        const float denom = dot(r.dir, camFwd);
        if (std::fabs(denom) > 1e-5f) {
            const float t = dot(anchorFallback - r.origin, camFwd) / denom;
            if (t > 0.0f) worldOrigin = r.origin + r.dir * t;
        }
    }

    Vec2 p0{};
    if (!camera_.projectToScreen(worldOrigin, wf, hf, p0)) return false;

    const Vec3 localAxes[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const float step = std::max(camera_.getState().distance * 0.08f, 0.05f);
    bool anyValid = false;
    for (int k = 0; k < 3; ++k) {
        Vec3 wAxis = transformDir(model, localAxes[k]);
        if (lengthSq(wAxis) <= kEps * kEps) continue;
        wAxis = normalize(wAxis);
        Vec2 p1{};
        if (!camera_.projectToScreen(worldOrigin + wAxis * step, wf, hf, p1)) continue;
        const Vec2 d = p1 - p0;
        const float len = length(d);
        if (len > 1.5f) {
            outDirs[2 * k] = d.x / len;
            outDirs[2 * k + 1] = d.y / len;
            anyValid = true;
        }
    }
    return anyValid;
}

bool Engine::adjustLastOp(float f1, float f2, int i1, int i2) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (lastOpKind_ == LastOpKind::NONE) return false;
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible || active->id != lastOpObjId_) return false;

    active->mesh = lastOpBaseMesh_;
    bool ok = false;
    switch (lastOpKind_) {
        case LastOpKind::SUBDIVIDE:
            i1 = std::clamp(i1, 1, 6);
            f1 = std::clamp(f1, 0.0f, 1.0f);
            ok = active->mesh.subdivideSelectedFaces(i1, f1);
            break;
        case LastOpKind::TO_SPHERE:
            f1 = std::clamp(f1, 0.0f, 1.0f);
            ok = active->mesh.toSphereSelected(f1, lastOpMode_);
            break;
        case LastOpKind::CIRCLE:
            f1 = std::clamp(f1, 0.0f, 1.0f);
            f2 = std::clamp(f2, 0.25f, 2.0f);
            ok = active->mesh.circleSelected(lastOpMode_, f1, f2, i1 != 0, i2 != 0);
            break;
        case LastOpKind::DECIMATE:
            f1 = std::clamp(f1, 0.05f, 1.0f);
            ok = active->mesh.decimate(f1);
            if (!ok) {
                active->mesh = lastOpBaseMesh_;
                ok = true;
            }
            break;
        case LastOpKind::BRIDGE: {
            i1 = std::clamp(i1, 0, 12);
            i2 = std::clamp(i2, -16, 16);
            f1 = std::clamp(f1, 0.0f, 2.0f);
            const bool cubic = (f2 >= 0.5f);
            f2 = cubic ? 1.0f : 0.0f;
            ok = active->mesh.bridgeEdgeLoops(lastOpMode_, i1, i2, cubic, f1);
            break;
        }
        case LastOpKind::SMOOTH:
            f1 = std::clamp(f1, 0.0f, 1.0f);
            i1 = std::clamp(i1, 1, 10);
            ok = active->mesh.smoothSelected(f1, i1, lastOpMode_);
            break;
        case LastOpKind::BEVEL: {
            f1 = std::clamp(f1, 0.005f, 1.0f);
            i1 = std::clamp(i1, 1, 8);
            const bool clampOverlap = (i2 != 0);
            i2 = clampOverlap ? 1 : 0;
            ok = active->mesh.bevelSelected(f1, lastOpMode_, i1, clampOverlap, 0.5f);
            break;
        }
        case LastOpKind::INSET: {
            f1 = std::clamp(f1, 0.01f, 0.95f);
            f2 = std::clamp(f2, -1.0f, 1.0f);
            const bool individual = (i1 != 0);
            i1 = individual ? 1 : 0;
            ok = active->mesh.insetSelectedFaces(f1, individual, f2);
            break;
        }
        case LastOpKind::EXTRUDE:
            f1 = std::clamp(f1, -100.0f, 100.0f);
            ok = active->mesh.extrudeSelectedFaces(f1);
            break;
        case LastOpKind::LOOP_CUT:
            f1 = std::clamp(f1, 0.05f, 0.95f);
            f2 = std::clamp(f2, 0.0f, 0.50f);
            i1 = std::clamp(i1, 1, 8);
            ok = active->mesh.loopCutWithSpread(lastOpLoopCutSeed_, f1, f2, i1, true);
            if (ok) selectionMode_ = SelectionMode::EDGE;
            break;
        case LastOpKind::ADD_PRIMITIVE: {
            f1 = lastOpF1_;
            const auto ptype = static_cast<PrimitiveType>(static_cast<int>(std::lround(lastOpF1_)));
            switch (ptype) {
                case PrimitiveType::CYLINDER:
                    i1 = std::clamp(i1, 3, 64);
                    i2 = 0;
                    active->mesh = EditableMesh::createCylinder(i1);
                    ok = true;
                    break;
                case PrimitiveType::CONE:
                    i1 = std::clamp(i1, 3, 64);
                    i2 = 0;
                    active->mesh = EditableMesh::createCone(i1);
                    ok = true;
                    break;
                case PrimitiveType::SPHERE:
                    i1 = std::clamp(i1, 6, 48);
                    i2 = std::clamp(i2, 4, 32);
                    active->mesh = EditableMesh::createSphere(i2, i1);
                    ok = true;
                    break;
                case PrimitiveType::TORUS:
                    i1 = std::clamp(i1, 6, 48);
                    i2 = std::clamp(i2, 4, 24);
                    active->mesh = EditableMesh::createTorus(i1, i2);
                    ok = true;
                    break;
                default:
                    return false;
            }
            break;
        }
        default:
            return false;
    }
    if (ok) {
        lastOpF1_ = f1;
        lastOpF2_ = f2;
        lastOpI1_ = i1;
        lastOpI2_ = i2;
    }
    return ok;
}

void Engine::clearLastOp() {
    std::lock_guard<std::mutex> lock(mutex_);
    clearLastOpLocked();
}

std::string Engine::getLastOpJson() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (lastOpKind_ == LastOpKind::NONE) return "";
    char buf[160];
    std::snprintf(
        buf,
        sizeof(buf),
        "{\"kind\":%d,\"f1\":%.3f,\"f2\":%.3f,\"i1\":%d,\"i2\":%d}",
        static_cast<int>(lastOpKind_),
        lastOpF1_,
        lastOpF2_,
        lastOpI1_,
        lastOpI2_
    );
    return std::string(buf);
}

void Engine::mergeSelectedVertices() {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active) return;
    scene_.pushUndo();
    active->mesh.mergeSelectedVertices(selectionMode_);
}

int32_t Engine::mergeByDistance(float threshold) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) {
        confirmModalOpLocked();
    }
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return 0;
    scene_.pushUndo();
    const int32_t removed = active->mesh.mergeByDistance(threshold, selectionMode_);
    if (removed <= 0) {
        scene_.undo();
        return 0;
    }
    return removed;
}

void Engine::deleteSelected() {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active) return;
    if (selectionMode_ == SelectionMode::OBJECT) {
        scene_.deleteObject(active->id);
        return;
    }
    scene_.pushUndo();
    active->mesh.deleteSelected(selectionMode_);
}

void Engine::fillSelectedFacesColor(uint32_t rgba) {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active) return;
    scene_.pushUndo();
    active->mesh.paintSelectedFaces(rgba);
}

void Engine::selectAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active) return;
    active->mesh.selectAll(selectionMode_);
}

void Engine::clearSelection() {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active) return;
    active->mesh.clearSelection();
}

void Engine::invertSelection() {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active) return;
    active->mesh.invertSelection(selectionMode_);
}

bool Engine::selectLoop() {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    return active->mesh.selectLoop(selectionMode_);
}

bool Engine::selectEdgeRing() {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    return active->mesh.selectEdgeRing();
}

bool Engine::selectLinked() {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    return active->mesh.selectLinked(selectionMode_);
}

bool Engine::growSelection() {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    return active->mesh.growSelection(selectionMode_);
}

bool Engine::shrinkSelection() {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active || !active->visible) return false;
    return active->mesh.shrinkSelection(selectionMode_);
}

bool Engine::undo() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) {
        cancelModalOpLocked();
        return true;
    }
    clearLastOpLocked();
    return scene_.undo();
}

bool Engine::redo() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) {
        cancelModalOpLocked();
    }
    clearLastOpLocked();
    return scene_.redo();
}

std::string Engine::getStateJson() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return scene_.buildStateJson(selectionMode_, tool_, showWireframe_, camera_.isOrthographic());
}

void Engine::setSnapIncrement(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    snapIncrementEnabled_ = enabled;
}

void Engine::setPrecisionMod(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    precisionModEnabled_ = enabled;
}

bool Engine::setActiveTransform(
    float px, float py, float pz,
    float rx, float ry, float rz,
    float sx, float sy, float sz,
    bool pushUndo
) {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active) return false;
    if (pushUndo) scene_.pushUndo();
    active->transform.position = {
        std::clamp(px, -200.0f, 200.0f),
        std::clamp(py, -200.0f, 200.0f),
        std::clamp(pz, -200.0f, 200.0f)
    };
    active->transform.rotationDeg = {
        std::clamp(rx, -360.0f, 360.0f),
        std::clamp(ry, -360.0f, 360.0f),
        std::clamp(rz, -360.0f, 360.0f)
    };
    active->transform.scale = {
        std::clamp(sx, 0.05f, 50.0f),
        std::clamp(sy, 0.05f, 50.0f),
        std::clamp(sz, 0.05f, 50.0f)
    };
    return true;
}

std::string Engine::exportOBJ() const {
    std::lock_guard<std::mutex> lock(mutex_);
    ExportOptions opts{};
    return Exporter::exportOBJ(scene_, opts);
}

std::string Engine::exportOBJ(const ExportOptions& opts) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return Exporter::exportOBJ(scene_, opts);
}

std::vector<uint8_t> Engine::exportGLB(bool useTextureAtlas) const {
    std::lock_guard<std::mutex> lock(mutex_);
    ExportOptions opts{};
    opts.useTextureAtlas = useTextureAtlas;
    return Exporter::exportGLB(scene_, opts);
}

std::vector<uint8_t> Engine::exportGLB(const ExportOptions& opts) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return Exporter::exportGLB(scene_, opts);
}

std::vector<uint8_t> Engine::saveProject() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return ProjectIO::serialize(scene_, camera_.getState());
}

bool Engine::loadProject(const uint8_t* data, size_t size) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) {
        confirmModalOpLocked();
    }
    clearLastOpLocked();
    if (!data || size == 0) return false;
    CameraState loadedCam = camera_.getState();
    const bool ok = ProjectIO::deserialize(data, size, scene_, loadedCam);
    if (ok) {
        camera_.setState(loadedCam);
    }
    return ok;
}

int32_t Engine::importModel(
    const uint8_t* data,
    size_t size,
    const std::string& filenameHint,
    bool replaceScene,
    const uint8_t* baseColorRgba,
    int baseColorW,
    int baseColorH
) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (modalKind_ != ModalOpKind::NONE) {
        confirmModalOpLocked();
    }
    clearLastOpLocked();

    ImportResult res = Importer::importFromMemory(data, size, filenameHint, baseColorRgba, baseColorW, baseColorH);
    if (res.error != ImportError::OK) {
        return static_cast<int32_t>(res.error);
    }

    AABB combinedBox;
    for (const auto& io : res.objects) {
        combinedBox.expand(io.mesh.computeAABB());
    }

    const bool hasTex = (baseColorRgba != nullptr && baseColorW > 0 && baseColorH > 0);
    const size_t texBytes = hasTex ? (static_cast<size_t>(baseColorW) * static_cast<size_t>(baseColorH) * 4u) : 0u;

    scene_.pushUndo();
    if (replaceScene) {
        std::vector<SceneObject> newObjs;
        newObjs.reserve(res.objects.size());
        int32_t nextId = 1;
        for (auto& io : res.objects) {
            SceneObject obj;
            obj.id = nextId++;
            obj.name = io.name.empty() ? ("Imported " + std::to_string(obj.id)) : io.name;
            obj.visible = true;
            obj.mirrorX = false;
            obj.smoothShading = false;
            if (hasTex) {
                obj.baseColorTexRgba.assign(baseColorRgba, baseColorRgba + texBytes);
                obj.baseColorTexW = baseColorW;
                obj.baseColorTexH = baseColorH;
                obj.baseColorTexVersion = 1u;
            }
            io.mesh.ensureSelectionArrays();
            io.mesh.markDirty();
            obj.mesh = std::move(io.mesh);
            newObjs.push_back(std::move(obj));
        }
        scene_.clearAndReplace(std::move(newObjs), 1, nextId);
    } else {
        for (auto& io : res.objects) {
            const int32_t newId = scene_.addImportedMesh(io.name, std::move(io.mesh));
            if (hasTex) {
                if (SceneObject* added = scene_.findObject(newId)) {
                    added->baseColorTexRgba.assign(baseColorRgba, baseColorRgba + texBytes);
                    added->baseColorTexW = baseColorW;
                    added->baseColorTexH = baseColorH;
                    added->baseColorTexVersion = 1u;
                }
            }
        }
    }

    selectionMode_ = SelectionMode::OBJECT;
    if (combinedBox.isValid()) {
        camera_.focusOn(combinedBox);
    }
    return static_cast<int32_t>(ImportError::OK);
}

void Engine::getCameraAngles(float& outYaw, float& outPitch) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const CameraState& st = camera_.getState();
    outYaw = st.yaw;
    outPitch = st.pitch;
}

void Engine::setShadingMode(int mode) {
    std::lock_guard<std::mutex> lock(mutex_);
    shadingMode_ = static_cast<ShadingMode>(std::clamp(mode, 0, 3));
}

void Engine::setReferenceImage(const uint8_t* rgba, int width, int height, int axis, float opacity, float scale) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!rgba || width <= 0 || height <= 0) {
        refImage_.enabled = false;
        refImage_.rgba.clear();
        return;
    }
    const size_t bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    refImage_.rgba.assign(rgba, rgba + bytes);
    refImage_.width = width;
    refImage_.height = height;
    refImage_.axis = std::clamp(axis, 0, 2);
    refImage_.opacity = std::clamp(opacity, 0.05f, 1.0f);
    refImage_.scale = std::clamp(scale, 0.5f, 20.0f);
    refImage_.enabled = true;
    ++refImage_.version;
}

void Engine::clearReferenceImage() {
    std::lock_guard<std::mutex> lock(mutex_);
    refImage_.enabled = false;
    refImage_.rgba.clear();
    refImage_.width = 0;
    refImage_.height = 0;
    ++refImage_.version;
}

bool Engine::setActiveArray(bool enabled, int count, float ox, float oy, float oz) {
    std::lock_guard<std::mutex> lock(mutex_);
    return scene_.setActiveArray(enabled, count, {ox, oy, oz});
}

bool Engine::applyActiveArray() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!scene_.getActiveObject()) return false;
    scene_.pushUndo();
    const bool ok = scene_.applyActiveArray();
    if (!ok) scene_.undo();
    return ok;
}

void Engine::clearSculptMask() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (SceneObject* active = scene_.getActiveObject()) {
        active->mesh.clearSculptMask();
    }
}

bool Engine::remeshActive(float targetEdgeLen) {
    std::lock_guard<std::mutex> lock(mutex_);
    SceneObject* active = scene_.getActiveObject();
    if (!active) return false;
    scene_.pushUndo();
    const bool ok = active->mesh.remeshUniform(targetEdgeLen);
    if (!ok) scene_.undo();
    return ok;
}

} // namespace mb
