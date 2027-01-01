#include "Camera.h"
#include "Exporter.h"
#include "Importer.h"
#include "VecMath.h"
#include "Mesh.h"
#include "ProjectIO.h"
#include "Scene.h"
#include "Types.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <string>
#include <vector>

using namespace mb;

static int gPassed = 0;
static int gFailed = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "FAIL [" << __LINE__ << "]: " << (msg) << "\n";                           \
            ++gFailed;                                                                             \
            return;                                                                                \
        }                                                                                          \
    } while (0)

static bool isFiniteVec3(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

static uint32_t readU32LE(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

static void pass(const char* name) {
    std::cout << "PASS: " << name << "\n";
    ++gPassed;
}

static void testMath() {
    Mat4 m = translate({3.0f, -2.0f, 5.0f}) * rotateEulerXYZ({20.0f, -35.0f, 15.0f}) * scale({2.0f, 0.5f, 1.5f});
    bool ok = false;
    Mat4 inv = inverse(m, &ok);
    CHECK(ok, "Matrix inverse should succeed");
    Mat4 prod = m * inv;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            float expected = (r == c) ? 1.0f : 0.0f;
            CHECK(std::fabs(prod(r, c) - expected) < 1e-4f, "M * M^-1 must be identity");
        }
    }

    Ray hitRay{{0.0f, 0.0f, 5.0f}, {0.0f, 0.0f, -1.0f}};
    float t = 0.0f;
    CHECK(rayIntersectsTriangle(hitRay, {-1, -1, 0}, {1, -1, 0}, {0, 1, 0}, t), "Ray should hit triangle");
    CHECK(std::fabs(t - 5.0f) < 1e-4f, "Ray hit distance should be 5");

    Ray missRay{{5.0f, 5.0f, 5.0f}, {0.0f, 0.0f, -1.0f}};
    CHECK(!rayIntersectsTriangle(missRay, {-1, -1, 0}, {1, -1, 0}, {0, 1, 0}, t), "Ray should miss triangle");

    float d = rayToSegmentDist(hitRay, {2.0f, 0.0f, 0.0f}, {2.0f, 2.0f, 0.0f});
    CHECK(std::fabs(d - 2.0f) < 1e-4f, "Ray-segment distance should be 2");

    pass("testMath");
}

static void testPrimitives() {
    PrimitiveType types[] = {
        PrimitiveType::CUBE,
        PrimitiveType::SPHERE,
        PrimitiveType::CYLINDER,
        PrimitiveType::CONE,
        PrimitiveType::PLANE,
        PrimitiveType::TORUS
    };
    for (PrimitiveType pt : types) {
        EditableMesh mesh = EditableMesh::createPrimitive(pt);
        CHECK(!mesh.vertices.empty(), "Primitive vertices must not be empty");
        CHECK(!mesh.faces.empty(), "Primitive faces must not be empty");
        AABB box = mesh.computeAABB();
        CHECK(box.isValid(), "Primitive AABB must be valid");
        for (size_t fi = 0; fi < mesh.faces.size(); ++fi) {
            CHECK(mesh.faces[fi].indices.size() >= 3, "Face must have >= 3 indices");
            for (uint32_t idx : mesh.faces[fi].indices) {
                CHECK(idx < mesh.vertices.size(), "Face index must be in bounds");
            }
            Vec3 n = mesh.computeFaceNormal(fi);
            CHECK(isFiniteVec3(n), "Face normal must be finite");
            CHECK(length(n) > 0.5f, "Face normal must be non-zero");
        }
    }
    pass("testPrimitives");
}

static void testModelingOps() {
    // Extrude
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[0].selected = true;
        size_t oldFaces = m.faces.size();
        CHECK(m.extrudeSelectedFaces(0.4f), "Extrude should succeed");
        CHECK(m.faces.size() > oldFaces, "Extrude should add side faces");
        for (const auto& f : m.faces) {
            for (uint32_t i : f.indices) CHECK(i < m.vertices.size(), "Extrude index OOB");
        }
    }
    // Inset
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[0].selected = true;
        size_t oldFaces = m.faces.size();
        CHECK(m.insetSelectedFaces(0.25f), "Inset should succeed");
        CHECK(m.faces.size() > oldFaces, "Inset should add border faces");
        for (const auto& f : m.faces) {
            for (uint32_t i : f.indices) CHECK(i < m.vertices.size(), "Inset index OOB");
        }
    }
    // Bevel
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[0].selected = true;
        CHECK(m.bevelSelected(0.12f), "Bevel should succeed");
        for (const auto& f : m.faces) {
            CHECK(f.indices.size() >= 3, "Bevel face must have >= 3 verts");
            for (uint32_t i : f.indices) CHECK(i < m.vertices.size(), "Bevel index OOB");
        }
    }
    // Subdivide
    {
        EditableMesh m = EditableMesh::createCube();
        size_t oldFaces = m.faces.size();
        CHECK(m.subdivideSelectedFaces(), "Subdivide all should succeed");
        CHECK(m.faces.size() == oldFaces * 4, "Subdivide cube should quadruple face count");
    }
    // Merge
    {
        EditableMesh m = EditableMesh::createCube();
        m.ensureSelectionArrays();
        m.selectedVertices[0] = true;
        m.selectedVertices[1] = true;
        size_t oldVerts = m.vertices.size();
        CHECK(m.mergeSelectedVertices(SelectionMode::VERTEX), "Merge should succeed");
        CHECK(m.vertices.size() < oldVerts, "Merge should reduce vertex count");
    }
    // Delete
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[0].selected = true;
        CHECK(m.deleteSelected(SelectionMode::FACE), "Delete face should succeed");
        CHECK(m.faces.size() == 5, "Deleting 1 cube face should leave 5");
    }
    // Paint & Mirror
    {
        EditableMesh m = EditableMesh::createCube();
        m.paintFace(0, 0xFF0000FFu, false);
        CHECK(m.faces[0].colorRGBA == 0xFF0000FFu, "Paint face color mismatch");
        EditableMesh mirrored = m.buildMirroredCopy(true);
        CHECK(mirrored.faces.size() >= m.faces.size(), "Mirrored copy must have faces");
    }
    pass("testModelingOps");
}

static void testSceneAndUndo() {
    Scene scene;
    CHECK(scene.getObjects().size() == 1, "Default scene must start with 1 object");

    scene.pushUndo();
    int32_t sphereId = scene.addPrimitive(PrimitiveType::SPHERE);
    CHECK(scene.getObjects().size() == 2, "Add sphere should make 2 objects");
    CHECK(scene.getActiveObjectId() == sphereId, "Added primitive should be active");

    CHECK(scene.canUndo(), "Should be able to undo");
    CHECK(scene.undo(), "Undo should succeed");
    CHECK(scene.getObjects().size() == 1, "Undo should restore 1 object");

    CHECK(scene.canRedo(), "Should be able to redo");
    CHECK(scene.redo(), "Redo should succeed");
    CHECK(scene.getObjects().size() == 2, "Redo should restore 2 objects");

    const Vec3 origPos = scene.getActiveObject()->transform.position;
    int32_t dupId = scene.duplicateActive();
    CHECK(dupId > 0 && scene.getObjects().size() == 3, "Duplicate should add object");
    CHECK(length(scene.getActiveObject()->transform.position - origPos) < 1e-5f, "Duplicate object should stay in-place");

    SceneObject* active = scene.getActiveObject();
    CHECK(active != nullptr, "Active object must exist");
    active->mesh.faces[0].selected = true;
    int32_t sepId = scene.separateSelectedFaces();
    CHECK(sepId > 0 && scene.getObjects().size() == 4, "Separate should create new object");

    int32_t joinedId = scene.joinAllVisible();
    CHECK(joinedId > 0 && scene.getObjects().size() == 1, "Join all visible should leave 1 object");

    std::string json = scene.buildStateJson(SelectionMode::OBJECT, ToolType::MOVE, false);
    CHECK(json.find("\"activeObjectId\"") != std::string::npos, "JSON missing activeObjectId");
    CHECK(json.find("\"totalTriangles\"") != std::string::npos, "JSON missing totalTriangles");
    CHECK(json.find("\"objects\"") != std::string::npos, "JSON missing objects");
    pass("testSceneAndUndo");
}

static void testProjectIO() {
    Scene src;
    src.addPrimitive(PrimitiveType::TORUS);
    src.getActiveObject()->transform.position = {1.5f, 2.0f, -0.5f};
    src.getActiveObject()->mirrorX = true;
    src.getActiveObject()->smoothShading = true;
    src.getActiveObject()->mesh.paintFace(0, 0x112233FFu, false);

    CameraState camIn;
    camIn.target = {0.5f, 1.0f, -0.25f};
    camIn.yaw = 1.23f;
    camIn.pitch = 0.45f;
    camIn.distance = 9.0f;
    camIn.fovDeg = 50.0f;

    std::vector<uint8_t> bytes = ProjectIO::serialize(src, camIn);
    CHECK(bytes.size() > 16, "Serialized project must be non-empty");

    Scene dst;
    CameraState camOut;
    CHECK(ProjectIO::deserialize(bytes.data(), bytes.size(), dst, camOut), "Deserialize should succeed");
    CHECK(dst.getObjects().size() == src.getObjects().size(), "Object count mismatch after reload");
    CHECK(std::fabs(camOut.distance - camIn.distance) < 1e-4f, "Camera distance mismatch");
    CHECK(dst.getActiveObject()->mirrorX == true, "mirrorX flag mismatch");
    CHECK(dst.getActiveObject()->smoothShading == true, "smoothShading flag mismatch");
    CHECK(dst.getActiveObject()->mesh.faces[0].colorRGBA == 0x112233FFu, "Face color mismatch");

    // Truncated / corrupt input must return false safely
    CHECK(!ProjectIO::deserialize(bytes.data(), 5, dst, camOut), "Truncated buffer must fail");
    std::vector<uint8_t> badMagic = bytes;
    badMagic[0] = 'X';
    CHECK(!ProjectIO::deserialize(badMagic.data(), badMagic.size(), dst, camOut), "Bad magic must fail");
    pass("testProjectIO");
}

