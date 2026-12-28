#include "Scene.h"

#include <algorithm>
#include <cstdio>
#include <sstream>
#include <unordered_set>

namespace mb {

Scene::Scene() {
    SceneObject cube;
    cube.id = 1;
    cube.name = "K\xC3\xBCp"; // "Küp" in UTF-8
    cube.visible = true;
    cube.mirrorX = false;
    cube.smoothShading = false;
    cube.mesh = EditableMesh::createCube();
    objects_.push_back(std::move(cube));
    activeObjectId_ = 1;
    nextId_ = 2;
}

std::string Scene::primitiveBaseName(PrimitiveType type) {
    switch (type) {
        case PrimitiveType::CUBE:     return "K\xC3\xBCp";     // Küp
        case PrimitiveType::SPHERE:   return "K\xC3\xBCre";    // Küre
        case PrimitiveType::CYLINDER: return "Silindir";
        case PrimitiveType::CONE:     return "Koni";
        case PrimitiveType::PLANE:    return "D\xC3\xBCzlem";  // Düzlem
        case PrimitiveType::TORUS:    return "Torus";
    }
    return "Nesne";
}

std::string Scene::makeUniqueName(const std::string& base) const {
    std::unordered_set<std::string> existing;
    existing.reserve(objects_.size());
    for (const SceneObject& obj : objects_) {
        existing.insert(obj.name);
    }
    if (existing.count(base) == 0) return base;
    for (int i = 2; i < 10000; ++i) {
        std::string candidate = base + " " + std::to_string(i);
        if (existing.count(candidate) == 0) return candidate;
    }
    return base + " " + std::to_string(nextId_);
}

std::string Scene::escapeJson(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '\"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

void Scene::setMaxUndoSteps(size_t limit) {
    maxUndoSteps_ = std::clamp(limit, kMinUndoSteps, kMaxUndoSteps);
    while (undoStack_.size() > maxUndoSteps_) {
        undoStack_.erase(undoStack_.begin());
    }
}

void Scene::pushUndo() {
    Snapshot snap;
    snap.objects = objects_;
    snap.activeObjectId = activeObjectId_;
    snap.nextId = nextId_;
    undoStack_.push_back(std::move(snap));
    while (undoStack_.size() > maxUndoSteps_) {
        undoStack_.erase(undoStack_.begin());
    }
    redoStack_.clear();
}

bool Scene::undo() {
    if (undoStack_.empty()) return false;
    Snapshot cur;
    cur.objects = objects_;
    cur.activeObjectId = activeObjectId_;
    cur.nextId = nextId_;
    redoStack_.push_back(std::move(cur));

    Snapshot prev = std::move(undoStack_.back());
    undoStack_.pop_back();
    objects_ = std::move(prev.objects);
    activeObjectId_ = prev.activeObjectId;
    nextId_ = prev.nextId;
    return true;
}

bool Scene::redo() {
    if (redoStack_.empty()) return false;
    Snapshot cur;
    cur.objects = objects_;
    cur.activeObjectId = activeObjectId_;
    cur.nextId = nextId_;
    undoStack_.push_back(std::move(cur));

    Snapshot next = std::move(redoStack_.back());
    redoStack_.pop_back();
    objects_ = std::move(next.objects);
    activeObjectId_ = next.activeObjectId;
    nextId_ = next.nextId;
    return true;
}

bool Scene::canUndo() const {
    return !undoStack_.empty();
}

bool Scene::canRedo() const {
    return !redoStack_.empty();
}

void Scene::clearUndo() {
    undoStack_.clear();
    redoStack_.clear();
}

int32_t Scene::addPrimitive(PrimitiveType type) {
    SceneObject obj;
    obj.id = nextId_++;
    obj.name = makeUniqueName(primitiveBaseName(type));
    obj.visible = true;
    obj.mirrorX = false;
    obj.smoothShading = (type == PrimitiveType::SPHERE || type == PrimitiveType::TORUS);
    obj.mesh = EditableMesh::createPrimitive(type);
    int32_t id = obj.id;
    objects_.push_back(std::move(obj));
    activeObjectId_ = id;
    return id;
}

int32_t Scene::addImportedMesh(const std::string& name, EditableMesh mesh) {
    SceneObject obj;
    obj.id = nextId_++;
    obj.name = makeUniqueName(name.empty() ? "Imported" : name);
    obj.visible = true;
    obj.mirrorX = false;
    obj.smoothShading = false;
    mesh.ensureSelectionArrays();
    mesh.markDirty();
    obj.mesh = std::move(mesh);
    int32_t id = obj.id;
    objects_.push_back(std::move(obj));
    activeObjectId_ = id;
    return id;
}

SceneObject* Scene::getActiveObject() {
    return findObject(activeObjectId_);
}

const SceneObject* Scene::getActiveObject() const {
    return findObject(activeObjectId_);
}

SceneObject* Scene::findObject(int32_t id) {
    for (SceneObject& obj : objects_) {
        if (obj.id == id) return &obj;
    }
    return nullptr;
}

const SceneObject* Scene::findObject(int32_t id) const {
    for (const SceneObject& obj : objects_) {
        if (obj.id == id) return &obj;
    }
    return nullptr;
}

void Scene::setActiveObjectId(int32_t id) {
    if (findObject(id) != nullptr) {
        activeObjectId_ = id;
    } else if (id < 0) {
        activeObjectId_ = -1;
    }
}

int32_t Scene::getActiveObjectId() const {
    return activeObjectId_;
}

const std::vector<SceneObject>& Scene::getObjects() const {
    return objects_;
}

std::vector<SceneObject>& Scene::getObjects() {
    return objects_;
}

bool Scene::setObjectVisible(int32_t id, bool visible) {
    SceneObject* obj = findObject(id);
    if (!obj) return false;
    obj->visible = visible;
    return true;
}

bool Scene::deleteObject(int32_t id) {
    auto it = std::find_if(objects_.begin(), objects_.end(), [id](const SceneObject& o) {
        return o.id == id;
    });
    if (it == objects_.end()) return false;
    objects_.erase(it);
    if (activeObjectId_ == id) {
        activeObjectId_ = objects_.empty() ? -1 : objects_.front().id;
    }
    return true;
}

int32_t Scene::duplicateActive() {
    const SceneObject* src = getActiveObject();
    if (!src) return -1;
    SceneObject copy = *src;
    copy.id = nextId_++;
    copy.name = makeUniqueName(src->name);
    copy.mesh.markDirty();
    int32_t id = copy.id;
    objects_.push_back(std::move(copy));
    activeObjectId_ = id;
    return id;
}

EditableMesh SceneObject::buildEvaluatedMesh(bool includeMirror, bool includeSubsurf) const {
    EditableMesh result = (includeMirror && mirrorX)
        ? mesh.buildMirroredCopy(true)
        : mesh;
    if (solidifyEnabled && solidifyThickness > 1e-4f) {
        result = result.buildSolidifiedCopy(solidifyThickness, -1.0f);
    }
    if (includeSubsurf && subsurfEnabled && subsurfLevels > 0) {
        result = result.buildSubdividedCopy(subsurfLevels, subsurfSimple);
    }
    if (arrayEnabled && arrayCount > 1) {
        result = result.buildArrayCopy(arrayCount, arrayOffset);
    }
    return result;
}

int32_t Scene::joinAllVisible() {
    std::vector<size_t> visibleIndices;
    for (size_t i = 0; i < objects_.size(); ++i) {
        if (objects_[i].visible) visibleIndices.push_back(i);
    }
    if (visibleIndices.size() < 2) return -1;

    SceneObject joined;
    joined.id = nextId_++;
    joined.name = makeUniqueName("Birle\xC5\x9Fik"); // "Birleşik"
    joined.visible = true;
    joined.mirrorX = false;
    joined.smoothShading = false;

    for (size_t idx : visibleIndices) {
        const SceneObject& src = objects_[idx];
        EditableMesh baked = src.buildEvaluatedMesh(true, true);
        Mat4 mat = src.transform.toMatrix();
        uint32_t baseVertex = static_cast<uint32_t>(joined.mesh.vertices.size());

        for (const Vec3& v : baked.vertices) {
            joined.mesh.vertices.push_back(transformPoint(mat, v));
            joined.mesh.selectedVertices.push_back(false);
        }
        for (const Face& f : baked.faces) {
            Face nf;
            nf.colorRGBA = f.colorRGBA;
            nf.selected = false;
            nf.indices.reserve(f.indices.size());
            for (uint32_t vi : f.indices) {
                nf.indices.push_back(baseVertex + vi);
            }
            joined.mesh.faces.push_back(std::move(nf));
        }
    }

    joined.mesh.ensureSelectionArrays();
    joined.mesh.markDirty();

    objects_.erase(
        std::remove_if(objects_.begin(), objects_.end(), [](const SceneObject& o) { return o.visible; }),
        objects_.end()
    );

    int32_t newId = joined.id;
    objects_.push_back(std::move(joined));
    activeObjectId_ = newId;
    return newId;
}

int32_t Scene::separateSelectedFaces() {
    SceneObject* src = getActiveObject();
    if (!src) return -1;

    std::vector<Face> extracted;
    std::vector<Face> kept;
    for (const Face& f : src->mesh.faces) {
        if (f.selected) extracted.push_back(f);
        else kept.push_back(f);
    }
    if (extracted.empty() || kept.empty()) return -1;

    SceneObject part;
    part.id = nextId_++;
    part.name = makeUniqueName(src->name + " Par\xC3\xA7" "a"); // "Parça"
    part.visible = src->visible;
    part.mirrorX = src->mirrorX;
    part.smoothShading = src->smoothShading;
    part.autoSmoothAngleDeg = src->autoSmoothAngleDeg;
    part.solidifyEnabled = src->solidifyEnabled;
    part.solidifyThickness = src->solidifyThickness;
    part.subsurfEnabled = src->subsurfEnabled;
    part.subsurfLevels = src->subsurfLevels;
    part.subsurfSimple = src->subsurfSimple;
    part.transform = src->transform;
    part.mesh.vertices = src->mesh.vertices;
    part.mesh.faces = std::move(extracted);
    for (Face& f : part.mesh.faces) f.selected = false;
    part.mesh.ensureSelectionArrays();
    part.mesh.compactUnusedVertices();
    part.mesh.markDirty();

    src->mesh.faces = std::move(kept);
    src->mesh.clearSelection();
    src->mesh.compactUnusedVertices();
    src->mesh.markDirty();

    int32_t newId = part.id;
    objects_.push_back(std::move(part));
    activeObjectId_ = newId;
    return newId;
}

bool Scene::renameObject(int32_t id, const std::string& name) {
    SceneObject* obj = findObject(id);
    if (!obj || name.empty()) return false;
    obj->name = name;
    return true;
}

bool Scene::setActiveMirrorX(bool enabled) {
    SceneObject* obj = getActiveObject();
    if (!obj) return false;
    obj->mirrorX = enabled;
    obj->mesh.markDirty();
    return true;
}

bool Scene::applyActiveMirrorX() {
    SceneObject* obj = getActiveObject();
    if (!obj) return false;
    if (!obj->mirrorX) return false;
    obj->mesh = obj->mesh.buildMirroredCopy(true);
    obj->mirrorX = false;
    obj->mesh.markDirty();
    return true;
}

bool Scene::setActiveSmoothShading(bool enabled) {
    SceneObject* obj = getActiveObject();
    if (!obj) return false;
    obj->smoothShading = enabled;
    obj->mesh.markDirty();
    return true;
}

bool Scene::setActiveAutoSmoothAngle(float angleDeg) {
    SceneObject* obj = getActiveObject();
    if (!obj) return false;
    obj->autoSmoothAngleDeg = std::clamp(angleDeg, 0.0f, 180.0f);
    obj->mesh.markDirty();
    return true;
}

bool Scene::setActiveSolidify(bool enabled, float thickness) {
    SceneObject* obj = getActiveObject();
    if (!obj) return false;
    obj->solidifyEnabled = enabled;
    obj->solidifyThickness = std::clamp(thickness, 0.005f, 2.0f);
    obj->mesh.markDirty();
    return true;
}

bool Scene::applyActiveSolidify() {
    SceneObject* obj = getActiveObject();
    if (!obj || !obj->solidifyEnabled || obj->solidifyThickness <= 1e-4f) return false;
    obj->mesh = obj->mesh.buildSolidifiedCopy(obj->solidifyThickness, -1.0f);
    obj->solidifyEnabled = false;
    obj->mesh.markDirty();
    return true;
}

bool Scene::applyActiveTransform() {
    SceneObject* obj = getActiveObject();
    if (!obj) return false;
    Transform rs;
    rs.position = {0.0f, 0.0f, 0.0f};
    rs.rotationDeg = obj->transform.rotationDeg;
    rs.scale = obj->transform.scale;
    const Mat4 mat = rs.toMatrix();
    for (Vec3& v : obj->mesh.vertices) {
        v = transformPoint(mat, v);
    }
    const float detSign = obj->transform.scale.x * obj->transform.scale.y * obj->transform.scale.z;
    if (detSign < 0.0f) {
        for (Face& f : obj->mesh.faces) {
            std::reverse(f.indices.begin(), f.indices.end());
        }
    }
    obj->transform.rotationDeg = {0.0f, 0.0f, 0.0f};
    obj->transform.scale = {1.0f, 1.0f, 1.0f};
    obj->mesh.markDirty();
    return true;
}

bool Scene::setActiveOrigin(int mode) {
    SceneObject* obj = getActiveObject();
    if (!obj || obj->mesh.vertices.empty()) return false;
    if (mode == 2) {
        // World origin (0, 0, 0) preserving world positions and current rot/scale
        bool ok = false;
        const Mat4 invM = inverse(obj->transform.toMatrix(), &ok);
        const Vec3 localDelta = ok ? transformPoint(invM, {0.0f, 0.0f, 0.0f}) : (-obj->transform.position);
        for (Vec3& v : obj->mesh.vertices) {
            v -= localDelta;
        }
        obj->transform.position = {0.0f, 0.0f, 0.0f};
        obj->mesh.markDirty();
        return true;
    }
    const AABB box = obj->mesh.computeAABB();
    if (!box.isValid()) return false;
    const Vec3 center = (box.min + box.max) * 0.5f;
    const Vec3 localOrigin = (mode == 1) ? Vec3{center.x, box.min.y, center.z} : center;
    for (Vec3& v : obj->mesh.vertices) {
        v -= localOrigin;
    }
    const Mat4 M = obj->transform.toMatrix();
    obj->transform.position = transformPoint(M, localOrigin);
    obj->mesh.markDirty();
    return true;
}

bool Scene::isolateObject(int32_t id) {
    SceneObject* target = findObject(id);
    if (!target) return false;
    bool anyOtherVisible = false;
    for (const SceneObject& o : objects_) {
        if (o.id != id && o.visible) {
            anyOtherVisible = true;
            break;
        }
    }
    if (anyOtherVisible) {
        for (SceneObject& o : objects_) {
            o.visible = (o.id == id);
        }
        activeObjectId_ = id;
    } else {
        for (SceneObject& o : objects_) {
            o.visible = true;
        }
    }
    return true;
}

bool Scene::setActiveSubsurf(bool enabled, int levels, bool simple) {
    SceneObject* obj = getActiveObject();
    if (!obj) return false;
    obj->subsurfEnabled = enabled;
    obj->subsurfLevels = std::clamp(levels, 0, 4);
    obj->subsurfSimple = simple;
    obj->mesh.markDirty();
    return true;
}

bool Scene::setActiveArray(bool enabled, int count, const Vec3& offset) {
    SceneObject* obj = getActiveObject();
    if (!obj) return false;
    obj->arrayEnabled = enabled;
    obj->arrayCount = std::clamp(count, 1, 20);
    obj->arrayOffset = offset;
    return true;
}

bool Scene::applyActiveArray() {
    SceneObject* obj = getActiveObject();
    if (!obj || !obj->arrayEnabled || obj->arrayCount <= 1) return false;
    obj->mesh = obj->mesh.buildArrayCopy(obj->arrayCount, obj->arrayOffset);
    obj->arrayEnabled = false;
    obj->arrayCount = 1;
    obj->mesh.markDirty();
    return true;
}

bool Scene::applyActiveSubsurf() {
    SceneObject* obj = getActiveObject();
    if (!obj || !obj->subsurfEnabled || obj->subsurfLevels <= 0) return false;
    obj->mesh = obj->mesh.buildSubdividedCopy(obj->subsurfLevels, obj->subsurfSimple);
    obj->subsurfEnabled = false;
    obj->subsurfLevels = 1;
    obj->mesh.markDirty();
    return true;
}

void Scene::clearAndReplace(std::vector<SceneObject> objects, int32_t activeId, int32_t nextId) {
    objects_ = std::move(objects);
    activeObjectId_ = activeId;
    nextId_ = std::max(1, nextId);
    for (const SceneObject& o : objects_) {
        if (o.id >= nextId_) nextId_ = o.id + 1;
    }
    if (findObject(activeObjectId_) == nullptr) {
        activeObjectId_ = objects_.empty() ? -1 : objects_.front().id;
    }
}

SceneStats Scene::getStats(SelectionMode mode) const {
    SceneStats s;
    s.objectCount = static_cast<uint32_t>(objects_.size());

    for (const SceneObject& obj : objects_) {
        if (!obj.visible) continue;
        s.totalVertices += static_cast<uint32_t>(obj.mesh.vertices.size());
        s.totalFaces += static_cast<uint32_t>(obj.mesh.faces.size());
        for (const Face& f : obj.mesh.faces) {
            if (f.indices.size() >= 3) {
                s.totalTriangles += static_cast<uint32_t>(f.indices.size() - 2);
            }
        }
    }

    const SceneObject* active = getActiveObject();
    if (active) {
        if (mode == SelectionMode::OBJECT) {
            s.selectedCount = 1;
        } else if (mode == SelectionMode::VERTEX) {
            for (bool b : active->mesh.selectedVertices) {
                if (b) ++s.selectedCount;
            }
        } else if (mode == SelectionMode::EDGE) {
            s.selectedCount = static_cast<uint32_t>(active->mesh.selectedEdges.size());
        } else if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
            for (const Face& f : active->mesh.faces) {
                if (f.selected) ++s.selectedCount;
            }
        }
    }
    return s;
}

std::string Scene::buildStateJson(SelectionMode mode, ToolType tool, bool wireframe, bool orthographic) const {
    SceneStats stats = getStats(mode);
    std::ostringstream oss;
    oss << "{";
    oss << "\"activeObjectId\":" << activeObjectId_ << ",";
    oss << "\"selectionMode\":" << static_cast<int32_t>(mode) << ",";
    oss << "\"tool\":" << static_cast<int32_t>(tool) << ",";
    oss << "\"wireframe\":" << (wireframe ? "true" : "false") << ",";
    oss << "\"orthographic\":" << (orthographic ? "true" : "false") << ",";
    const SceneObject* activeObj = getActiveObject();
    const float selCrease = activeObj ? activeObj->mesh.getAverageSelectedEdgeCrease(mode) : 0.0f;
    oss << "\"canUndo\":" << (canUndo() ? "true" : "false") << ",";
    oss << "\"canRedo\":" << (canRedo() ? "true" : "false") << ",";
    oss << "\"selectedEdgeCrease\":" << selCrease << ",";
    if (activeObj) {
        const auto& p = activeObj->transform.position;
        const auto& r = activeObj->transform.rotationDeg;
        const auto& s = activeObj->transform.scale;
        oss << "\"activeTransform\":{"
            << "\"pos\":[" << p.x << "," << p.y << "," << p.z << "],"
            << "\"rot\":[" << r.x << "," << r.y << "," << r.z << "],"
            << "\"scale\":[" << s.x << "," << s.y << "," << s.z << "]"
            << "},";
    }
    oss << "\"stats\":{"
        << "\"objectCount\":" << stats.objectCount << ","
        << "\"totalVertices\":" << stats.totalVertices << ","
        << "\"totalFaces\":" << stats.totalFaces << ","
        << "\"totalTriangles\":" << stats.totalTriangles << ","
        << "\"selectedCount\":" << stats.selectedCount
        << "},";
    oss << "\"objects\":[";
    for (size_t i = 0; i < objects_.size(); ++i) {
        const SceneObject& o = objects_[i];
        if (i > 0) oss << ",";
        oss << "{"
            << "\"id\":" << o.id << ","
            << "\"name\":\"" << escapeJson(o.name) << "\","
            << "\"visible\":" << (o.visible ? "true" : "false") << ","
            << "\"mirrorX\":" << (o.mirrorX ? "true" : "false") << ","
            << "\"smoothShading\":" << (o.smoothShading ? "true" : "false") << ","
            << "\"autoSmoothAngle\":" << o.autoSmoothAngleDeg << ","
            << "\"solidifyEnabled\":" << (o.solidifyEnabled ? "true" : "false") << ","
            << "\"solidifyThickness\":" << o.solidifyThickness << ","
            << "\"subsurfEnabled\":" << (o.subsurfEnabled ? "true" : "false") << ","
            << "\"subsurfLevels\":" << o.subsurfLevels << ","
            << "\"subsurfSimple\":" << (o.subsurfSimple ? "true" : "false") << ","
            << "\"arrayEnabled\":" << (o.arrayEnabled ? "true" : "false") << ","
            << "\"arrayCount\":" << o.arrayCount << ","
            << "\"arrayOffset\":[" << o.arrayOffset.x << "," << o.arrayOffset.y << "," << o.arrayOffset.z << "],"
            << "\"verts\":" << o.mesh.vertices.size() << ","
            << "\"faces\":" << o.mesh.faces.size()
            << "}";
    }
    oss << "]}";
    return oss.str();
}

} // namespace mb
