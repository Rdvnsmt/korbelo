#pragma once

#include "Camera.h"
#include "Renderer.h"
#include "Scene.h"
#include "Types.h"

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace mb {

class Engine {
public:
    Engine();

    void onSurfaceCreated();
    void onSurfaceChanged(int width, int height);
    void render();

    void stylusDown(float x, float y, float pressure, bool multiSelect);
    void stylusMove(float x, float y, float pressure);
    void stylusUp(float x, float y);
    void boxSelect(float x0, float y0, float x1, float y1, bool multiSelect);

    void orbit(float dx, float dy);
    void pan(float dx, float dy);
    void zoom(float scaleFactor);
    void setCameraPreset(int preset);
    bool toggleOrthographic();
    void setOrthographic(bool ortho);
    void focusSelected();
    void getCameraAngles(float& outYaw, float& outPitch) const;

    void setSelectionMode(int mode);
    void setTool(int tool);
    void setPaintColor(uint32_t rgba);
    void setWireframe(bool enabled);
    void setXRay(bool enabled);
    void setShadingMode(int mode);
    void setReferenceImage(const uint8_t* rgba, int width, int height, int axis, float opacity, float scale);
    void clearReferenceImage();
    void setBrushSelect(bool enabled);
    void setShowGrid(bool enabled);
    void setSnapIncrement(bool enabled);
    void setPrecisionMod(bool enabled);
    bool setActiveTransform(
        float px, float py, float pz,
        float rx, float ry, float rz,
        float sx, float sy, float sz,
        bool pushUndo
    );
    void setViewportBgColor(float r, float g, float b);
    void setMaxUndoSteps(int limit);
    void setAutoPerspective(bool enabled);
    void setOrbitSensitivity(float s);
    void setInvertOrbitY(bool inv);

    int32_t addPrimitive(int type);
    void selectObject(int32_t id);
    void setObjectVisible(int32_t id, bool visible);
    void deleteObject(int32_t id);
    int32_t duplicateActive();
    int32_t joinAllVisible();
    int32_t separateSelectedFaces();
    void renameObject(int32_t id, const std::string& name);
    void setActiveMirrorX(bool enabled);
    void applyActiveMirrorX();
    void setActiveSmoothShading(bool enabled);
    bool setActiveSubsurf(bool enabled, int levels, bool simple);
    bool applyActiveSubsurf();
    bool setActiveArray(bool enabled, int count, float ox, float oy, float oz);
    bool applyActiveArray();
    bool setActiveAutoSmoothAngle(float angleDeg);
    bool setActiveSolidify(bool enabled, float thickness);
    bool applyActiveSolidify();
    bool applyActiveTransform();
    bool setActiveOrigin(int mode);
    bool isolateObject(int32_t id);
    void setPivotMode(int mode);
    int getPivotMode() const { return static_cast<int>(pivotMode_); }
    void setSculptBrush(int brush);
    void setSculptParams(float radius, float strength, bool invert, bool symmetryX);
    void clearSculptMask();
    bool remeshActive(float targetEdgeLen);
    void stylusHover(float x, float y);
    bool setSelectedEdgeCrease(float crease);

    void extrude(float amount);
    void inset(float amount, bool individual = false, float depth = 0.0f);
    void bevel(float amount, int segments = 1, bool clampOverlap = true);
    bool beginModalOp(int opKind);
    void confirmModalOp();
    void cancelModalOp();
    bool resetOrConfirmDefaultModalOp();
    void setModalLoopCutParams(float spread, int segments);
    void setModalInsetParams(float thickness, float depth, bool individual);
    std::string getModalInfo() const;
    std::string getGizmoHudInfo() const;
    bool subdivide(int cuts = 1, float smoothness = 0.0f);
    bool toSphere(float factor = 1.0f);
    bool circleSelected(float influence = 1.0f, float radiusScale = 1.0f, bool flatten = true, bool regular = true);
    bool smoothVertices(float factor = 0.5f, int iterations = 1);
    bool decimate(float ratio = 0.5f);
    bool bridgeEdgeLoops(int cuts = 0, int twist = 0, bool cubic = false, float strength = 1.0f);
    bool triangulate();
    bool trisToQuads(float maxAngleDeg = 30.0f);
    bool flipNormals();
    bool connectVertices();
    bool dissolveSelected();
    bool hasSelectedVertexPair() const;
    bool knifeCutLine(float x0, float y0, float x1, float y1, bool snapStart = true, bool snapEnd = true);
    bool getProjectedAxesAtScreen(float x, float y, float outDirs[6]) const;
    bool snapScreenToVertex(float x, float y, float radiusPx, float& outX, float& outY) const;
    bool adjustLastOp(float f1, float f2, int i1, int i2);
    void clearLastOp();
    std::string getLastOpJson() const;
    void mergeSelectedVertices();
    int32_t mergeByDistance(float threshold);
    bool fillSelected();
    bool gridFillSelected();
    void deleteSelected();
    void fillSelectedFacesColor(uint32_t rgba);
    void selectAll();
    void clearSelection();
    void invertSelection();
    bool selectLoop();
    bool selectEdgeRing();
    bool selectLinked();
    bool growSelection();
    bool shrinkSelection();
    bool undo();
    bool redo();

    std::string getStateJson() const;
    std::string exportOBJ() const;
    std::string exportOBJ(const ExportOptions& opts) const;
    std::vector<uint8_t> exportGLB(bool useTextureAtlas = true) const;
    std::vector<uint8_t> exportGLB(const ExportOptions& opts) const;
    std::vector<uint8_t> saveProject() const;
    bool loadProject(const uint8_t* data, size_t size);
    int32_t importModel(
        const uint8_t* data,
        size_t size,
        const std::string& filenameHint,
        bool replaceScene,
        const uint8_t* baseColorRgba = nullptr,
        int baseColorW = 0,
        int baseColorH = 0
    );

private:
    enum class DragKind {
        NONE,
        GIZMO,
        PAINT,
        SCULPT,
        MODAL_OP,
        BRUSH_SELECT
    };

    void confirmModalOpLocked();
    void cancelModalOpLocked();
    void clearLastOpLocked();
    bool updateSculptCursorAtLocked(float x, float y, Vec3* outLocalHit = nullptr, Vec3* outLocalNormal = nullptr);
    bool applySculptDabAtLocked(float x, float y, float pressure);
    void applyModalDeltaLocked(float x, float y);
    void applyBrushSelectAt(float x, float y);
    bool isWorldPointVisible(const SceneObject& obj, const Vec3& worldPt, float screenX, float screenY) const;
    bool snapScreenToVertexLocked(float x, float y, float radiusPx, float& outX, float& outY, int32_t* outVertIdx = nullptr) const;

    bool computeGizmoOrigin(const SceneObject* obj, Vec3& outOrigin, Vec3& outLocalPivot) const;
    GizmoAxis hitTestGizmo(const Ray& ray, const Vec3& origin, float gizmoScale) const;
    static Vec3 axisVector(GizmoAxis axis);

    bool raycastFaceOnMesh(
        const EditableMesh& mesh,
        const Mat4& model,
        const Ray& worldRay,
        size_t& outFaceIndex,
        float& outWorldDist,
        Vec3* outLocalHit = nullptr
    ) const;
    bool raycastFace(const SceneObject& obj, const Ray& worldRay, size_t& outFaceIndex, float& outWorldDist) const;
    bool pickObject(const Ray& worldRay, int32_t& outObjId, size_t& outFaceIndex) const;
    bool pickPaintTarget(const Ray& worldRay, int32_t& outObjId, size_t& outFaceIndex) const;
    bool pickVertexScreen(const SceneObject& obj, float x, float y, float radiusPx, size_t& outVertIndex) const;
    bool pickEdgeScreen(const SceneObject& obj, float x, float y, float radiusPx, EdgeKey& outEdge) const;
    bool pickEdgeScreenOnMesh(
        const EditableMesh& mesh,
        const Mat4& model,
        float x,
        float y,
        float radiusPx,
        EdgeKey& outEdge,
        float* outSlideT = nullptr
    ) const;
    bool pickLoopCutEdgeOnMesh(
        const EditableMesh& mesh,
        const Mat4& model,
        float x,
        float y,
        float fallbackRadiusPx,
        EdgeKey& outEdge
    ) const;
    void pickVerticesScreenAll(const SceneObject& obj, float x, float y, float radiusPx, std::vector<size_t>& outVerts) const;
    void pickEdgesScreenAll(const SceneObject& obj, float x, float y, float radiusPx, std::vector<EdgeKey>& outEdges) const;
    void raycastFacesAll(const SceneObject& obj, const Ray& worldRay, std::vector<size_t>& outFaces) const;

    void applyPaintAt(float x, float y, bool pushUndoIfNeeded);
    void updateGizmoDrag(float x, float y);

    mutable std::mutex mutex_;

    Scene scene_;
    Camera camera_;
    Renderer renderer_;

    SelectionMode selectionMode_ = SelectionMode::OBJECT;
    ToolType tool_ = ToolType::SELECT;
    uint32_t paintColorRGBA_ = 0xE86A33FF;
    bool showWireframe_ = false;
    bool xrayMode_ = false;
    ShadingMode shadingMode_ = ShadingMode::CLAY;
    RefImageState refImage_{};
    bool brushSelectEnabled_ = false;
    bool showGrid_ = true;
    bool snapIncrementEnabled_ = false;
    bool precisionModEnabled_ = false;
    PivotMode pivotMode_ = PivotMode::MEDIAN;

    int width_ = 1;
    int height_ = 1;

    // Active drag state
    DragKind dragKind_ = DragKind::NONE;
    GizmoAxis dragAxis_ = GizmoAxis::NONE;
    GizmoAxis hoveredAxis_ = GizmoAxis::NONE;
    bool dragPushedUndo_ = false;

    Vec3 dragOrigin_{0.0f, 0.0f, 0.0f};
    Vec3 dragLocalPivot_{0.0f, 0.0f, 0.0f};
    Vec3 dragPlaneNormal_{0.0f, 1.0f, 0.0f};
    Vec3 dragStartHit_{0.0f, 0.0f, 0.0f};
    Vec2 dragStartScreen_{0.0f, 0.0f};
    float dragGizmoScale_ = 1.0f;

    Transform dragStartTransform_{};
    std::vector<uint32_t> dragSelectedVertIndices_;
    std::vector<Vec3> dragStartVertices_;
    std::vector<Vec3> dragVertPivots_;
    std::string gizmoHudText_;

    // Level 1 Sculpt mode state
    SculptBrush sculptBrush_ = SculptBrush::DRAW;
    float sculptRadius_ = 0.30f;
    float sculptStrength_ = 0.50f;
    bool sculptInvert_ = false;
    bool sculptSymmetryX_ = true;
    SculptCursorState sculptCursor_{};
    Vec2 sculptLastScreen_{0.0f, 0.0f};
    std::vector<Vec3> sculptGrabStartVerts_;
    std::vector<std::pair<uint32_t, float>> sculptGrabWeights_;
    std::vector<std::pair<uint32_t, float>> sculptGrabSymWeights_;
    Vec3 sculptGrabStartWorld_{0.0f, 0.0f, 0.0f};
    Vec3 sculptGrabPlaneNormal_{0.0f, 0.0f, 1.0f};

    // Interactive modal operation state (Extrude / Inset / Bevel)
    ModalOpKind modalKind_ = ModalOpKind::NONE;
    float modalValue_ = 0.0f;
    float modalDragStartValue_ = 0.0f;
    bool modalDidDrag_ = false;
    EditableMesh modalBaseMesh_;
    Vec3 modalExtrudeLocalNormal_{0.0f, 1.0f, 0.0f};
    Vec3 modalExtrudeWorldNormal_{0.0f, 1.0f, 0.0f};
    std::vector<uint32_t> modalExtrudeVerts_;
    std::vector<Vec3> modalExtrudeBasePositions_;
    std::vector<Vec3> modalExtrudeVertDirs_;
    Vec3 modalScalePivot_{0.0f, 0.0f, 0.0f};
    bool modalLoopCutHasSeed_ = false;
    bool modalLoopCutJustPicked_ = false;
    EdgeKey modalLoopCutSeed_{};
    float modalLoopCutSpread_ = 0.0f;
    int modalLoopCutSegments_ = 1;
    bool modalInsetIndividual_ = false;
    float modalInsetDepth_ = 0.0f;

    // Adjust Last Operation (Blender bottom-left redo panel)
    LastOpKind lastOpKind_ = LastOpKind::NONE;
    int32_t lastOpObjId_ = -1;
    SelectionMode lastOpMode_ = SelectionMode::OBJECT;
    EditableMesh lastOpBaseMesh_;
    EdgeKey lastOpLoopCutSeed_{};
    float lastOpF1_ = 0.0f;
    float lastOpF2_ = 0.0f;
    int lastOpI1_ = 1;
    int lastOpI2_ = 0;
};

} // namespace mb