static void testExporters() {
    Scene scene;
    scene.getActiveObject()->mesh.paintFace(0, 0xE63946FFu, false);
    scene.addPrimitive(PrimitiveType::CONE);

    // OBJ
    std::string obj = Exporter::exportOBJ(scene);
    CHECK(obj.find("o ") != std::string::npos, "OBJ missing object header");
    CHECK(obj.find("v ") != std::string::npos, "OBJ missing vertices");
    CHECK(obj.find("vn ") != std::string::npos, "OBJ missing normals");
    CHECK(obj.find("f ") != std::string::npos, "OBJ missing faces");

    // GLB binary validation — default PNG Texture Atlas mode
    std::vector<uint8_t> glb = Exporter::exportGLB(scene);
    CHECK(glb.size() >= 28, "GLB too small");
    uint32_t magic = readU32LE(glb.data());
    uint32_t version = readU32LE(glb.data() + 4);
    uint32_t totalLen = readU32LE(glb.data() + 8);
    CHECK(magic == 0x46546C67u, "GLB magic mismatch");
    CHECK(version == 2u, "GLB version must be 2");
    CHECK(totalLen == static_cast<uint32_t>(glb.size()), "GLB total length mismatch");

    uint32_t jsonLen = readU32LE(glb.data() + 12);
    uint32_t jsonType = readU32LE(glb.data() + 16);
    CHECK(jsonType == 0x4E4F534Au, "GLB chunk 0 must be JSON");
    CHECK((jsonLen % 4u) == 0u, "GLB JSON chunk must be 4-byte aligned");
    CHECK(20u + jsonLen + 8u <= glb.size(), "GLB JSON chunk overflows buffer");

    std::string json(reinterpret_cast<const char*>(glb.data() + 20), jsonLen);
    CHECK(json.find("\"POSITION\"") != std::string::npos, "GLB JSON missing POSITION");
    CHECK(json.find("\"NORMAL\"") != std::string::npos, "GLB JSON missing NORMAL");
    CHECK(json.find("\"TEXCOORD_0\"") != std::string::npos, "GLB atlas JSON missing TEXCOORD_0");
    CHECK(json.find("\"COLOR_0\"") == std::string::npos, "GLB atlas JSON must omit COLOR_0 to prevent double-tint");
    CHECK(json.find("\"baseColorTexture\"") != std::string::npos, "GLB atlas JSON missing baseColorTexture");
    CHECK(json.find("\"image/png\"") != std::string::npos, "GLB atlas JSON missing image/png");
    CHECK(json.find("\"indices\"") != std::string::npos, "GLB JSON missing indices");
    CHECK(json.find("\"roughnessFactor\"") != std::string::npos, "GLB JSON missing roughnessFactor");

    // Verify embedded PNG signature exists inside BIN chunk
    const size_t binStart = 20u + jsonLen + 8u;
    bool foundPngSig = false;
    const uint8_t pngSig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    for (size_t i = binStart; i + 8 <= glb.size(); ++i) {
        if (std::memcmp(glb.data() + i, pngSig, 8) == 0) {
            foundPngSig = true;
            break;
        }
    }
    CHECK(foundPngSig, "GLB atlas BIN chunk must contain valid embedded PNG signature");

    // GLB binary validation — Vertex Color (COLOR_0) mode still works
    ExportOptions vcOpts{};
    vcOpts.useTextureAtlas = false;
    std::vector<uint8_t> glbVc = Exporter::exportGLB(scene, vcOpts);
    CHECK(glbVc.size() >= 28, "GLB VC too small");
    uint32_t vcJsonLen = readU32LE(glbVc.data() + 12);
    std::string vcJson(reinterpret_cast<const char*>(glbVc.data() + 20), vcJsonLen);
    CHECK(vcJson.find("\"COLOR_0\"") != std::string::npos, "GLB VC JSON missing COLOR_0");
    CHECK(vcJson.find("\"baseColorTexture\"") == std::string::npos, "GLB VC JSON must not include baseColorTexture");

    size_t binHeader = 20u + jsonLen;
    uint32_t binLen = readU32LE(glb.data() + binHeader);
    uint32_t binType = readU32LE(glb.data() + binHeader + 4);
    CHECK(binType == 0x004E4942u, "GLB chunk 1 must be BIN");
    CHECK((binLen % 4u) == 0u, "GLB BIN chunk must be 4-byte aligned");
    CHECK(binHeader + 8u + binLen == glb.size(), "GLB BIN chunk size mismatch");

    // Filtered export (per-object selection & hidden override)
    const int32_t cubeId = scene.getObjects()[0].id;
    const std::string cubeName = scene.getObjects()[0].name;
    const int32_t coneId = scene.getObjects()[1].id;
    const std::string coneName = scene.getObjects()[1].name;
    scene.setObjectVisible(coneId, false);

    // Empty selectedObjectIds preserves onlyVisible = true
    std::string objVis = Exporter::exportOBJ(scene);
    CHECK(objVis.find("o " + cubeName) != std::string::npos, "OBJ visible export missing cube");
    CHECK(objVis.find("o " + coneName) == std::string::npos, "OBJ visible export must skip hidden cone");

    // Explicit filter exports only cube
    ExportOptions cubeOnlyOpts{};
    cubeOnlyOpts.selectedObjectIds = {cubeId};
    std::string objCube = Exporter::exportOBJ(scene, cubeOnlyOpts);
    CHECK(objCube.find("o " + cubeName) != std::string::npos, "OBJ filtered missing cube");
    CHECK(objCube.find("o " + coneName) == std::string::npos, "OBJ filtered must exclude cone");

    std::vector<uint8_t> glbCube = Exporter::exportGLB(scene, cubeOnlyOpts);
    CHECK(glbCube.size() >= 28, "GLB filtered too small");
    uint32_t glbCubeJsonLen = readU32LE(glbCube.data() + 12);
    std::string glbCubeJson(reinterpret_cast<const char*>(glbCube.data() + 20), glbCubeJsonLen);
    CHECK(glbCubeJson.find("\"" + cubeName + "\"") != std::string::npos, "GLB filtered missing cube");
    CHECK(glbCubeJson.find("\"" + coneName + "\"") == std::string::npos, "GLB filtered must exclude cone");

    // Explicit filter includes hidden object even when onlyVisible = true
    ExportOptions hiddenOnlyOpts{};
    hiddenOnlyOpts.onlyVisible = true;
    hiddenOnlyOpts.selectedObjectIds = {coneId};
    std::string objHidden = Exporter::exportOBJ(scene, hiddenOnlyOpts);
    CHECK(objHidden.find("o " + coneName) != std::string::npos, "OBJ explicit hidden export missing cone");
    CHECK(objHidden.find("o " + cubeName) == std::string::npos, "OBJ explicit hidden export must exclude cube");

    std::vector<uint8_t> glbHidden = Exporter::exportGLB(scene, hiddenOnlyOpts);
    CHECK(glbHidden.size() >= 28, "GLB explicit hidden too small");
    uint32_t glbHiddenJsonLen = readU32LE(glbHidden.data() + 12);
    std::string glbHiddenJson(reinterpret_cast<const char*>(glbHidden.data() + 20), glbHiddenJsonLen);
    CHECK(glbHiddenJson.find("\"" + coneName + "\"") != std::string::npos, "GLB explicit hidden missing cone");
    CHECK(glbHiddenJson.find("\"" + cubeName + "\"") == std::string::npos, "GLB explicit hidden must exclude cube");

    pass("testExporters");
}

static void testCamera() {
    Camera cam;
    Vec3 before = cam.getEyePosition();
    cam.orbit(120.0f, 30.0f);
    Vec3 after = cam.getEyePosition();
    CHECK(length(after - before) > 0.1f, "Camera orbit should move eye position");

    AABB box;
    box.expand({-1.0f, -1.0f, -1.0f});
    box.expand({1.0f, 1.0f, 1.0f});
    cam.focusOn(box);
    CHECK(cam.getState().distance > 0.5f && cam.getState().distance < 20.0f, "Focus distance out of range");

    Ray r = cam.screenToRay(640.0f, 360.0f, 1280.0f, 720.0f);
    CHECK(isFiniteVec3(r.origin) && isFiniteVec3(r.dir), "Screen ray must be finite");
    CHECK(std::fabs(length(r.dir) - 1.0f) < 1e-3f, "Screen ray direction must be normalized");
    pass("testCamera");
}

static bool checkAllEdgesManifold(const EditableMesh& m) {
    std::map<EdgeKey, int> counts;
    for (const auto& f : m.faces) {
        const size_t n = f.indices.size();
        if (n < 3) return false;
        for (size_t i = 0; i < n; ++i) {
            EdgeKey ek(f.indices[i], f.indices[(i + 1) % n]);
            counts[ek]++;
        }
    }
    for (const auto& kv : counts) {
        if (kv.second != 2) return false;
    }
    return !counts.empty();
}

static void testBevelManifoldness() {
    // 1. Single-face bevel on Cube -> 6 + 4 = 10 faces, all edges manifold
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[4].selected = true; // top face
        CHECK(m.bevelSelected(0.12f, SelectionMode::FACE), "Single-face bevel should succeed");
        CHECK(m.faces.size() == 10, "Single-face cube bevel must produce 10 faces");
        CHECK(checkAllEdgesManifold(m), "Single-face cube bevel must stay watertight (edgeCount==2)");
        for (size_t fi = 0; fi < m.faces.size(); ++fi) {
            Vec3 n = m.computeFaceNormal(fi);
            CHECK(isFiniteVec3(n) && length(n) > 0.5f, "Single-face bevel normal must be valid");
        }
    }

    // 2. Sequential double bevel (face bevel, then bevel a newly selected bevel face)
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[4].selected = true;
        CHECK(m.bevelSelected(0.12f, SelectionMode::FACE), "First bevel should succeed");
        size_t afterFirst = m.faces.size();
        CHECK(afterFirst == 10, "First bevel must yield 10 faces");
        CHECK(m.bevelSelected(0.05f, SelectionMode::FACE), "Second sequential bevel should succeed");
        CHECK(m.faces.size() > afterFirst, "Second bevel must add faces");
        CHECK(checkAllEdgesManifold(m), "Second sequential bevel must stay watertight");
    }

    // 3. Single-edge bevel on Cube -> 6 + 1 = 7 faces, all edges manifold
    {
        EditableMesh m = EditableMesh::createCube();
        m.selectedEdges.insert(EdgeKey(4, 5));
        CHECK(m.bevelSelected(0.12f, SelectionMode::EDGE), "Single-edge bevel should succeed");
        CHECK(m.faces.size() == 7, "Single-edge cube bevel must produce 7 faces");
        CHECK(checkAllEdgesManifold(m), "Single-edge cube bevel must stay watertight");
    }

    // 4. Cylinder top-cap bevel -> 16 sides + 1 top + 1 bottom + 16 bevels = 34 faces
    {
        EditableMesh m = EditableMesh::createCylinder(16);
        m.faces[16].selected = true; // top cap
        CHECK(m.bevelSelected(0.08f, SelectionMode::FACE), "Cylinder top-cap bevel should succeed");
        CHECK(m.faces.size() == 34, "Cylinder top-cap bevel must produce 34 faces");
        CHECK(checkAllEdgesManifold(m), "Cylinder top-cap bevel must stay watertight");
        for (size_t fi = 0; fi < m.faces.size(); ++fi) {
            Vec3 n = m.computeFaceNormal(fi);
            CHECK(isFiniteVec3(n) && length(n) > 0.5f, "Cylinder bevel normal must be valid");
        }
    }

    // 5. Object-mode all-edges bevel on Cube -> 6 + 12 + 8 = 26 faces
    {
        EditableMesh m = EditableMesh::createCube();
        CHECK(m.bevelSelected(0.10f, SelectionMode::OBJECT), "Object-mode cube bevel should succeed");
        CHECK(m.faces.size() == 26, "Object-mode cube bevel must produce 26 faces");
        CHECK(checkAllEdgesManifold(m), "Object-mode cube bevel must stay watertight");
    }

    // 6. Vertex-mode bevel on Cube (1 vertex) -> 6 + 1 = 7 faces
    {
        EditableMesh m = EditableMesh::createCube();
        m.ensureSelectionArrays();
        m.selectedVertices[0] = true;
        CHECK(m.bevelSelected(0.15f, SelectionMode::VERTEX), "Vertex-mode cube bevel should succeed");
        CHECK(m.faces.size() == 7, "Vertex-mode cube bevel must produce 7 faces");
        CHECK(checkAllEdgesManifold(m), "Vertex-mode cube bevel must stay watertight");
    }

    // 7. Single-edge bevel with segments=3 (rounded chamfer, zero T-junctions on end caps)
    {
        EditableMesh m = EditableMesh::createCube();
        m.selectedEdges.insert(EdgeKey(4, 5));
        CHECK(m.bevelSelected(0.12f, SelectionMode::EDGE, 3, true, 0.5f), "Single-edge seg=3 bevel should succeed");
        CHECK(m.faces.size() == 9, "Single-edge seg=3 cube bevel must produce 9 faces");
        CHECK(checkAllEdgesManifold(m), "Single-edge seg=3 bevel must stay watertight (zero T-junctions)");
    }

    // 8. Single-face bevel on Cube with segments=3 -> 6 + 4*3 = 18 faces
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[4].selected = true;
        CHECK(m.bevelSelected(0.12f, SelectionMode::FACE, 3, true, 0.5f), "Single-face seg=3 bevel should succeed");
        CHECK(m.faces.size() == 18, "Single-face seg=3 cube bevel must produce 18 faces");
        CHECK(checkAllEdgesManifold(m), "Single-face seg=3 bevel must stay watertight");
    }

    // 9. Cylinder top-cap bevel with segments=3 -> 16 + 1 + 1 + 16*3 = 66 faces
    {
        EditableMesh m = EditableMesh::createCylinder(16);
        m.faces[16].selected = true;
        CHECK(m.bevelSelected(0.08f, SelectionMode::FACE, 3, true, 0.5f), "Cylinder seg=3 bevel should succeed");
        CHECK(m.faces.size() == 66, "Cylinder top-cap seg=3 bevel must produce 66 faces");
        CHECK(checkAllEdgesManifold(m), "Cylinder top-cap seg=3 bevel must stay watertight");
    }

    // 10. Object-mode Cube bevel with segments=2 and segments=3 (watertight 3-way Coons corner caps!)
    for (int seg : {2, 3}) {
        EditableMesh m = EditableMesh::createCube();
        CHECK(m.bevelSelected(0.12f, SelectionMode::OBJECT, seg, true, 0.5f), "Object-mode multi-seg bevel should succeed");
        CHECK(checkAllEdgesManifold(m), "Object-mode multi-seg cube bevel must stay watertight");
        for (size_t fi = 0; fi < m.faces.size(); ++fi) {
            Vec3 n = m.computeFaceNormal(fi);
            Vec3 c = m.computeFaceCentroid(fi);
            CHECK(isFiniteVec3(n) && length(n) > 0.5f, "Multi-seg bevel normal must be valid");
            CHECK(dot(n, c) > 0.0f, "Multi-seg bevel face normal must point outward on centered cube");
        }
    }

    // 11. Clamp Overlap: huge width (2.0f) stays watertight and outward-facing
    {
        EditableMesh m = EditableMesh::createCube();
        CHECK(m.bevelSelected(2.0f, SelectionMode::OBJECT, 2, true, 0.5f), "Clamped large bevel should succeed");
        CHECK(checkAllEdgesManifold(m), "Clamped large bevel must stay watertight");
        for (size_t fi = 0; fi < m.faces.size(); ++fi) {
            Vec3 n = m.computeFaceNormal(fi);
            Vec3 c = m.computeFaceCentroid(fi);
            CHECK(dot(n, c) > 0.0f, "Clamped bevel face normal must remain outward");
        }
    }

    pass("testBevelManifoldness");
}

