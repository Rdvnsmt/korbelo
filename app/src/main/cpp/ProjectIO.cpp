#include "ProjectIO.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace mb {

namespace {

constexpr uint8_t kMagic[4] = {'M', 'Y', 'B', '1'};
constexpr uint32_t kFormatVersion = 4u;

constexpr uint32_t kMaxObjects = 100000u;
constexpr uint32_t kMaxNameLen = 4096u;
constexpr uint32_t kMaxVertices = 10000000u;
constexpr uint32_t kMaxFaces = 10000000u;
constexpr uint32_t kMaxFaceIndices = 65536u;

class ByteWriter {
public:
    std::vector<uint8_t>& buf;

    explicit ByteWriter(std::vector<uint8_t>& b) : buf(b) {}

    void writeU8(uint8_t v) { buf.push_back(v); }

    void writeU32(uint32_t v) {
        buf.push_back(static_cast<uint8_t>(v & 0xFFu));
        buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
        buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
        buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    }

    void writeI32(int32_t v) { writeU32(static_cast<uint32_t>(v)); }

    void writeF32(float v) {
        uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof(bits));
        writeU32(bits);
    }

    void writeBytes(const void* data, size_t len) {
        if (len == 0) return;
        const auto* p = static_cast<const uint8_t*>(data);
        buf.insert(buf.end(), p, p + len);
    }
};

class ByteReader {
public:
    const uint8_t* data = nullptr;
    size_t size = 0;
    size_t pos = 0;

    ByteReader(const uint8_t* d, size_t s) : data(d), size(s), pos(0) {}

    bool has(size_t n) const {
        return pos <= size && n <= (size - pos);
    }

    bool canHold(uint32_t count, size_t elemSize) const {
        if (elemSize == 0) return true;
        const size_t remaining = size - pos;
        return static_cast<size_t>(count) <= (remaining / elemSize);
    }

    bool readU8(uint8_t& out) {
        if (!has(1)) return false;
        out = data[pos++];
        return true;
    }

    bool readU32(uint32_t& out) {
        if (!has(4)) return false;
        out = static_cast<uint32_t>(data[pos])
            | (static_cast<uint32_t>(data[pos + 1]) << 8)
            | (static_cast<uint32_t>(data[pos + 2]) << 16)
            | (static_cast<uint32_t>(data[pos + 3]) << 24);
        pos += 4;
        return true;
    }

    bool readI32(int32_t& out) {
        uint32_t u = 0;
        if (!readU32(u)) return false;
        out = static_cast<int32_t>(u);
        return true;
    }

    bool readF32(float& out) {
        uint32_t u = 0;
        if (!readU32(u)) return false;
        std::memcpy(&out, &u, sizeof(out));
        return std::isfinite(out);
    }

    bool readBytes(void* dst, size_t len) {
        if (!has(len)) return false;
        if (len > 0) {
            std::memcpy(dst, data + pos, len);
            pos += len;
        }
        return true;
    }
};

} // namespace

