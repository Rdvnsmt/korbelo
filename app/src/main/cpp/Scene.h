#pragma once

#include "VecMath.h"
#include "Mesh.h"
#include "Types.h"

#include <cstdint>
#include <string>
#include <vector>

namespace mb {

struct SceneObject {
    int32_t id = 0;
    std::string name;
    bool visible = true;
    bool mirrorX = false;
    bool smoothShading = false;
    float autoSmoothAngleDeg = 35.0f;
    bool solidifyEnabled = false;
    float solidifyThickness = 0.08f;
    bool subsurfEnabled = false;
    int subsurfLevels = 1;
    bool subsurfSimple = false;
    bool arrayEnabled = false;
    int arrayCount = 3;
    Vec3 arrayOffset{1.5f, 0.0f, 0.0f};
    std::vector<uint8_t> baseColorTexRgba;
    int baseColorTexW = 0;
    int baseColorTexH = 0;
    uint64_t baseColorTexVersion = 0;
    Transform transform;
    EditableMesh mesh;

    EditableMesh buildEvaluatedMesh(bool includeMirror = true, bool includeSubsurf = true) const;
};

class Scene {
public:
    static constexpr size_t kMinUndoSteps = 10;
    static constexpr size_t kMaxUndoSteps = 64;
    static constexpr size_t kDefaultUndoSteps = 32;

    Scene();

    // Undo / Redo
    void setMaxUndoSteps(size_t limit);
    size_t getMaxUndoSteps() const { return maxUndoSteps_; }
    void pushUndo();
    bool undo();
    bool redo();
    bool canUndo() const;
    bool canRedo() const;
    void clearUndo();

    // Object management
    int32_t addPrimitive(PrimitiveType type);
    int32_t addImportedMesh(const std::string& name, EditableMesh mesh);
    SceneObject* getActiveObject();
    const SceneObject* getActiveObject() const;
    SceneObject* findObject(int32_t id);
    const SceneObject* findObject(int32_t id) const;
    void setActiveObjectId(int32_t id);
    int32_t getActiveObjectId() const;
    const std::vector<SceneObject>& getObjects() const;
    std::vector<SceneObject>& getObjects();

    bool setObjectVisible(int32_t id, bool visible);
    bool deleteObject(int32_t id);
    int32_t duplicateActive();
    int32_t joinAllVisible();
    int32_t separateSelectedFaces();
    bool renameObject(int32_t id, const std::string& name);
    bool setActiveMirrorX(bool enabled);
    bool applyActiveMirrorX();
    bool setActiveSmoothShading(bool enabled);
    bool setActiveAutoSmoothAngle(float angleDeg);
    bool setActiveSolidify(bool enabled, float thickness);
    bool applyActiveSolidify();
    bool applyActiveTransform();
    bool setActiveOrigin(int mode);
    bool isolateObject(int32_t id);
    bool setActiveSubsurf(bool enabled, int levels, bool simple);
    bool applyActiveSubsurf();
    bool setActiveArray(bool enabled, int count, const Vec3& offset);
    bool applyActiveArray();
    void clearAndReplace(std::vector<SceneObject> objects, int32_t activeId, int32_t nextId);

    // Stats & serialization
    SceneStats getStats(SelectionMode mode) const;
    std::string buildStateJson(SelectionMode mode, ToolType tool, bool wireframe, bool orthographic = false) const;

private:
    struct Snapshot {
        std::vector<SceneObject> objects;
        int32_t activeObjectId = -1;
        int32_t nextId = 1;
    };

    std::string makeUniqueName(const std::string& base) const;
    static std::string primitiveBaseName(PrimitiveType type);
    static std::string escapeJson(const std::string& s);

    std::vector<SceneObject> objects_;
    int32_t activeObjectId_ = 1;
    int32_t nextId_ = 2;

    size_t maxUndoSteps_ = kDefaultUndoSteps;
    std::vector<Snapshot> undoStack_;
    std::vector<Snapshot> redoStack_;
};

} // namespace mb