static void testDirtyVersionMonotonic() {
    EditableMesh base = EditableMesh::createCube();
    base.faces[4].selected = true;
    EditableMesh work = base;
    CHECK(work.insetSelectedFaces(0.1f), "First inset should succeed");
    uint64_t v1 = work.dirtyVersion;

    // Reset from base snapshot and run inset again — dirtyVersion MUST strictly increase!
    work = base;
    CHECK(work.insetSelectedFaces(0.3f), "Second inset after reset should succeed");
    uint64_t v2 = work.dirtyVersion;
    CHECK(v2 > v1, "dirtyVersion must be strictly monotonic across snapshot resets");
    pass("testDirtyVersionMonotonic");
}

static void testRegionInset() {
    // Single-face inset (depth = 0 must stay strictly coplanar)
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[4].selected = true;
        const Vec3 origN = normalize(m.computeFaceNormal(4));
        const Vec3 origP = m.vertices[m.faces[4].indices[0]];
        CHECK(m.insetSelectedFaces(0.25f, false, 0.0f), "Single-face inset should succeed");
        CHECK(m.faces.size() == 10, "Single-face inset cube should have 10 faces");
        CHECK(checkAllEdgesManifold(m), "Single-face inset cube must stay watertight");
        for (uint32_t vi : m.faces[4].indices) {
            CHECK(std::fabs(dot(m.vertices[vi] - origP, origN)) < 1e-4f,
                  "Single-face inset inner vertex must stay on face plane when depth=0");
        }
        CHECK(dot(normalize(m.computeFaceNormal(4)), origN) > 0.99f,
              "Single-face inset normal must match original face normal");
    }
    // 2-adjacent-face region inset (non-coplanar cube Top + Front, depth = 0 -> zero sinking!)
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[0].selected = true; // +Z front
        m.faces[4].selected = true; // +Y top
        const Vec3 origN0 = normalize(m.computeFaceNormal(0));
        const Vec3 origP0 = m.vertices[m.faces[0].indices[0]];
        const Vec3 origN4 = normalize(m.computeFaceNormal(4));
        const Vec3 origP4 = m.vertices[m.faces[4].indices[0]];
        CHECK(m.insetSelectedFaces(0.25f, false, 0.0f), "Region inset should succeed");
        // 2 faces share 1 edge -> 6 boundary edges -> 6 border quads + 6 original = 12 faces
        CHECK(m.faces.size() == 12, "2-face region inset should produce 12 faces");
        CHECK(checkAllEdgesManifold(m), "2-face region inset must stay watertight");
        for (uint32_t vi : m.faces[0].indices) {
            CHECK(std::fabs(dot(m.vertices[vi] - origP0, origN0)) < 1e-4f,
                  "Group inset +Z face vertex must stay coplanar when depth=0");
        }
        for (uint32_t vi : m.faces[4].indices) {
            CHECK(std::fabs(dot(m.vertices[vi] - origP4, origN4)) < 1e-4f,
                  "Group inset +Y face vertex must stay coplanar when depth=0");
        }
        CHECK(dot(normalize(m.computeFaceNormal(0)), origN0) > 0.99f,
              "Group inset +Z normal must match original");
        CHECK(dot(normalize(m.computeFaceNormal(4)), origN4) > 0.99f,
              "Group inset +Y normal must match original");
        for (size_t fi = 0; fi < m.faces.size(); ++fi) {
            Vec3 n = m.computeFaceNormal(fi);
            CHECK(isFiniteVec3(n) && length(n) > 0.5f, "Region inset normal must be valid");
        }
    }
    // 2-adjacent-face Individual Inset -> 6 + 4 + 4 = 14 faces, unshared inner vertices, watertight, coplanar
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[0].selected = true; // +Z front
        m.faces[4].selected = true; // +Y top
        const Vec3 origN0 = normalize(m.computeFaceNormal(0));
        const Vec3 origP0 = m.vertices[m.faces[0].indices[0]];
        const Vec3 origN4 = normalize(m.computeFaceNormal(4));
        const Vec3 origP4 = m.vertices[m.faces[4].indices[0]];
        CHECK(m.insetSelectedFaces(0.25f, true, 0.0f), "Individual inset should succeed");
        CHECK(m.faces.size() == 14, "2-face individual inset should produce 14 faces");
        CHECK(m.vertices.size() == 16, "2-face individual inset must create 8 unshared inner vertices");
        CHECK(checkAllEdgesManifold(m), "2-face individual inset must stay watertight");
        for (uint32_t vi : m.faces[0].indices) {
            CHECK(std::fabs(dot(m.vertices[vi] - origP0, origN0)) < 1e-4f,
                  "Individual inset +Z face vertex must stay coplanar when depth=0");
        }
        for (uint32_t vi : m.faces[4].indices) {
            CHECK(std::fabs(dot(m.vertices[vi] - origP4, origN4)) < 1e-4f,
                  "Individual inset +Y face vertex must stay coplanar when depth=0");
        }
    }
    // Rectangular face (2x1 scaled plane): uniform border width on long and short edges
    {
        EditableMesh m = EditableMesh::createCube();
        for (Vec3& v : m.vertices) {
            v.x *= 2.0f; // top face is now 2.0 wide (X) x 1.0 deep (Z)
        }
        m.faces[4].selected = true;
        const Vec3 origN = normalize(m.computeFaceNormal(4));
        const Vec3 origP = m.vertices[m.faces[4].indices[0]];
        CHECK(m.insetSelectedFaces(0.25f, true, 0.0f), "Rectangular face inset should succeed");
        float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
        for (uint32_t vi : m.faces[4].indices) {
            const Vec3& p = m.vertices[vi];
            CHECK(std::fabs(dot(p - origP, origN)) < 1e-4f,
                  "Rectangular inset vertex must stay coplanar");
            minX = std::min(minX, p.x); maxX = std::max(maxX, p.x);
            minZ = std::min(minZ, p.z); maxZ = std::max(maxZ, p.z);
        }
        const float borderX = 1.0f - maxX;
        const float borderZ = 0.5f - maxZ;
        CHECK(std::fabs(borderX - borderZ) < 1e-3f,
              "Miter inset must produce uniform border width on rectangular faces");
    }
    // Individual Inset with negative Depth (recessed faces along normals)
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[0].selected = true;
        m.faces[4].selected = true;
        CHECK(m.insetSelectedFaces(0.30f, true, -0.15f), "Individual inset with depth should succeed");
        CHECK(m.faces.size() == 14, "Individual inset with depth should produce 14 faces");
        CHECK(checkAllEdgesManifold(m), "Individual inset with depth must stay watertight");
        CHECK(m.computeFaceCentroid(4).y < 0.40f, "Recessed +Y face must move inward along -Y");
        CHECK(m.computeFaceCentroid(0).z < 0.40f, "Recessed +Z face must move inward along -Z");
    }
    // Clamp test (amount = 5.0f clamps to <= 0.95f) + positive Group Inset Depth
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[0].selected = true;
        m.faces[4].selected = true;
        CHECK(m.insetSelectedFaces(5.0f, false, 0.20f), "Clamped group inset with depth should succeed");
        CHECK(m.faces.size() == 12, "Clamped 2-face group inset should produce 12 faces");
        CHECK(checkAllEdgesManifold(m), "Clamped group inset with depth must stay watertight");
        for (size_t fi = 0; fi < m.faces.size(); ++fi) {
            Vec3 n = m.computeFaceNormal(fi);
            CHECK(isFiniteVec3(n) && length(n) > 0.5f, "Clamped group inset normal must be valid");
        }
    }
    pass("testRegionInset");
}

static void testFillSelected() {
    // 1. Delete top face of cube -> select its 4 boundary edges -> fillSelected(EDGE)
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[4].selected = true;
        CHECK(m.deleteSelected(SelectionMode::FACE), "Delete top face should succeed");
        CHECK(m.faces.size() == 5, "Deleting 1 cube face should leave 5");
        // Top vertices are 2, 3, 6, 7 (cube corners with y = +0.5)
        std::vector<uint32_t> topVerts;
        for (size_t i = 0; i < m.vertices.size(); ++i) {
            if (m.vertices[i].y > 0.0f) topVerts.push_back(static_cast<uint32_t>(i));
        }
        CHECK(topVerts.size() == 4, "Should find 4 top vertices");
        for (const auto& e : m.getUniqueEdges()) {
            bool aTop = m.vertices[e.a].y > 0.0f;
            bool bTop = m.vertices[e.b].y > 0.0f;
            if (aTop && bTop) m.selectedEdges.insert(e);
        }
        CHECK(m.selectedEdges.size() == 4, "Should select 4 boundary edges");
        CHECK(m.fillSelected(SelectionMode::EDGE), "Fill from 4 edges should succeed");
        CHECK(m.faces.size() == 6, "Filling top hole must restore 6 faces");
        CHECK(checkAllEdgesManifold(m), "Filled cube (EDGE) must be watertight");
    }

    // 2. Select 2 opposite vertices on a quad -> splits quad into 2 triangles (7 faces)
    {
        EditableMesh m = EditableMesh::createCube();
        m.ensureSelectionArrays();
        // Face 0 is {4, 5, 6, 7}
        m.selectedVertices[4] = true;
        m.selectedVertices[6] = true;
        CHECK(m.fillSelected(SelectionMode::VERTEX), "Split quad via 2 opposite verts should succeed");
        CHECK(m.faces.size() == 7, "Splitting 1 cube quad must produce 7 faces");
        CHECK(checkAllEdgesManifold(m), "Split cube must remain watertight");
    }

    // 3. Delete top face -> select 4 top vertices -> fillSelected(VERTEX)
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[4].selected = true;
        CHECK(m.deleteSelected(SelectionMode::FACE), "Delete top face should succeed");
        m.ensureSelectionArrays();
        for (size_t i = 0; i < m.vertices.size(); ++i) {
            if (m.vertices[i].y > 0.0f) m.selectedVertices[i] = true;
        }
        CHECK(m.fillSelected(SelectionMode::VERTEX), "Fill from 4 vertices should succeed");
        CHECK(m.faces.size() == 6, "Filling top hole (VERTEX) must restore 6 faces");
        CHECK(checkAllEdgesManifold(m), "Filled cube (VERTEX) must be watertight");
    }
    pass("testFillSelected");
}

static void testSubObjectDuplicate() {
    EditableMesh m = EditableMesh::createCube();
    m.faces[4].selected = true;
    const Vec3 origCentroid = m.computeFaceCentroid(4);
    CHECK(m.duplicateSelected(SelectionMode::FACE), "Duplicate selected face should succeed");
    CHECK(m.faces.size() == 7, "Duplicating 1 cube face must yield 7 faces");
    CHECK(length(m.computeFaceCentroid(6) - origCentroid) < 1e-5f, "Duplicated face should stay in-place");
    int selCount = 0;
    for (const auto& f : m.faces) {
        if (f.selected) ++selCount;
    }
    CHECK(selCount == 1, "Only duplicated face should be selected");
    CHECK(m.faces[6].selected, "Newly appended face should be selected");
    pass("testSubObjectDuplicate");
}

static void testExtrudeIndividual() {
    EditableMesh m = EditableMesh::createCube();
    m.faces[0].selected = true;
    m.faces[4].selected = true;
    CHECK(m.extrudeIndividualFaces(0.3f), "Extrude individual should succeed");
    CHECK(m.faces.size() == 14, "Extruding 2 cube faces individually must yield 14 faces (6+4+4)");
    for (size_t fi = 0; fi < m.faces.size(); ++fi) {
        Vec3 n = m.computeFaceNormal(fi);
        CHECK(isFiniteVec3(n) && length(n) > 0.5f, "Extrude individual normal must be valid");
    }
    pass("testExtrudeIndividual");
}

static void testMergeByDistance() {
    // 1. Whole-mesh weld: duplicate 1 face with tiny 0.005 offset -> mergeByDistance(0.01) removes 4 verts
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[4].selected = true;
        CHECK(m.duplicateSelected(SelectionMode::FACE, {0.0f, 0.005f, 0.0f}), "Duplicate face should succeed");
        // Move duplicated vertices close to original top vertices (0.005 above)
        for (size_t i = 8; i < m.vertices.size(); ++i) {
            m.vertices[i].y = 0.505f;
        }
        CHECK(m.vertices.size() == 12, "Before mergeByDistance cube should have 12 verts");
        int32_t removed = m.mergeByDistance(0.01f, SelectionMode::OBJECT);
        CHECK(removed == 4, "mergeByDistance(0.01) must remove 4 duplicate verts");
        CHECK(m.vertices.size() == 8, "After mergeByDistance cube must have 8 verts");
    }

    // 2. Selection-scoped weld: 2 close pairs, only 1 pair selected -> only selected pair merges
    {
        EditableMesh m = EditableMesh::createCube();
        m.vertices[0] = m.vertices[1] + Vec3{0.05f, 0.0f, 0.0f}; // pair A (selected)
        m.vertices[2] = m.vertices[3] + Vec3{0.05f, 0.0f, 0.0f}; // pair B (unselected)
        m.ensureSelectionArrays();
        m.selectedVertices[0] = true;
        m.selectedVertices[1] = true;
        int32_t removed = m.mergeByDistance(0.1f, SelectionMode::VERTEX);
        CHECK(removed == 1, "Selection-scoped mergeByDistance must merge only 1 vertex");
        CHECK(m.vertices.size() == 7, "Vertex count should drop from 8 to 7");
    }
    pass("testMergeByDistance");
}