std::vector<uint8_t> ProjectIO::serialize(const Scene& scene, const CameraState& cam) {
    std::vector<uint8_t> out;
    out.reserve(256);
    ByteWriter w(out);

    // Header
    w.writeBytes(kMagic, 4);
    w.writeU32(kFormatVersion);

    // CameraState
    w.writeF32(cam.target.x);
    w.writeF32(cam.target.y);
    w.writeF32(cam.target.z);
    w.writeF32(cam.yaw);
    w.writeF32(cam.pitch);
    w.writeF32(cam.distance);
    w.writeF32(cam.fovDeg);

    // Scene metadata
    const auto& objects = scene.getObjects();
    w.writeI32(scene.getActiveObjectId());
    w.writeU32(static_cast<uint32_t>(objects.size()));

    for (const SceneObject& obj : objects) {
        w.writeI32(obj.id);

        const uint32_t nameLen = static_cast<uint32_t>(obj.name.size());
        w.writeU32(nameLen);
        w.writeBytes(obj.name.data(), nameLen);

        w.writeU8(obj.visible ? 1u : 0u);
        w.writeU8(obj.mirrorX ? 1u : 0u);
        w.writeU8(obj.smoothShading ? 1u : 0u);

        w.writeF32(obj.transform.position.x);
        w.writeF32(obj.transform.position.y);
        w.writeF32(obj.transform.position.z);
        w.writeF32(obj.transform.rotationDeg.x);
        w.writeF32(obj.transform.rotationDeg.y);
        w.writeF32(obj.transform.rotationDeg.z);
        w.writeF32(obj.transform.scale.x);
        w.writeF32(obj.transform.scale.y);
        w.writeF32(obj.transform.scale.z);

        const uint32_t vertCount = static_cast<uint32_t>(obj.mesh.vertices.size());
        w.writeU32(vertCount);
        for (const Vec3& v : obj.mesh.vertices) {
            w.writeF32(v.x);
            w.writeF32(v.y);
            w.writeF32(v.z);
        }

        const uint32_t faceCount = static_cast<uint32_t>(obj.mesh.faces.size());
        w.writeU32(faceCount);
        for (const Face& f : obj.mesh.faces) {
            const uint32_t idxCount = static_cast<uint32_t>(f.indices.size());
            w.writeU32(idxCount);
            for (uint32_t idx : f.indices) {
                w.writeU32(idx);
            }
            w.writeU32(f.colorRGBA);
        }

        w.writeU8(obj.subsurfEnabled ? 1u : 0u);
        w.writeU8(static_cast<uint8_t>(std::clamp(obj.subsurfLevels, 0, 4)));
        w.writeU8(obj.subsurfSimple ? 1u : 0u);
        const uint32_t creaseCount = static_cast<uint32_t>(obj.mesh.edgeCreases.size());
        w.writeU32(creaseCount);
        for (const auto& kv : obj.mesh.edgeCreases) {
            w.writeU32(kv.first.a);
            w.writeU32(kv.first.b);
            w.writeF32(std::clamp(kv.second, 0.0f, 1.0f));
        }

        w.writeF32(std::clamp(obj.autoSmoothAngleDeg, 0.0f, 180.0f));
        w.writeU8(obj.solidifyEnabled ? 1u : 0u);
        w.writeF32(std::clamp(obj.solidifyThickness, 0.005f, 2.0f));
        w.writeU8(obj.arrayEnabled ? 1u : 0u);
        w.writeI32(std::clamp(obj.arrayCount, 1, 20));
        w.writeF32(obj.arrayOffset.x);
        w.writeF32(obj.arrayOffset.y);
        w.writeF32(obj.arrayOffset.z);
    }

    return out;
}

