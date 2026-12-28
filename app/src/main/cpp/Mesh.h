#pragma once

#include "VecMath.h"
#include "Types.h"

#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <vector>

namespace mb {

class EditableMesh {
public:
    std::vector<Vec3> vertices;
    std::vector<bool> selectedVertices;
    std::vector<float> sculptMask;
    std::set<EdgeKey> selectedEdges;
    std::map<EdgeKey, float> edgeCreases;
    std::vector<Face> faces;
    uint64_t dirtyVersion = 1;
    mutable AABB cachedAABB_;
    mutable uint64_t cachedAABBVersion_ = 0;

    void markDirty();

    // Primitive factories (CCW outward winding, kDefaultClayColorRGBA)
    static EditableMesh createCube();
    static EditableMesh createSphere(int rings = 12, int segments = 16);
    static EditableMesh createCylinder(int segments = 16);
    static EditableMesh createCone(int segments = 16);
    static EditableMesh createPlane();
    static EditableMesh createTorus(int majorSeg = 20, int minorSeg = 12);
    static EditableMesh createPrimitive(PrimitiveType type);

    // Geometry & topology helpers
    Vec3 computeFaceNormal(size_t faceIndex) const;
    Vec3 computeFaceCentroid(size_t faceIndex) const;
    std::vector<Vec3> computeVertexNormals() const;
    AABB computeAABB() const;
    std::vector<std::array<uint32_t, 3>> triangulateFace(size_t faceIndex) const;
    std::vector<uint32_t> getSelectedVertexIndices(SelectionMode mode) const;
    std::vector<EdgeKey> getUniqueEdges() const;

    // Selection & painting
    void ensureSelectionArrays();
    void selectAll(SelectionMode mode);
    void clearSelection();
    void invertSelection(SelectionMode mode);
    bool selectLoop(SelectionMode mode);
    bool selectEdgeRing();
    bool selectLinked(SelectionMode mode);
    bool growSelection(SelectionMode mode);
    bool shrinkSelection(SelectionMode mode);
    void paintFace(size_t faceIndex, uint32_t rgba, bool mirrorX = false);
    void paintSelectedFaces(uint32_t rgba);
    void compactUnusedVertices();
    void weldCoincidentVertices(float epsilon = 1e-4f);

    // Modeling operations
    bool extrudeSelectedFaces(float distance = 0.4f);
    bool extrudeIndividualFaces(float distance = 0.0f);
    bool insetSelectedFaces(float amount = 0.25f, bool individual = false, float depth = 0.0f);
    bool bevelSelected(float width = 0.12f, SelectionMode mode = SelectionMode::FACE, int segments = 1, bool clampOverlap = true, float profile = 0.5f);
    bool fillSelected(SelectionMode mode);
    bool gridFillSelected(SelectionMode mode);
    bool duplicateSelected(SelectionMode mode, const Vec3& offset = {0.0f, 0.0f, 0.0f});
    bool subdivideSelectedFaces(int cuts = 1, float smoothness = 0.0f);
    bool toSphereSelected(float factor = 1.0f, SelectionMode mode = SelectionMode::OBJECT);
    bool circleSelected(
        SelectionMode mode = SelectionMode::FACE,
        float influence = 1.0f,
        float radiusScale = 1.0f,
        bool flatten = true,
        bool regular = true
    );
    bool smoothSelected(float factor = 0.5f, int iterations = 1, SelectionMode mode = SelectionMode::OBJECT);
    bool decimate(float ratio = 0.5f);
    bool bridgeEdgeLoops(SelectionMode mode, int cuts = 0, int twist = 0, bool cubic = false, float strength = 1.0f);
    bool triangulateSelected(SelectionMode mode);
    bool trisToQuads(float maxAngleDeg = 30.0f, SelectionMode mode = SelectionMode::OBJECT);
    bool flipNormals(SelectionMode mode);
    bool connectSelectedVertices(SelectionMode mode);
    bool dissolveSelected(SelectionMode mode);
    bool knifeCutByPlane(const Vec3& localPlanePt, const Vec3& localPlaneNormal, const std::vector<bool>& faceMask);
    bool loopCutEdgeRing(const EdgeKey& seedEdge, float slideT = 0.5f);
    bool loopCutWithSpread(
        const EdgeKey& seedEdge,
        float slideT = 0.5f,
        float spreadWidth = 0.0f,
        int spreadSegments = 1,
        bool clampOverlap = true
    );
    bool mergeSelectedVertices(SelectionMode mode);
    int32_t mergeByDistance(float threshold, SelectionMode mode);
    bool deleteSelected(SelectionMode mode);

    // Mirror, Subdivision Surface & render output
    bool applySculptDab(
        SculptBrush brush,
        const Vec3& localCenter,
        const Vec3& localNormal,
        float radius,
        float strength,
        bool invert
    );
    void clearSculptMask();
    bool remeshUniform(float targetEdgeLen);
    bool setSelectedEdgeCrease(float crease, SelectionMode mode);
    float getAverageSelectedEdgeCrease(SelectionMode mode) const;
    EditableMesh buildSubdividedCopy(int levels, bool simpleMode = false) const;
    EditableMesh buildSolidifiedCopy(float thickness, float offset = -1.0f) const;
    EditableMesh buildArrayCopy(int count, const Vec3& offset) const;
    EditableMesh buildMirroredCopy(bool mirrorX) const;
    void buildRenderData(
        bool mirrorX,
        bool smoothShading,
        bool isObjectSelected,
        SelectionMode mode,
        RenderMeshData& out,
        bool subsurfEnabled = false,
        int subsurfLevels = 0,
        bool subsurfSimple = false,
        bool darkTheme = true,
        bool solidifyEnabled = false,
        float solidifyThickness = 0.08f,
        float autoSmoothAngleDeg = 180.0f,
        bool arrayEnabled = false,
        int arrayCount = 1,
        const Vec3& arrayOffset = {1.5f, 0.0f, 0.0f}
    ) const;
};

} // namespace mb