static void testLoopAndRingSelection() {
    // 1. Cylinder top cap edge loop -> selects all 16 top-ring edges
    {
        EditableMesh m = EditableMesh::createCylinder(16);
        // Top ring vertices are indices 16..31
        m.selectedEdges.insert(EdgeKey(16, 17));
        CHECK(m.selectLoop(SelectionMode::EDGE), "Cylinder top edge loop should succeed");
        CHECK(m.selectedEdges.size() == 16, "Cylinder top edge loop must select all 16 edges");
    }

    // 2. Cylinder vertical edge ring -> selects all 16 vertical edges
    {
        EditableMesh m = EditableMesh::createCylinder(16);
        // Vertical edge connects bottom ring i (0) to top ring i+16 (16)
        m.selectedEdges.insert(EdgeKey(0, 16));
        CHECK(m.selectEdgeRing(), "Cylinder vertical edge ring should succeed");
        CHECK(m.selectedEdges.size() == 16, "Cylinder vertical edge ring must select all 16 vertical edges");
    }

    // 3. Cylinder side face loop -> selects all 16 side quads (NOT N-gon caps)
    {
        EditableMesh m = EditableMesh::createCylinder(16);
        m.faces[0].selected = true; // side quad 0
        CHECK(m.selectLoop(SelectionMode::FACE), "Cylinder side face loop should succeed");
        int selCount = 0;
        for (const auto& f : m.faces) {
            if (f.selected) {
                CHECK(f.indices.size() == 4, "Cylinder side face loop must not select N-gon caps");
                ++selCount;
            }
        }
        CHECK(selCount == 16, "Cylinder side face loop must select all 16 side quads");
    }

    // 4. Subdivided cube equator edge loop -> selects all 8 equator edges
    {
        EditableMesh m = EditableMesh::createCube();
        CHECK(m.subdivideSelectedFaces(), "Cube subdivide should succeed");
        // Find an equator edge lying on y == 0
        bool found = false;
        for (const EdgeKey& e : m.getUniqueEdges()) {
            if (std::fabs(m.vertices[e.a].y) < 1e-4f && std::fabs(m.vertices[e.b].y) < 1e-4f) {
                m.selectedEdges.insert(e);
                found = true;
                break;
            }
        }
        CHECK(found, "Should find an equator edge on subdivided cube");
        CHECK(m.selectLoop(SelectionMode::EDGE), "Subdivided cube edge loop should succeed");
        CHECK(m.selectedEdges.size() == 8, "Subdivided cube equator loop must select 8 edges");
    }

    // 5. Linked, Grow & Shrink
    {
        EditableMesh m = EditableMesh::createCube();
        m.faces[4].selected = true;
        CHECK(m.duplicateSelected(SelectionMode::FACE, {2.0f, 0.0f, 0.0f}), "Duplicate island should succeed");
        // Only the duplicated face (island 2) is selected -> selectLinked keeps it at 1 face
        CHECK(m.selectLinked(SelectionMode::FACE), "selectLinked should succeed");
        int selIsland = 0;
        for (const auto& f : m.faces) if (f.selected) ++selIsland;
        CHECK(selIsland == 1, "selectLinked must select only the active disconnected island");

        // Switch to cube face 0 -> grow selects neighbors (5 faces), shrink leaves only face 0 (1 face)
        m.clearSelection();
        m.faces[0].selected = true;
        CHECK(m.growSelection(SelectionMode::FACE), "growSelection should succeed");
        int grown = 0;
        for (const auto& f : m.faces) if (f.selected) ++grown;
        CHECK(grown == 5, "Growing 1 cube face must select 5 faces (itself + 4 side neighbors)");
        CHECK(m.shrinkSelection(SelectionMode::FACE), "shrinkSelection should succeed");
        int shrunk = 0;
        for (const auto& f : m.faces) if (f.selected) ++shrunk;
        CHECK(shrunk == 1, "Shrinking back must leave 1 face");
    }

    pass("testLoopAndRingSelection");
}

static void testOrthographicCamera() {
    Camera cam;
    // FRONT (Blender 1): dead-flat ortho, parallel rays along -Z
    cam.setPreset(CameraPreset::FRONT);
    CHECK(cam.isOrthographic(), "FRONT preset must enable orthographic");
    Ray r1 = cam.screenToRay(100.0f, 100.0f, 1280.0f, 720.0f);
    Ray r2 = cam.screenToRay(900.0f, 500.0f, 1280.0f, 720.0f);
    CHECK(dot(r1.dir, r2.dir) > 0.9999f, "FRONT ortho rays must be parallel");
    CHECK(r1.dir.z < -0.99f, "FRONT ortho ray must point along -Z");

    // RIGHT (Blender 3): dead-flat ortho along -X
    cam.setPreset(CameraPreset::RIGHT);
    CHECK(cam.isOrthographic(), "RIGHT preset must enable orthographic");
    Ray rr = cam.screenToRay(640.0f, 360.0f, 1280.0f, 720.0f);
    CHECK(rr.dir.x < -0.99f, "RIGHT ortho ray must point along -X");

    // TOP (Blender 7): dead-flat ortho straight down (exact +90 deg)
    cam.setPreset(CameraPreset::TOP);
    CHECK(cam.isOrthographic(), "TOP preset must enable orthographic");
    Ray rt = cam.screenToRay(640.0f, 360.0f, 1280.0f, 720.0f);
    CHECK(rt.dir.y < -0.9999f, "TOP ortho ray must point straight down");

    // Vertical edge (x=0.5, z=0.5) must project to identical screen coords in TOP ortho
    Vec2 topA{}, topB{};
    CHECK(cam.projectToScreen({0.5f, -0.5f, 0.5f}, 1280.0f, 720.0f, topA), "TOP bottom corner must project");
    CHECK(cam.projectToScreen({0.5f, 0.5f, 0.5f}, 1280.0f, 720.0f, topB), "TOP top corner must project");
    CHECK(std::fabs(topA.x - topB.x) < 1e-3f && std::fabs(topA.y - topB.y) < 1e-3f,
          "TOP ortho must collapse vertical edges to a single point");

    // BOTTOM (Blender Ctrl+7): dead-flat ortho straight up (exact -90 deg)
    cam.setPreset(CameraPreset::BOTTOM);
    CHECK(cam.isOrthographic(), "BOTTOM preset must enable orthographic");
    Ray rb = cam.screenToRay(640.0f, 360.0f, 1280.0f, 720.0f);
    CHECK(rb.dir.y > 0.9999f, "BOTTOM ortho ray must point straight up");
    Vec2 botA{}, botB{};
    CHECK(cam.projectToScreen({0.5f, -0.5f, 0.5f}, 1280.0f, 720.0f, botA), "BOTTOM corner A must project");
    CHECK(cam.projectToScreen({0.5f, 0.5f, 0.5f}, 1280.0f, 720.0f, botB), "BOTTOM corner B must project");
    CHECK(std::fabs(botA.x - botB.x) < 1e-3f && std::fabs(botA.y - botB.y) < 1e-3f,
          "BOTTOM ortho must collapse vertical edges to a single point");

    // Frustum height matches perspective: frustumHeight = 2 * distance * tan(fov/2)
    cam.setPreset(CameraPreset::FRONT);
    const float expectedHalfH = cam.getState().distance * std::tan(degToRad(cam.getState().fovDeg) * 0.5f);
    Vec2 pTop{};
    CHECK(cam.projectToScreen({0.0f, expectedHalfH, 0.0f}, 1280.0f, 720.0f, pTop), "Top frustum point must project");
    CHECK(std::fabs(pTop.y) < 1.0f, "Ortho frustum height must match perspective at target distance");

    // World origin projects to exact screen center
    cam.setPreset(CameraPreset::TOP);
    Vec2 sp{};
    CHECK(cam.projectToScreen({0.0f, 0.0f, 0.0f}, 1280.0f, 720.0f, sp), "Origin must project inside screen");
    CHECK(std::fabs(sp.x - 640.0f) < 1.0f && std::fabs(sp.y - 360.0f) < 1.0f, "Origin must map to center");

    // Orbit exits Ortho automatically (Blender Auto-Perspective)
    cam.orbit(20.0f, 0.0f);
    CHECK(!cam.isOrthographic(), "Orbit must auto-switch back to Perspective");

    // Manual toggle
    CHECK(cam.toggleOrthographic() && cam.isOrthographic(), "Toggle ortho ON should work");
    CHECK(!cam.toggleOrthographic() && !cam.isOrthographic(), "Toggle ortho OFF should work");

    pass("testOrthographicCamera");
}

static void testLoopCut() {
    auto verifyWatertight = [](const EditableMesh& m, const char* label) {
        std::map<EdgeKey, int> edgeCounts;
        for (const auto& f : m.faces) {
            const size_t n = f.indices.size();
            for (size_t i = 0; i < n; ++i) {
                edgeCounts[EdgeKey(f.indices[i], f.indices[(i + 1) % n])]++;
            }
        }
        for (const auto& kv : edgeCounts) {
            CHECK(kv.second == 2, label);
        }
    };

    // 1. Cube edge ring (EdgeKey(0, 1)): 4 ring quads split into 8 + 2 caps = 10 faces, watertight, 4 new edges selected
    {
        EditableMesh cube = EditableMesh::createCube();
        CHECK(cube.loopCutEdgeRing(EdgeKey(0, 1), 0.5f), "Cube loopCutEdgeRing should succeed");
        CHECK(cube.faces.size() == 10, "Cube loop cut must produce 10 faces");
        CHECK(cube.selectedEdges.size() == 4, "Cube loop cut must select 4 new cut edges");
        verifyWatertight(cube, "Cube loop cut must remain watertight (edgeCount == 2)");
    }

    // 2. Cylinder 16-gon side ring (EdgeKey(0, 16)): 16 quads split into 32 + 2 caps = 34 faces, watertight, 16 new edges selected
    {
        EditableMesh cyl = EditableMesh::createCylinder(16);
        CHECK(cyl.loopCutEdgeRing(EdgeKey(0, 16), 0.35f), "Cylinder loopCutEdgeRing should succeed");
        CHECK(cyl.faces.size() == 34, "Cylinder loop cut must produce 34 faces");
        CHECK(cyl.selectedEdges.size() == 16, "Cylinder loop cut must select 16 new cut edges");
        verifyWatertight(cyl, "Cylinder loop cut must remain watertight (edgeCount == 2)");
    }

    pass("testLoopCut");
}

static void testParametricSubdivideAndToSphere() {
    auto verifyWatertight = [](const EditableMesh& m, const char* label) {
        std::map<EdgeKey, int> edgeCounts;
        for (const auto& f : m.faces) {
            const size_t n = f.indices.size();
            for (size_t i = 0; i < n; ++i) {
                edgeCounts[EdgeKey(f.indices[i], f.indices[(i + 1) % n])]++;
            }
        }
        for (const auto& kv : edgeCounts) {
            CHECK(kv.second == 2, label);
        }
    };

    // 1. Cube subdivide(cuts=2, smoothness=0.0f) -> 6 * 9 = 54 faces, watertight
    {
        EditableMesh c = EditableMesh::createCube();
        CHECK(c.subdivideSelectedFaces(2, 0.0f), "Cube subdivide(2, 0.0) should succeed");
        CHECK(c.faces.size() == 54, "Cube subdivide(2, 0.0) must produce 54 faces");
        verifyWatertight(c, "Cube subdivide(2, 0.0) must be watertight");
    }

    // 2. Cube subdivide(cuts=3, smoothness=0.5f) -> 6 * 16 = 96 faces, watertight, smoothed outward
    {
        EditableMesh c = EditableMesh::createCube();
        CHECK(c.subdivideSelectedFaces(3, 0.5f), "Cube subdivide(3, 0.5) should succeed");
        CHECK(c.faces.size() == 96, "Cube subdivide(3, 0.5) must produce 96 faces");
        verifyWatertight(c, "Cube subdivide(3, 0.5) must be watertight");

        // Compare edge midpoint radius vs flat cube edge midpoint (sqrt(0.5^2 + 0.5^2) = 0.7071)
        float maxRadius = 0.0f;
        for (const Vec3& v : c.vertices) {
            maxRadius = std::max(maxRadius, length(v));
        }
        CHECK(maxRadius > 0.85f, "Smooth subdivide should preserve/exceed cube corner radius");

        // 3. To Sphere (1.0f) makes every vertex equidistant from center
        CHECK(c.toSphereSelected(1.0f, SelectionMode::OBJECT), "toSphereSelected(1.0) should succeed");
        float minR = 1e9f, maxR = 0.0f;
        for (const Vec3& v : c.vertices) {
            float r = length(v);
            minR = std::min(minR, r);
            maxR = std::max(maxR, r);
        }
        CHECK((maxR - minR) < 1e-4f, "After toSphere(1.0), all vertices must lie on exact sphere radius");
    }

    pass("testParametricSubdivideAndToSphere");
}