bool ProjectIO::deserialize(const uint8_t* data, size_t size, Scene& outScene, CameraState& outCam) {
    if (!data || size < 8) {
        return false;
    }

    ByteReader r(data, size);

    uint8_t magic[4] = {};
    if (!r.readBytes(magic, 4) || std::memcmp(magic, kMagic, 4) != 0) {
        return false;
    }

    uint32_t version = 0;
    if (!r.readU32(version) || (version < 1u || version > kFormatVersion)) {
        return false;
    }

    CameraState cam;
    if (!r.readF32(cam.target.x) || !r.readF32(cam.target.y) || !r.readF32(cam.target.z) ||
        !r.readF32(cam.yaw) || !r.readF32(cam.pitch) ||
        !r.readF32(cam.distance) || !r.readF32(cam.fovDeg)) {
        return false;
    }

    int32_t activeObjectId = -1;
    uint32_t objectCount = 0;
    if (!r.readI32(activeObjectId) || !r.readU32(objectCount)) {
        return false;
    }
    if (objectCount > kMaxObjects) {
        return false;
    }
    // Minimum per-object size: id(4)+nameLen(4)+flags(3)+transform(36)+vertCount(4)+faceCount(4) = 55
    if (!r.canHold(objectCount, 55)) {
        return false;
    }

    std::vector<SceneObject> objects;
    objects.reserve(objectCount);

    int32_t maxId = 0;

    for (uint32_t oi = 0; oi < objectCount; ++oi) {
        SceneObject obj;

        if (!r.readI32(obj.id)) return false;
        if (obj.id > maxId) maxId = obj.id;

        uint32_t nameLen = 0;
        if (!r.readU32(nameLen) || nameLen > kMaxNameLen || !r.has(nameLen)) {
            return false;
        }
        obj.name.resize(nameLen);
        if (nameLen > 0 && !r.readBytes(obj.name.data(), nameLen)) {
            return false;
        }

        uint8_t vis = 0, mir = 0, sm = 0;
        if (!r.readU8(vis) || !r.readU8(mir) || !r.readU8(sm)) {
            return false;
        }
        if (vis > 1u || mir > 1u || sm > 1u) {
            return false;
        }
        obj.visible = (vis != 0u);
        obj.mirrorX = (mir != 0u);
        obj.smoothShading = (sm != 0u);

        if (!r.readF32(obj.transform.position.x) ||
            !r.readF32(obj.transform.position.y) ||
            !r.readF32(obj.transform.position.z) ||
            !r.readF32(obj.transform.rotationDeg.x) ||
            !r.readF32(obj.transform.rotationDeg.y) ||
            !r.readF32(obj.transform.rotationDeg.z) ||
            !r.readF32(obj.transform.scale.x) ||
            !r.readF32(obj.transform.scale.y) ||
            !r.readF32(obj.transform.scale.z)) {
            return false;
        }

        uint32_t vertCount = 0;
        if (!r.readU32(vertCount) || vertCount > kMaxVertices || !r.canHold(vertCount, 12)) {
            return false;
        }
        obj.mesh.vertices.resize(vertCount);
        for (uint32_t vi = 0; vi < vertCount; ++vi) {
            if (!r.readF32(obj.mesh.vertices[vi].x) ||
                !r.readF32(obj.mesh.vertices[vi].y) ||
                !r.readF32(obj.mesh.vertices[vi].z)) {
                return false;
            }
        }
        obj.mesh.selectedVertices.assign(vertCount, false);

        uint32_t faceCount = 0;
        // Minimum per-face size: indexCount(4) + colorRGBA(4) = 8
        if (!r.readU32(faceCount) || faceCount > kMaxFaces || !r.canHold(faceCount, 8)) {
            return false;
        }
        obj.mesh.faces.resize(faceCount);
        for (uint32_t fi = 0; fi < faceCount; ++fi) {
            uint32_t idxCount = 0;
            if (!r.readU32(idxCount) || idxCount > kMaxFaceIndices || !r.canHold(idxCount, 4)) {
                return false;
            }
            Face& f = obj.mesh.faces[fi];
            f.indices.resize(idxCount);
            for (uint32_t k = 0; k < idxCount; ++k) {
                uint32_t idx = 0;
                if (!r.readU32(idx) || idx >= vertCount) {
                    return false;
                }
                f.indices[k] = idx;
            }
            if (!r.readU32(f.colorRGBA)) {
                return false;
            }
            f.selected = false;
        }

        if (version >= 2u) {
            uint8_t ssEn = 0, ssLv = 1, ssSimple = 0;
            if (!r.readU8(ssEn) || !r.readU8(ssLv) || !r.readU8(ssSimple)) {
                return false;
            }
            obj.subsurfEnabled = (ssEn != 0u);
            obj.subsurfLevels = std::clamp(static_cast<int>(ssLv), 0, 4);
            obj.subsurfSimple = (ssSimple != 0u);

            uint32_t creaseCount = 0;
            if (!r.readU32(creaseCount) || creaseCount > kMaxFaces * 4u || !r.canHold(creaseCount, 12)) {
                return false;
            }
            for (uint32_t ci = 0; ci < creaseCount; ++ci) {
                uint32_t ea = 0, eb = 0;
                float val = 0.0f;
                if (!r.readU32(ea) || !r.readU32(eb) || !r.readF32(val)) {
                    return false;
                }
                if (ea < vertCount && eb < vertCount && ea != eb && val > 1e-4f) {
                    obj.mesh.edgeCreases[EdgeKey(ea, eb)] = std::clamp(val, 0.0f, 1.0f);
                }
            }
        }
        if (version >= 3u) {
            float autoSmooth = 35.0f;
            uint8_t solEn = 0;
            float solThick = 0.08f;
            if (!r.readF32(autoSmooth) || !r.readU8(solEn) || !r.readF32(solThick)) {
                return false;
            }
            obj.autoSmoothAngleDeg = std::clamp(autoSmooth, 0.0f, 180.0f);
            obj.solidifyEnabled = (solEn != 0u);
            obj.solidifyThickness = std::clamp(solThick, 0.005f, 2.0f);
        }
        if (version >= 4u) {
            uint8_t arrEn = 0;
            int32_t arrCnt = 3;
            float ox = 1.5f, oy = 0.0f, oz = 0.0f;
            if (!r.readU8(arrEn) || !r.readI32(arrCnt) ||
                !r.readF32(ox) || !r.readF32(oy) || !r.readF32(oz)) {
                return false;
            }
            obj.arrayEnabled = (arrEn != 0u);
            obj.arrayCount = std::clamp(static_cast<int>(arrCnt), 1, 20);
            obj.arrayOffset = {ox, oy, oz};
        }

        obj.mesh.dirtyVersion = 1u;
        objects.push_back(std::move(obj));
    }

    const int32_t nextId = (maxId < std::numeric_limits<int32_t>::max()) ? (maxId + 1) : maxId;
    outCam = cam;
    outScene.clearAndReplace(std::move(objects), activeObjectId, nextId);
    return true;
}

} // namespace mb