static void testDecimate() {
    EditableMesh sph = EditableMesh::createSphere(12, 16);
    size_t origTris = 0;
    for (size_t i = 0; i < sph.faces.size(); ++i) origTris += sph.triangulateFace(i).size();
    const size_t origVerts = sph.vertices.size();

    CHECK(sph.decimate(0.4f), "Sphere decimate(0.4) should succeed");

    size_t newTris = 0;
    for (const auto& f : sph.faces) {
        CHECK(f.indices.size() >= 3, "Decimated face must have >= 3 verts");
        for (uint32_t vi : f.indices) {
            CHECK(vi < sph.vertices.size(), "Decimated vertex index must be in bounds");
        }
        newTris += (f.indices.size() - 2);
    }
    CHECK(newTris < static_cast<size_t>(origTris * 0.55f), "Decimate(0.4) must reduce triangles below 55%");
    CHECK(sph.vertices.size() < origVerts, "Decimate(0.4) must reduce vertex count");
    for (size_t fi = 0; fi < sph.faces.size(); ++fi) {
        CHECK(isFiniteVec3(sph.computeFaceNormal(fi)), "Decimated sphere normals must remain finite");
    }

    // Subdivided cube (cuts=2 -> 54 faces = 108 tris): decimate(0.30) must stay watertight and preserve [-0.5, +0.5]^3 bounds
    {
        EditableMesh c = EditableMesh::createCube();
        CHECK(c.subdivideSelectedFaces(2, 0.0f), "Subdivide cube for decimate test");
        CHECK(c.decimate(0.30f), "Subdivided cube decimate(0.30) should succeed");
        CHECK(c.faces.size() <= 42, "Subdivided cube decimate(0.30) must reduce tris near target");
        CHECK(checkAllEdgesManifold(c), "Decimated subdivided cube must stay watertight");
        const AABB box = c.computeAABB();
        CHECK(std::fabs(box.min.x - (-0.5f)) < 1e-3f && std::fabs(box.max.x - 0.5f) < 1e-3f,
              "Decimated cube X bounds must be preserved");
        CHECK(std::fabs(box.min.y - (-0.5f)) < 1e-3f && std::fabs(box.max.y - 0.5f) < 1e-3f,
              "Decimated cube Y bounds must be preserved");
        CHECK(std::fabs(box.min.z - (-0.5f)) < 1e-3f && std::fabs(box.max.z - 0.5f) < 1e-3f,
              "Decimated cube Z bounds must be preserved");
    }

    pass("testDecimate");
}

static void testBridgeEdgeLoops() {
    // 1. Edge mode bridge between two separated open cube boundary loops with cuts=2
    {
        EditableMesh m;
        // Bottom loop (y = 0) and Top loop (y = 2)
        m.vertices = {
            {-1, 0, -1}, {1, 0, -1}, {1, 0, 1}, {-1, 0, 1},
            {-1, 2, -1}, {1, 2, -1}, {1, 2, 1}, {-1, 2, 1}
        };
        m.faces = {
            {{0, 1, 2, 3}, kDefaultClayColorRGBA, false}, // bottom cap
            {{7, 6, 5, 4}, kDefaultClayColorRGBA, false}  // top cap
        };
        m.ensureSelectionArrays();
        m.selectedEdges = {
            EdgeKey(0, 1), EdgeKey(1, 2), EdgeKey(2, 3), EdgeKey(3, 0),
            EdgeKey(4, 5), EdgeKey(5, 6), EdgeKey(6, 7), EdgeKey(7, 4)
        };
        CHECK(m.bridgeEdgeLoops(SelectionMode::EDGE, 2, 0), "Edge mode bridgeEdgeLoops(cuts=2) should succeed");
        CHECK(m.faces.size() == 2 + 12, "Bridge with cuts=2 between 2 quads must add 3*4 = 12 quads");
    }

    // 2. Face mode bridge between two separate cubes' selected facing faces
    {
        EditableMesh m;
        EditableMesh a = EditableMesh::createCube();
        EditableMesh b = EditableMesh::createCube();
        for (Vec3& v : b.vertices) v.y += 2.5f;
        m.vertices = a.vertices;
        m.faces = a.faces;
        const uint32_t offset = static_cast<uint32_t>(m.vertices.size());
        for (const Vec3& v : b.vertices) m.vertices.push_back(v);
        for (Face f : b.faces) {
            for (uint32_t& vi : f.indices) vi += offset;
            m.faces.push_back(std::move(f));
        }
        // Select top face of cube A (index 4: {7,6,2,3}) and bottom face of cube B (index 6+5=11: {0,1,5,4}+off)
        m.faces[4].selected = true;
        m.faces[11].selected = true;
        m.ensureSelectionArrays();
        CHECK(m.bridgeEdgeLoops(SelectionMode::FACE, 0, 0), "Face mode bridgeEdgeLoops should succeed");
        // 12 original - 2 removed caps + 4 bridge quads = 14 faces
        CHECK(m.faces.size() == 14, "Face mode bridge must remove 2 caps and add 4 bridge quads");
    }

    // 3. Cubic Hermite mug-handle arch between two co-planar +X faces on a subdivided cube
    {
        EditableMesh m = EditableMesh::createCube();
        // Subdivide +X face (index 1 in createCube) or select two faces facing +X on a grid
        m.subdivideSelectedFaces(1, 0.0f);
        // Pick two separated faces whose normals point strongly in +X
        std::vector<size_t> plusXFaces;
        for (size_t fi = 0; fi < m.faces.size(); ++fi) {
            if (m.computeFaceNormal(fi).x > 0.9f) plusXFaces.push_back(fi);
        }
        CHECK(plusXFaces.size() >= 4, "Subdivided cube must have >= 4 +X faces");
        // Find two diagonally opposite +X faces (share only 1 vertex? better: push them apart via vertices)
        // Build clean 2-box mug body with 2 coplanar +X faces separated in Y
        EditableMesh mug;
        EditableMesh top = EditableMesh::createCube();
        EditableMesh bot = EditableMesh::createCube();
        for (Vec3& v : top.vertices) { v = v * 0.5f; v.y += 1.0f; }
        for (Vec3& v : bot.vertices) { v = v * 0.5f; v.y -= 1.0f; }
        mug.vertices = top.vertices;
        mug.faces = top.faces;
        const uint32_t off = static_cast<uint32_t>(mug.vertices.size());
        for (const Vec3& v : bot.vertices) mug.vertices.push_back(v);
        for (Face f : bot.faces) {
            for (uint32_t& vi : f.indices) vi += off;
            mug.faces.push_back(std::move(f));
        }
        int selCount = 0;
        for (size_t fi = 0; fi < mug.faces.size(); ++fi) {
            if (mug.computeFaceNormal(fi).x > 0.9f) {
                mug.faces[fi].selected = true;
                ++selCount;
            }
        }
        CHECK(selCount == 2, "Expected 2 coplanar +X faces for mug handle bridge");
        const float baseMaxX = 0.25f;
        mug.ensureSelectionArrays();
        CHECK(mug.bridgeEdgeLoops(SelectionMode::FACE, 5, 0, true, 1.0f), "Cubic Hermite mug handle bridge should succeed");
        CHECK(checkAllEdgesManifold(mug), "Cubic Hermite mug handle bridge must stay watertight");
        float maxArchX = -100.0f;
        float minMidX = 100.0f;
        float maxMidX = -100.0f;
        for (const Vec3& v : mug.vertices) {
            maxArchX = std::max(maxArchX, v.x);
            if (std::fabs(v.y) < 0.25f && v.x > baseMaxX + 0.05f) {
                minMidX = std::min(minMidX, v.x);
                maxMidX = std::max(maxMidX, v.x);
            }
        }
        CHECK(maxArchX > baseMaxX + 0.45f, "Cubic Hermite mug handle must arch outward in +X");
        // Parallel-transport alignment must preserve full cross-section thickness at mid-arch (no bow-tie pinch!)
        CHECK((maxMidX - minMidX) > 0.15f, "Mug handle mid-arch must not pinch (no 180-deg twist)");
        for (size_t fi = 0; fi < mug.faces.size(); ++fi) {
            const Vec3 n = mug.computeFaceNormal(fi);
            CHECK(isFiniteVec3(n) && length(n) > 1e-4f, "Bridge mug handle face normal must be non-degenerate");
        }
    }

    // 4. 3-loop Loft with Catmull-Rom Cubic interpolation
    {
        EditableMesh m;
        // 3 square rings at y=0, y=1.5 (shifted +X by 1.2), y=3.0
        m.vertices = {
            {-0.5f, 0.0f, -0.5f}, {0.5f, 0.0f, -0.5f}, {0.5f, 0.0f, 0.5f}, {-0.5f, 0.0f, 0.5f},
            { 0.7f, 1.5f, -0.5f}, {1.7f, 1.5f, -0.5f}, {1.7f, 1.5f, 0.5f}, { 0.7f, 1.5f, 0.5f},
            {-0.5f, 3.0f, -0.5f}, {0.5f, 3.0f, -0.5f}, {0.5f, 3.0f, 0.5f}, {-0.5f, 3.0f, 0.5f}
        };
        m.faces = {
            {{0, 1, 2, 3}, kDefaultClayColorRGBA, false},
            {{4, 5, 6, 7}, kDefaultClayColorRGBA, false},
            {{8, 9, 10, 11}, kDefaultClayColorRGBA, false}
        };
        m.ensureSelectionArrays();
        m.selectedEdges = {
            EdgeKey(0, 1), EdgeKey(1, 2), EdgeKey(2, 3), EdgeKey(3, 0),
            EdgeKey(4, 5), EdgeKey(5, 6), EdgeKey(6, 7), EdgeKey(7, 4),
            EdgeKey(8, 9), EdgeKey(9, 10), EdgeKey(10, 11), EdgeKey(11, 8)
        };
        CHECK(m.bridgeEdgeLoops(SelectionMode::EDGE, 3, 0, true, 1.0f), "3-loop Cubic Loft should succeed");
        // 3 original faces + 2 segments * 4 rings * 4 quads = 3 + 32 = 35 faces
        CHECK(m.faces.size() == 35, "3-loop Loft with cuts=3 must add 32 quads");
    }

    pass("testBridgeEdgeLoops");
}

static void testSmoothAndUndoLimit() {
    // Smooth vertices pulls sharp cube corners inward
    {
        EditableMesh c = EditableMesh::createCube();
        const float origCornerLen = length(c.vertices[0]);
        CHECK(c.smoothSelected(0.5f, 2, SelectionMode::OBJECT), "smoothSelected should succeed");
        const float newCornerLen = length(c.vertices[0]);
        CHECK(newCornerLen < origCornerLen - 0.05f, "smoothSelected must shrink cube corners inward");
    }

    // Bounded undo limit clamped strictly to [10, 64]
    {
        Scene s;
        s.setMaxUndoSteps(5);
        CHECK(s.getMaxUndoSteps() == Scene::kMinUndoSteps, "Undo limit below min must clamp to 10");
        s.setMaxUndoSteps(9999);
        CHECK(s.getMaxUndoSteps() == Scene::kMaxUndoSteps, "Undo limit above max must clamp to 64");

        for (int i = 0; i < 80; ++i) {
            s.pushUndo();
        }
        int undoCount = 0;
        while (s.undo()) ++undoCount;
        CHECK(undoCount == static_cast<int>(Scene::kMaxUndoSteps), "Pushing 80 snapshots must retain at most 64");
    }

    pass("testSmoothAndUndoLimit");
}

static void testConnectVerticesCut() {
    auto verifyWatertight = [](const EditableMesh& m, const char* label) {
        std::map<EdgeKey, int> edgeCounts;
        for (const auto& f : m.faces) {
            const size_t n = f.indices.size();
            for (size_t i = 0; i < n; ++i) {
                edgeCounts[EdgeKey(f.indices[i], f.indices[(i + 1) % n])]++;
            }
        }
        for (const auto& kv : edgeCounts) {
            CHECK(kv.second == 2, label);
        }
    };

    // 1. Same-face diagonal cut on Cube face 0 {4, 5, 6, 7} between vertices 4 and 6
    {
        EditableMesh c = EditableMesh::createCube();
        c.ensureSelectionArrays();
        c.selectedVertices[4] = true;
        c.selectedVertices[6] = true;
        CHECK(c.connectSelectedVertices(SelectionMode::VERTEX), "Same-face diagonal vertex cut should succeed");
        CHECK(c.faces.size() == 7, "Cube with 1 diagonal face cut must have 7 faces");
        CHECK(c.selectedEdges.count(EdgeKey(4, 6)) == 1, "New diagonal edge (4, 6) must be selected");
        verifyWatertight(c, "Cube after diagonal vertex cut must remain watertight");
    }

    // 2. Multi-face path cut across subdivided 2x2 Plane between opposite outer corners (0 and 2)
    {
        EditableMesh p = EditableMesh::createPlane();
        CHECK(p.subdivideSelectedFaces(1, 0.0f), "Plane subdivide should succeed");
        CHECK(p.faces.size() == 4, "Subdivided plane must have 4 quads");
        p.ensureSelectionArrays();
        p.selectedVertices[0] = true;
        p.selectedVertices[2] = true;
        CHECK(p.connectSelectedVertices(SelectionMode::VERTEX), "Multi-face vertex cut across 2x2 plane should succeed");
        CHECK(p.faces.size() >= 6, "Cutting across 2x2 plane must increase face count to >= 6");
        CHECK(!p.selectedEdges.empty(), "Cut edges must be selected after multi-face cut");
        for (const Face& f : p.faces) {
            CHECK(f.indices.size() >= 3, "Cut face must have >= 3 verts");
            for (uint32_t vi : f.indices) {
                CHECK(vi < p.vertices.size(), "Cut face vertex index must be in bounds");
            }
        }
    }

    pass("testConnectVerticesCut");
}

static void testDissolve() {
    auto verifyWatertight = [](const EditableMesh& m, const char* label) {
        std::map<EdgeKey, int> edgeCounts;
        for (const auto& f : m.faces) {
            const size_t n = f.indices.size();
            for (size_t i = 0; i < n; ++i) {
                edgeCounts[EdgeKey(f.indices[i], f.indices[(i + 1) % n])]++;
            }
        }
        for (const auto& kv : edgeCounts) {
            CHECK(kv.second == 2, label);
        }
    };

    // 1. Dissolve center vertex of a subdivided cube face (merges 4 quads into 1 quad: 24 -> 21 faces)
    {
        EditableMesh c = EditableMesh::createCube();
        CHECK(c.subdivideSelectedFaces(1, 0.0f), "Subdivide cube should succeed");
        CHECK(c.faces.size() == 24, "Subdivided cube must have 24 faces");
        // Find a face-center vertex (valence 4 lying on z == +0.5, x == 0, y == 0)
        uint32_t centerV = UINT32_MAX;
        for (uint32_t i = 0; i < static_cast<uint32_t>(c.vertices.size()); ++i) {
            const Vec3& p = c.vertices[i];
            if (std::fabs(p.z - 0.5f) < 1e-4f && std::fabs(p.x) < 1e-4f && std::fabs(p.y) < 1e-4f) {
                centerV = i;
                break;
            }
        }
        CHECK(centerV != UINT32_MAX, "Center vertex on +Z face must exist");
        c.ensureSelectionArrays();
        c.selectedVertices[centerV] = true;
        CHECK(c.dissolveSelected(SelectionMode::VERTEX), "Vertex dissolve should succeed");
        CHECK(c.faces.size() == 21, "Dissolving 1 center vertex on subdivided cube must yield 21 faces");
        verifyWatertight(c, "Cube after vertex dissolve must stay watertight");
    }

    // 2. Dissolve 1 interior edge shared by 2 quads (24 -> 23 faces)
    {
        EditableMesh c = EditableMesh::createCube();
        CHECK(c.subdivideSelectedFaces(1, 0.0f), "Subdivide cube should succeed");
        c.ensureSelectionArrays();
        // Pick an edge strictly inside +Z face (connecting center to midpoint)
        bool foundEdge = false;
        for (const EdgeKey& e : c.getUniqueEdges()) {
            const Vec3& a = c.vertices[e.a];
            const Vec3& b = c.vertices[e.b];
            if (std::fabs(a.z - 0.5f) < 1e-4f && std::fabs(b.z - 0.5f) < 1e-4f &&
                ((std::fabs(a.x) < 1e-4f && std::fabs(a.y) < 1e-4f) ||
                 (std::fabs(b.x) < 1e-4f && std::fabs(b.y) < 1e-4f))) {
                c.selectedEdges.insert(e);
                foundEdge = true;
                break;
            }
        }
        CHECK(foundEdge, "Interior +Z edge must exist");
        CHECK(c.dissolveSelected(SelectionMode::EDGE), "Edge dissolve should succeed");
        CHECK(c.faces.size() == 23, "Dissolving 1 interior edge must yield 23 faces");
        verifyWatertight(c, "Cube after edge dissolve must stay watertight");
    }

    // 3. Dissolve 2 adjacent selected faces (24 -> 23 faces)
    {
        EditableMesh c = EditableMesh::createCube();
        CHECK(c.subdivideSelectedFaces(1, 0.0f), "Subdivide cube should succeed");
        c.faces[0].selected = true;
        c.faces[1].selected = true;
        CHECK(c.dissolveSelected(SelectionMode::FACE), "Face dissolve should succeed");
        CHECK(c.faces.size() == 23, "Dissolving 2 adjacent faces must yield 23 faces");
        verifyWatertight(c, "Cube after face dissolve must stay watertight");
    }

    pass("testDissolve");
}

static void testKnifeCutByPlane() {
    auto verifyWatertight = [](const EditableMesh& m, const char* label) {
        std::map<EdgeKey, int> edgeCounts;
        for (const auto& f : m.faces) {
            const size_t n = f.indices.size();
            for (size_t i = 0; i < n; ++i) {
                edgeCounts[EdgeKey(f.indices[i], f.indices[(i + 1) % n])]++;
            }
        }
        for (const auto& kv : edgeCounts) {
            CHECK(kv.second == 2, label);
        }
    };

    // 1. Full plane slice x = 0 on Cube -> 10 faces, watertight, 4 new cut edges selected
    {
        EditableMesh c = EditableMesh::createCube();
        std::vector<bool> mask(c.faces.size(), true);
        CHECK(c.knifeCutByPlane({0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, mask), "Full knifeCutByPlane should succeed");
        CHECK(c.faces.size() == 10, "Cube sliced by x=0 must produce 10 faces");
        CHECK(c.selectedEdges.size() == 4, "Cube sliced by x=0 must select 4 new cut edges");
        verifyWatertight(c, "Full knife cut cube must stay watertight");
    }

    // 2. Partial mask (only front face 0) -> splits front face into 2 quads + inserts verts in top/bottom (zero T-junctions)
    {
        EditableMesh c = EditableMesh::createCube();
        std::vector<bool> mask(c.faces.size(), false);
        mask[0] = true;
        CHECK(c.knifeCutByPlane({0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, mask), "Partial knifeCutByPlane should succeed");
        CHECK(c.faces.size() == 7, "Partial 1-face knife cut on cube must produce 7 faces");
        CHECK(c.selectedEdges.size() == 1, "Partial 1-face knife cut must select 1 new cut edge");
        verifyWatertight(c, "Partial knife cut cube must stay watertight with zero T-junctions");
    }

    // 3. Bounded diagonal cut across 2 opposite vertices on a single quad of a subdivided cube
    // must split ONLY that 1 masked quad, leaving all neighboring faces unsplit!
    {
        EditableMesh c = EditableMesh::createCube().buildSubdividedCopy(1, true); // 24 quads
        const size_t beforeFaces = c.faces.size();
        const Face& f = c.faces[0];
        const Vec3 p0 = c.vertices[f.indices[0]];
        const Vec3 p2 = c.vertices[f.indices[2]];
        const Vec3 edgeDir = normalize(p2 - p0);
        const Vec3 fN = normalize(c.computeFaceNormal(0));
        const Vec3 cutN = normalize(cross(edgeDir, fN));
        std::vector<bool> mask(c.faces.size(), false);
        mask[0] = true;
        CHECK(c.knifeCutByPlane(p0, cutN, mask), "Single-quad diagonal knife cut should succeed");
        CHECK(c.faces.size() == beforeFaces + 1, "Diagonal cut masked to 1 quad must only add 1 face");
        CHECK(c.selectedEdges.size() == 1, "Diagonal cut masked to 1 quad must select exactly 1 cut edge");
        verifyWatertight(c, "Bounded single-quad diagonal cut must stay watertight");
    }

    pass("testKnifeCutByPlane");
}

static void testSubdivisionSurface() {
    // 1. Catmull-Clark Level 1 & Level 2 on Cube
    {
        EditableMesh c = EditableMesh::createCube();
        const float origCornerLen = length(c.vertices[0]);
        EditableMesh lv1 = c.buildSubdividedCopy(1, false);
        CHECK(lv1.faces.size() == 24 && lv1.vertices.size() == 26, "Catmull-Clark L1 cube must be 24 quads / 26 verts");
        CHECK(checkAllEdgesManifold(lv1), "Catmull-Clark L1 cube must stay watertight");
        CHECK(length(lv1.vertices[0]) < origCornerLen - 0.1f, "Catmull-Clark L1 must smooth corners inward");
        for (size_t fi = 0; fi < lv1.faces.size(); ++fi) {
            CHECK(dot(lv1.computeFaceNormal(fi), lv1.computeFaceCentroid(fi)) > 0.0f, "Catmull-Clark L1 face normals must point outward");
        }

        EditableMesh lv2 = c.buildSubdividedCopy(2, false);
        CHECK(lv2.faces.size() == 96 && lv2.vertices.size() == 98, "Catmull-Clark L2 cube must be 96 quads / 98 verts");
        CHECK(checkAllEdgesManifold(lv2), "Catmull-Clark L2 cube must stay watertight");
        // Base cage must be untouched
        CHECK(c.faces.size() == 6 && c.vertices.size() == 8, "Subsurf must remain non-destructive on base cage");
    }

    // 2. Simple mode preserves corner positions exactly
    {
        EditableMesh c = EditableMesh::createCube();
        EditableMesh s1 = c.buildSubdividedCopy(1, true);
        CHECK(s1.faces.size() == 24 && s1.vertices.size() == 26, "Simple L1 cube must be 24 quads / 26 verts");
        CHECK(checkAllEdgesManifold(s1), "Simple L1 cube must stay watertight");
        CHECK(std::fabs(length(s1.vertices[0]) - length(c.vertices[0])) < 1e-5f, "Simple mode must not move original corners");
    }

    // 3. Open boundary Plane keeps corners pinned without shrinking
    {
        EditableMesh p = EditableMesh::createPlane();
        const AABB baseBox = p.computeAABB();
        EditableMesh p1 = p.buildSubdividedCopy(1, false);
        CHECK(p1.faces.size() == 4, "Plane L1 must produce 4 quads");
        const AABB b1 = p1.computeAABB();
        CHECK(std::fabs(b1.min.x - baseBox.min.x) < 1e-4f && std::fabs(b1.max.x - baseBox.max.x) < 1e-4f, "Open plane X bounds must remain pinned");
        CHECK(std::fabs(b1.min.z - baseBox.min.z) < 1e-4f && std::fabs(b1.max.z - baseBox.max.z) < 1e-4f, "Open plane Z bounds must remain pinned");
        EditableMesh p2 = p.buildSubdividedCopy(2, false);
        CHECK(p2.faces.size() == 16, "Plane L2 must produce 16 quads");
    }

    // 4. Edge Crease = 1.0 preserves sharp cube corners
    {
        EditableMesh c = EditableMesh::createCube();
        const float origCornerLen = length(c.vertices[0]);
        for (const EdgeKey& e : c.getUniqueEdges()) {
            c.edgeCreases[e] = 1.0f;
        }
        EditableMesh creased = c.buildSubdividedCopy(1, false);
        CHECK(creased.faces.size() == 24, "Creased Catmull-Clark L1 must still produce 24 quads");
        CHECK(std::fabs(length(creased.vertices[0]) - origCornerLen) < 1e-4f, "Full edge crease (1.0) must keep corners sharp");
        CHECK(creased.edgeCreases.size() == 24, "Creases must propagate to all 24 split sub-edges");
    }

    // 5. Scene Apply + ProjectIO v2 round-trip (subsurf + edgeCreases)
    {
        Scene src;
        SceneObject* obj = src.getActiveObject();
        CHECK(obj != nullptr, "Active object must exist");
        obj->mesh.edgeCreases[EdgeKey(0, 1)] = 0.75f;
        CHECK(src.setActiveSubsurf(true, 2, true), "setActiveSubsurf should succeed");
        CHECK(obj->mesh.faces.size() == 6, "Non-destructive subsurf must keep base cage at 6 faces");

        CameraState cam;
        std::vector<uint8_t> bytes = ProjectIO::serialize(src, cam);
        Scene dst;
        CameraState camOut;
        CHECK(ProjectIO::deserialize(bytes.data(), bytes.size(), dst, camOut), "ProjectIO v2 deserialize should succeed");
        const SceneObject* dObj = dst.getActiveObject();
        CHECK(dObj && dObj->subsurfEnabled && dObj->subsurfLevels == 2 && dObj->subsurfSimple, "Subsurf flags must round-trip in ProjectIO v2");
        auto itC = dObj->mesh.edgeCreases.find(EdgeKey(0, 1));
        CHECK(itC != dObj->mesh.edgeCreases.end() && std::fabs(itC->second - 0.75f) < 1e-4f, "Edge crease must round-trip in ProjectIO v2");

        CHECK(dst.applyActiveSubsurf(), "applyActiveSubsurf should succeed");
        CHECK(!dst.getActiveObject()->subsurfEnabled && dst.getActiveObject()->mesh.faces.size() == 96, "Apply must bake 96 quads and disable modifier");
    }

    pass("testSubdivisionSurface");
}

static void testLoopToolsCircle() {
    // 1. 2x2 (4 faces) on subdivided cube +Z face -> 8 boundary verts on exact circle, 1 interior center at (0,0,0.5)
    {
        EditableMesh m = EditableMesh::createCube().buildSubdividedCopy(1, true); // 24 quads
        int sel = 0;
        for (size_t fi = 0; fi < m.faces.size(); ++fi) {
            if (m.computeFaceNormal(fi).z > 0.9f) {
                m.faces[fi].selected = true;
                ++sel;
            }
        }
        CHECK(sel == 4, "Subdivided cube must have 4 +Z faces");
        CHECK(m.circleSelected(SelectionMode::FACE, 1.0f, 1.0f, true, true), "4-face circleSelected should succeed");
        CHECK(checkAllEdgesManifold(m), "4-face circleSelected cube must stay watertight");

        // Boundary verts on z=0.5 (excluding center vertex) must lie on exact circle
        float minR = 1e9f, maxR = -1e9f;
        int boundaryCount = 0;
        bool foundCenter = false;
        for (const Vec3& v : m.vertices) {
            if (v.z > 0.49f) {
                const float r = std::hypot(v.x, v.y);
                if (r < 0.05f) {
                    CHECK(r < 1e-4f, "Center interior vertex of 2x2 circle must stay centered at (0,0)");
                    foundCenter = true;
                } else {
                    CHECK(std::fabs(v.z - 0.5f) < 1e-4f, "Flattened circle vertex must stay on z=0.5 plane");
                    minR = std::min(minR, r);
                    maxR = std::max(maxR, r);
                    ++boundaryCount;
                }
            }
        }
        CHECK(foundCenter && boundaryCount == 8, "2x2 circle must have 8 boundary verts and 1 interior center");
        CHECK((maxR - minR) < 1e-4f, "All 8 boundary verts of 2x2 circle must have identical radius");
    }

    // 2. 3x3 (9 faces) grid patch -> 12 boundary verts on exact circle, 4 interior verts strictly inside
    {
        EditableMesh grid;
        const int N = 3;
        for (int iy = 0; iy <= N; ++iy) {
            for (int ix = 0; ix <= N; ++ix) {
                const float x = -1.5f + static_cast<float>(ix);
                const float y = -1.5f + static_cast<float>(iy);
                grid.vertices.push_back({x, y, 0.0f});
            }
        }
        for (int iy = 0; iy < N; ++iy) {
            for (int ix = 0; ix < N; ++ix) {
                const uint32_t a = static_cast<uint32_t>(iy * (N + 1) + ix);
                const uint32_t b = a + 1;
                const uint32_t c = a + (N + 1) + 1;
                const uint32_t d = a + (N + 1);
                grid.faces.push_back({{a, b, c, d}, kDefaultClayColorRGBA, true});
            }
        }
        grid.ensureSelectionArrays();
        CHECK(grid.circleSelected(SelectionMode::FACE, 1.0f, 1.0f, true, true), "9-face circleSelected should succeed");
        float minB = 1e9f, maxB = -1e9f;
        int interiorCount = 0;
        for (size_t i = 0; i < grid.vertices.size(); ++i) {
            const int ix = static_cast<int>(i % (N + 1));
            const int iy = static_cast<int>(i / (N + 1));
            const bool isBoundary = (ix == 0 || ix == N || iy == 0 || iy == N);
            const float r = std::hypot(grid.vertices[i].x, grid.vertices[i].y);
            if (isBoundary) {
                minB = std::min(minB, r);
                maxB = std::max(maxB, r);
            } else {
                ++interiorCount;
                CHECK(r < 1.15f, "3x3 interior vertex must smooth cleanly inside circle boundary");
            }
        }
        CHECK(interiorCount == 4, "3x3 grid must have 4 interior vertices");
        CHECK((maxB - minB) < 1e-4f, "All 12 boundary verts of 3x3 circle must have identical radius");
    }

    // 3. EDGE mode loop with radiusScale = 1.2f
    {
        EditableMesh m;
        m.vertices = {{-1, 0, -1}, {1, 0, -1}, {1, 0, 1}, {-1, 0, 1}};
        m.faces = {{{0, 1, 2, 3}, kDefaultClayColorRGBA, false}};
        m.ensureSelectionArrays();
        m.selectedEdges = {EdgeKey(0, 1), EdgeKey(1, 2), EdgeKey(2, 3), EdgeKey(3, 0)};
        CHECK(m.circleSelected(SelectionMode::EDGE, 1.0f, 1.2f, true, true), "EDGE mode circleSelected should succeed");
        const float expectedR = std::sqrt(2.0f) * 1.2f;
        for (const Vec3& v : m.vertices) {
            const float r = std::hypot(v.x, v.z);
            CHECK(std::fabs(r - expectedR) < 1e-3f, "EDGE mode circleSelected must match scaled radius");
        }
    }

    pass("testLoopToolsCircle");
}

static void testLoopCutBevelWorkflow() {
    // 1. Cube Loop Cut -> immediate Edge Bevel (segments=1 with width > 0.24f and segments=3)
    {
        EditableMesh c = EditableMesh::createCube();
        CHECK(c.loopCutEdgeRing(EdgeKey(0, 1), 0.5f), "Cube loop cut should succeed");
        CHECK(c.selectedEdges.size() == 4, "Loop cut must leave 4 new loop edges selected");
        CHECK(c.bevelSelected(0.30f, SelectionMode::EDGE, 1, true, 0.5f), "Loop cut -> Bevel(0.30) must succeed");
        CHECK(c.faces.size() == 14, "Cube loop cut (10) + bevel seg=1 (+4) must be 14 faces");
        CHECK(c.selectedEdges.size() == 8, "Bevel seg=1 in EDGE mode must select 2 parallel loops (8 edges)");
        CHECK(checkAllEdgesManifold(c), "Cube loop cut + bevel seg=1 must stay watertight");
        // Verify symmetric offset reached 0.30 (NOT prematurely clamped to 0.24!)
        float minAbsX = 10.0f;
        for (const Vec3& v : c.vertices) {
            if (std::fabs(v.x) < 0.45f) minAbsX = std::min(minAbsX, std::fabs(v.x));
        }
        CHECK(minAbsX > 0.28f && minAbsX < 0.32f, "Interior loop bevel must offset symmetrically to ~0.30");
    }

    // 2. Curved Cylinder interior Loop Cut -> Bevel segments=3 preserves cylinder radius (no flattening!)
    {
        EditableMesh cyl = EditableMesh::createCylinder(16);
        CHECK(cyl.loopCutEdgeRing(EdgeKey(0, 16), 0.5f), "Cylinder waist loop cut should succeed");
        CHECK(cyl.bevelSelected(0.18f, SelectionMode::EDGE, 3, true, 0.5f), "Cylinder loop cut bevel seg=3 should succeed");
        CHECK(checkAllEdgesManifold(cyl), "Cylinder loop cut bevel seg=3 must stay watertight");
        for (const Vec3& v : cyl.vertices) {
            if (std::fabs(v.y) < 0.25f) {
                const float r = std::sqrt(v.x * v.x + v.z * v.z);
                CHECK(std::fabs(r - 0.5f) < 0.02f, "Interior curved loop bevel must preserve cylinder radius");
            }
        }
    }

    // 3. Single-step loopCutWithSpread
    {
        EditableMesh c = EditableMesh::createCube();
        CHECK(c.loopCutWithSpread(EdgeKey(0, 1), 0.5f, 0.15f, 2, true), "loopCutWithSpread should succeed");
        CHECK(checkAllEdgesManifold(c), "loopCutWithSpread must stay watertight");
        CHECK(c.selectedEdges.size() == 12, "loopCutWithSpread(seg=2) must select 3 parallel loops (12 edges)");
    }

    // 4. Clamp Overlap on asymmetric Loop Cut (t = 0.20 with huge width = 0.80)
    {
        EditableMesh c = EditableMesh::createCube();
        CHECK(c.loopCutWithSpread(EdgeKey(0, 1), 0.20f, 0.80f, 1, true), "Clamped asymmetric loopCutWithSpread should succeed");
        CHECK(checkAllEdgesManifold(c), "Clamped asymmetric loopCutWithSpread must stay watertight");
        for (size_t fi = 0; fi < c.faces.size(); ++fi) {
            CHECK(dot(c.computeFaceNormal(fi), c.computeFaceCentroid(fi)) > 0.0f, "Clamped loop cut bevel normals must point outward");
        }
    }

    pass("testLoopCutBevelWorkflow");
}

static void testParametricPrimitiveSegments() {
    EditableMesh cyl32 = EditableMesh::createCylinder(32);
    CHECK(cyl32.faces.size() == 34, "Cylinder(32) should have 32 side quads + 2 caps");
    CHECK(cyl32.vertices.size() == 64, "Cylinder(32) should have 64 vertices");
    CHECK(checkAllEdgesManifold(cyl32), "Cylinder(32) must stay watertight");

    EditableMesh cone24 = EditableMesh::createCone(24);
    CHECK(cone24.faces.size() == 25, "Cone(24) should have 24 side tris + 1 base cap");

    EditableMesh sph = EditableMesh::createSphere(16, 24);
    CHECK(!sph.faces.empty() && !sph.vertices.empty(), "Sphere(16,24) should be non-empty");

    EditableMesh tor = EditableMesh::createTorus(24, 12);
    CHECK(tor.faces.size() == 24 * 12, "Torus(24,12) should have 24*12 quad faces");

    pass("testParametricPrimitiveSegments");
}

static void testBlenderWorkflowFeatures() {
    // 1. Solidify on open-top cube (5 faces) -> watertight manifold (5+5+4 = 14 faces)
    {
        EditableMesh open = EditableMesh::createCube();
        open.faces[4].selected = true;
        CHECK(open.deleteSelected(SelectionMode::FACE), "Delete top face for solidify test");
        CHECK(open.faces.size() == 5, "Open-top cube should have 5 faces");
        EditableMesh solid = open.buildSolidifiedCopy(0.1f, -1.0f);
        CHECK(solid.faces.size() == 14, "Solidified open-top cube must have 14 faces (5+5+4)");
        CHECK(checkAllEdgesManifold(solid), "Solidified open-top cube must be watertight");
    }

    // 1b. Solidify Even Thickness on open-top 24-segment cylinder (mug)
    {
        EditableMesh cyl = EditableMesh::createCylinder(24);
        for (size_t fi = 0; fi < cyl.faces.size(); ++fi) {
            if (cyl.computeFaceCentroid(fi).y > 0.4f) {
                cyl.faces[fi].selected = true;
            }
        }
        CHECK(cyl.deleteSelected(SelectionMode::FACE), "Delete top cap for cylinder solidify test");
        const size_t origV = cyl.vertices.size();
        EditableMesh solid = cyl.buildSolidifiedCopy(0.1f, -1.0f);
        CHECK(checkAllEdgesManifold(solid), "Solidified open-top cylinder must be watertight");

        float topInnerR = 0.0f, botInnerR = 0.0f;
        int topCnt = 0, botCnt = 0;
        float minOuterY = 1e9f, minInnerY = 1e9f;
        for (size_t i = 0; i < origV; ++i) {
            const Vec3& vo = solid.vertices[i];
            const Vec3& vi = solid.vertices[origV + i];
            const float ri = std::hypot(vi.x, vi.z);
            minOuterY = std::min(minOuterY, vo.y);
            minInnerY = std::min(minInnerY, vi.y);
            if (vo.y > 0.0f) { topInnerR += ri; ++topCnt; }
            else { botInnerR += ri; ++botCnt; }
        }
        topInnerR /= static_cast<float>(std::max(topCnt, 1));
        botInnerR /= static_cast<float>(std::max(botCnt, 1));
        CHECK(std::fabs(topInnerR - botInnerR) < 1e-3f, "Cylinder top and bottom inner wall radius must match (even thickness)");
        CHECK(std::fabs((minInnerY - minOuterY) - 0.1f) < 1e-3f, "Cylinder bottom floor thickness must equal 0.10");
    }

    // 2. Apply Transform (bake scale 2,1,1 into verts, reset scale to 1,1,1)
    {
        Scene s;
        SceneObject* o = s.getActiveObject();
        o->transform.scale = {2.0f, 1.0f, 1.0f};
        const float origWorldWidth = 2.0f;
        CHECK(s.applyActiveTransform(), "applyActiveTransform should succeed");
        CHECK(std::fabs(o->transform.scale.x - 1.0f) < 1e-5f, "Scale X must reset to 1");
        const AABB box = o->mesh.computeAABB();
        CHECK(std::fabs((box.max.x - box.min.x) - origWorldWidth) < 1e-4f, "World width must stay 2.0");
    }

    // 3. Set Origin to Bottom (minY becomes 0.0f)
    {
        Scene s;
        SceneObject* o = s.getActiveObject();
        CHECK(s.setActiveOrigin(1), "setActiveOrigin(BOTTOM) should succeed");
        const AABB box = o->mesh.computeAABB();
        CHECK(std::fabs(box.min.y) < 1e-4f, "Local minY must be 0.0 after Origin to Bottom");
        CHECK(std::fabs(o->transform.position.y - (-0.5f)) < 1e-4f, "World origin Y must shift to -0.5");
    }

    // 4. Isolate Object toggle (hide others -> restore all)
    {
        Scene s;
        int32_t secondId = s.addPrimitive(PrimitiveType::SPHERE);
        CHECK(s.isolateObject(secondId), "isolateObject should succeed");
        CHECK(!s.getObjects()[0].visible && s.getObjects()[1].visible, "Only isolated object should be visible");
        CHECK(s.isolateObject(secondId), "isolateObject second call should restore all");
        CHECK(s.getObjects()[0].visible && s.getObjects()[1].visible, "All objects should be visible again");
    }

    // 5. ProjectIO v3 round-trip preserves autoSmoothAngleDeg, solidifyEnabled, solidifyThickness
    {
        Scene s;
        s.setActiveAutoSmoothAngle(45.0f);
        s.setActiveSolidify(true, 0.15f);
        CameraState cam{};
        auto bytes = ProjectIO::serialize(s, cam);
        Scene loaded;
        CameraState loadedCam{};
        CHECK(ProjectIO::deserialize(bytes.data(), bytes.size(), loaded, loadedCam), "ProjectIO v3 deserialize should succeed");
        const SceneObject* o = loaded.getActiveObject();
        CHECK(std::fabs(o->autoSmoothAngleDeg - 45.0f) < 1e-3f, "autoSmoothAngleDeg must round-trip");
        CHECK(o->solidifyEnabled, "solidifyEnabled must round-trip");
        CHECK(std::fabs(o->solidifyThickness - 0.15f) < 1e-3f, "solidifyThickness must round-trip");
    }

    pass("testBlenderWorkflowFeatures");
}

static void testSculptBrushes() {
    EditableMesh m = EditableMesh::createCube();
    CHECK(m.subdivideSelectedFaces(1, 0.0f), "Subdivide cube for sculpt test");
    // Find top center vertex near (0, 0.5, 0)
    int topCenter = -1;
    for (size_t i = 0; i < m.vertices.size(); ++i) {
        if (std::fabs(m.vertices[i].x) < 0.05f &&
            std::fabs(m.vertices[i].y - 0.5f) < 0.05f &&
            std::fabs(m.vertices[i].z) < 0.05f) {
            topCenter = static_cast<int>(i);
            break;
        }
    }
    CHECK(topCenter >= 0, "Should find top center vertex on subdivided cube");
    const float y0 = m.vertices[topCenter].y;

    // DRAW Add pushes +Y
    CHECK(m.applySculptDab(SculptBrush::DRAW, {0.0f, 0.5f, 0.0f}, {0.0f, 1.0f, 0.0f}, 0.4f, 0.8f, false),
          "Sculpt DRAW Add should succeed");
    const float yAdd = m.vertices[topCenter].y;
    CHECK(yAdd > y0 + 0.01f, "Sculpt DRAW Add must raise top center vertex");

    // DRAW Subtract pulls -Y
    CHECK(m.applySculptDab(SculptBrush::DRAW, {0.0f, yAdd, 0.0f}, {0.0f, 1.0f, 0.0f}, 0.4f, 0.8f, true),
          "Sculpt DRAW Subtract should succeed");
    CHECK(m.vertices[topCenter].y < yAdd - 0.01f, "Sculpt DRAW Subtract must lower top center vertex");

    // SMOOTH, INFLATE, FLATTEN, CREASE all succeed and stay finite
    CHECK(m.applySculptDab(SculptBrush::SMOOTH, {0.0f, 0.5f, 0.0f}, {0.0f, 1.0f, 0.0f}, 0.45f, 0.6f, false),
          "Sculpt SMOOTH should succeed");
    CHECK(m.applySculptDab(SculptBrush::INFLATE, {0.0f, 0.5f, 0.0f}, {0.0f, 1.0f, 0.0f}, 0.45f, 0.5f, false),
          "Sculpt INFLATE should succeed");
    CHECK(m.applySculptDab(SculptBrush::FLATTEN, {0.0f, 0.5f, 0.0f}, {0.0f, 1.0f, 0.0f}, 0.45f, 0.7f, false),
          "Sculpt FLATTEN should succeed");
    CHECK(m.applySculptDab(SculptBrush::CREASE, {0.0f, 0.5f, 0.0f}, {0.0f, 1.0f, 0.0f}, 0.45f, 0.6f, false),
          "Sculpt CREASE should succeed");
    for (const Vec3& v : m.vertices) {
        CHECK(isFiniteVec3(v), "All sculpted vertices must remain finite");
    }

    pass("testSculptBrushes");
}

static void testImporter() {
    // 1. OBJ: v, vn, vt, triangle, quad, n-gon, negative indices, vertex color, default gray, inverted vn winding fix
    {
        const std::string obj =
            "# Korbelo importer test\n"
            "o TestMesh\n"
            "v 0 0 0 1 0 0\n"
            "v 1 0 0 1 0 0\n"
            "v 1 1 0 1 0 0\n"
            "v 0 1 0\n"
            "v 2 0 0\n"
            "v 2 1 0\n"
            "v 1.5 1.5 0\n"
            "vt 0 0\n"
            "vt 1 0\n"
            "vt 1 1\n"
            "vt 0 1\n"
            "vn 0 0 -1\n"
            "f 1/1/1 2/2/1 3/3/1 4/4/1\n" // quad with inverted vn -> winding reversed
            "f -4 -3 -2 -1\n"              // negative index quad without vn
            "f 2 5 6 7 3\n";               // 5-gon (n-gon), default gray fallback on missing vertex colors

        ImportResult r = Importer::importFromMemory(
            reinterpret_cast<const uint8_t*>(obj.data()), obj.size(), "sample.obj");
        CHECK(r.error == ImportError::OK, "OBJ import should succeed");
        CHECK(r.objects.size() == 1, "OBJ should produce 1 object");
        const EditableMesh& m = r.objects[0].mesh;
        CHECK(m.faces.size() == 3, "OBJ should have 3 faces (2 quads + 1 pentagon)");
        CHECK(m.faces[0].indices.size() == 4, "First face must be a quad");
        CHECK(m.faces[2].indices.size() == 5, "Third face must be an n-gon (5 verts)");
        // Inverted vn (0,0,-1) on CCW XY quad should flip winding so face normal points toward -Z
        Vec3 n0 = m.computeFaceNormal(0);
        CHECK(n0.z < -0.5f, "Inverted vn should flip quad winding to match -Z normal");
        // Vertex colors preserved on face 0 (average of 3 red + 0 default = red)
        ColorRGBA c0 = ColorRGBA::fromU32(m.faces[0].colorRGBA);
        CHECK(c0.r > 0.9f && c0.g < 0.1f, "Face 0 should preserve imported red vertex color");
        // Face 2 has no vertex color -> default matte gray
        CHECK(m.faces[2].colorRGBA == kDefaultClayColorRGBA, "Face without colors must use default gray");
    }

    // 2. GLB round-trip via Exporter (vertex color mode)
    {
        Scene s;
        SceneObject* obj = s.getActiveObject();
        CHECK(obj != nullptr, "Scene should have default cube");
        obj->mesh.paintFace(0, 0xFF0000FF, false);
        ExportOptions opts{};
        opts.useTextureAtlas = false;
        std::vector<uint8_t> glb = Exporter::exportGLB(s, opts);
        CHECK(!glb.empty(), "GLB export should succeed for round-trip");

        ImportResult r = Importer::importFromMemory(glb.data(), glb.size(), "roundtrip.glb");
        CHECK(r.error == ImportError::OK, "GLB round-trip import should succeed");
        CHECK(r.objects.size() == 1, "GLB round-trip should produce 1 object");
        CHECK(!r.objects[0].mesh.faces.empty(), "GLB round-trip mesh must have faces");
        bool foundRedFace = false;
        for (const Face& f : r.objects[0].mesh.faces) {
            ColorRGBA c = ColorRGBA::fromU32(f.colorRGBA);
            if (c.r > 0.7f && c.g < 0.3f && c.b < 0.3f) {
                foundRedFace = true;
                break;
            }
        }
        CHECK(foundRedFace, "GLB round-trip should preserve COLOR_0 red face");
    }

    // 3. External .bin glTF returns EXTERNAL_BUFFER_UNSUPPORTED
    {
        const std::string extGltf =
            R"({"asset":{"version":"2.0"},"buffers":[{"uri":"mesh.bin","byteLength":36}]})";
        ImportResult r = Importer::importFromMemory(
            reinterpret_cast<const uint8_t*>(extGltf.data()), extGltf.size(), "ext.gltf");
        CHECK(r.error == ImportError::EXTERNAL_BUFFER_UNSUPPORTED,
              "External .bin glTF must return EXTERNAL_BUFFER_UNSUPPORTED");
    }

    // 4. Embedded base64 glTF import (1 triangle)
    {
        // 3 float32 positions: (0,0,0), (1,0,0), (0,1,0) => 36 bytes
        const std::string b64 = "AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAA";
        const std::string gltf =
            R"({"asset":{"version":"2.0"},)"
            R"("buffers":[{"uri":"data:application/octet-stream;base64,)" + b64 + R"(","byteLength":36}],)"
            R"("bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36}],)"
            R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}],)"
            R"("meshes":[{"name":"Tri","primitives":[{"attributes":{"POSITION":0}}]}]})";
        ImportResult r = Importer::importFromMemory(
            reinterpret_cast<const uint8_t*>(gltf.data()), gltf.size(), "tri.gltf");
        CHECK(r.error == ImportError::OK, "Embedded base64 glTF import should succeed");
        CHECK(r.objects.size() == 1 && r.objects[0].mesh.faces.size() == 1,
              "Embedded glTF should contain 1 triangle");
    }

    // 5. Corrupted / empty input returns INVALID_OR_UNSUPPORTED
    {
        ImportResult rEmpty = Importer::importFromMemory(nullptr, 0, "empty.glb");
        CHECK(rEmpty.error == ImportError::INVALID_OR_UNSUPPORTED, "Empty buffer must fail safely");

        const uint8_t badGlb[20] = {'g', 'l', 'T', 'F', 1, 0, 0, 0, 20, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        ImportResult rBad = Importer::importFromMemory(badGlb, sizeof(badGlb), "bad.glb");
        CHECK(rBad.error == ImportError::INVALID_OR_UNSUPPORTED, "GLB v1/corrupted must fail safely");
    }

    // 6. Normalization: tiny (0.001) and huge (1000.0) models scaled to ~2.0, centered XZ=0, minY=0
    {
        const std::string tinyObj =
            "v 10 5 20\n"
            "v 10.001 5 20\n"
            "v 10 5.001 20\n"
            "f 1 2 3\n";
        ImportResult rTiny = Importer::importFromMemory(
            reinterpret_cast<const uint8_t*>(tinyObj.data()), tinyObj.size(), "tiny.obj");
        CHECK(rTiny.error == ImportError::OK, "Tiny OBJ import should succeed");
        AABB bTiny = rTiny.objects[0].mesh.computeAABB();
        Vec3 szTiny = bTiny.size();
        float maxExtTiny = std::max({szTiny.x, szTiny.y, szTiny.z});
        CHECK(std::fabs(maxExtTiny - 2.0f) < 1e-2f, "Tiny model must scale up to ~2.0 extent");
        CHECK(std::fabs(bTiny.min.y) < 1e-3f, "Normalized model bottom Y must rest at 0");

        const std::string hugeObj =
            "v -500 100 -500\n"
            "v 500 100 -500\n"
            "v 0 1100 500\n"
            "f 1 2 3\n";
        ImportResult rHuge = Importer::importFromMemory(
            reinterpret_cast<const uint8_t*>(hugeObj.data()), hugeObj.size(), "huge.obj");
        CHECK(rHuge.error == ImportError::OK, "Huge OBJ import should succeed");
        AABB bHuge = rHuge.objects[0].mesh.computeAABB();
        Vec3 szHuge = bHuge.size();
        float maxExtHuge = std::max({szHuge.x, szHuge.y, szHuge.z});
        CHECK(std::fabs(maxExtHuge - 2.0f) < 1e-2f, "Huge model must scale down to ~2.0 extent");
        CHECK(std::fabs(bHuge.min.y) < 1e-3f, "Normalized huge model bottom Y must rest at 0");
    }

    pass("testImporter");
}

int main() {
    testMath();
    testPrimitives();
    testModelingOps();
    testBevelManifoldness();
    testDirtyVersionMonotonic();
    testRegionInset();
    testFillSelected();
    testSubObjectDuplicate();
    testExtrudeIndividual();
    testMergeByDistance();
    testLoopAndRingSelection();
    testSceneAndUndo();
    testProjectIO();
    testExporters();
    testCamera();
    testOrthographicCamera();
    testLoopCut();
    testParametricSubdivideAndToSphere();
    testDecimate();
    testBridgeEdgeLoops();
    testSmoothAndUndoLimit();
    testConnectVerticesCut();
    testDissolve();
    testKnifeCutByPlane();
    testSubdivisionSurface();
    testLoopCutBevelWorkflow();
    testLoopToolsCircle();
    testParametricPrimitiveSegments();
    testBlenderWorkflowFeatures();
    testSculptBrushes();
    testImporter();

    std::cout << "\nSummary: " << gPassed << " passed, " << gFailed << " failed\n";
    return (gFailed == 0) ? 0 : 1;
}
