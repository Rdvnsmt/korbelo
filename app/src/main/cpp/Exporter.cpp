#include "Exporter.h"

#include "VecMath.h"
#include "Mesh.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace mb {

namespace {

inline float sanitizeFloat(float v, float fallback = 0.0f) {
    return std::isfinite(v) ? v : fallback;
}

inline Vec3 sanitizeNormal(const Vec3& n) {
    Vec3 safe{sanitizeFloat(n.x, 0.0f), sanitizeFloat(n.y, 0.0f), sanitizeFloat(n.z, 0.0f)};
    float lenSq = lengthSq(safe);
    if (lenSq <= kEps * kEps || !std::isfinite(lenSq)) {
        return {0.0f, 1.0f, 0.0f};
    }
    float invLen = 1.0f / std::sqrt(lenSq);
    return {safe.x * invLen, safe.y * invLen, safe.z * invLen};
}

inline Vec3 sanitizePos(const Vec3& p) {
    return {sanitizeFloat(p.x, 0.0f), sanitizeFloat(p.y, 0.0f), sanitizeFloat(p.z, 0.0f)};
}

bool shouldIncludeObject(const SceneObject& obj, const ExportOptions& opts) {
    if (!opts.selectedObjectIds.empty()) {
        return std::find(opts.selectedObjectIds.begin(), opts.selectedObjectIds.end(), obj.id)
               != opts.selectedObjectIds.end();
    }
    return !opts.onlyVisible || obj.visible;
}

std::string sanitizeObjName(const std::string& name, int32_t id) {
    std::string out;
    out.reserve(name.size());
    for (unsigned char c : name) {
        if (c <= 0x20 || c == 0x7F) {
            out.push_back('_');
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    if (out.empty()) {
        out = "Object_" + std::to_string(id);
    }
    return out;
}

std::string escapeJsonString(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    char buf[7];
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

void appendU32LE(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

void appendU32BE(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
}

uint32_t computeCrc32(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            const uint32_t mask = -(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

uint32_t computeAdler32(const uint8_t* data, size_t len) {
    uint32_t a = 1u;
    uint32_t b = 0u;
    constexpr uint32_t kMod = 65521u;
    for (size_t i = 0; i < len; ++i) {
        a = (a + data[i]) % kMod;
        b = (b + a) % kMod;
    }
    return (b << 16) | a;
}

void appendPngChunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data, size_t len) {
    appendU32BE(out, static_cast<uint32_t>(len));
    const size_t crcStart = out.size();
    out.push_back(static_cast<uint8_t>(type[0]));
    out.push_back(static_cast<uint8_t>(type[1]));
    out.push_back(static_cast<uint8_t>(type[2]));
    out.push_back(static_cast<uint8_t>(type[3]));
    if (data && len > 0) {
        out.insert(out.end(), data, data + len);
    }
    const uint32_t crc = computeCrc32(out.data() + crcStart, out.size() - crcStart);
    appendU32BE(out, crc);
}

std::vector<uint8_t> encodePngRGBA(uint32_t width, uint32_t height, const std::vector<uint8_t>& rgba) {
    // Raw scanlines: each row prefixed by filter type 0 (None)
    const size_t rowBytes = static_cast<size_t>(width) * 4u;
    std::vector<uint8_t> raw;
    raw.reserve(static_cast<size_t>(height) * (rowBytes + 1u));
    for (uint32_t y = 0; y < height; ++y) {
        raw.push_back(0u);
        const size_t srcOff = static_cast<size_t>(y) * rowBytes;
        raw.insert(raw.end(), rgba.begin() + static_cast<ptrdiff_t>(srcOff),
                   rgba.begin() + static_cast<ptrdiff_t>(srcOff + rowBytes));
    }

    // Wrap raw bytes in zlib stream with uncompressed DEFLATE stored blocks
    std::vector<uint8_t> zlibData;
    zlibData.reserve(raw.size() + 32u);
    zlibData.push_back(0x78u); // CMF: deflate, 32K window
    zlibData.push_back(0x01u); // FLG: no dict, check bits valid

    size_t offset = 0;
    while (offset < raw.size() || raw.empty()) {
        const size_t chunk = std::min<size_t>(65535u, raw.size() - offset);
        const bool isFinal = (offset + chunk >= raw.size());
        zlibData.push_back(isFinal ? 0x01u : 0x00u);
        const uint16_t len16 = static_cast<uint16_t>(chunk);
        const uint16_t nlen16 = static_cast<uint16_t>(~len16);
        zlibData.push_back(static_cast<uint8_t>(len16 & 0xFFu));
        zlibData.push_back(static_cast<uint8_t>((len16 >> 8) & 0xFFu));
        zlibData.push_back(static_cast<uint8_t>(nlen16 & 0xFFu));
        zlibData.push_back(static_cast<uint8_t>((nlen16 >> 8) & 0xFFu));
        if (chunk > 0) {
            zlibData.insert(zlibData.end(),
                            raw.begin() + static_cast<ptrdiff_t>(offset),
                            raw.begin() + static_cast<ptrdiff_t>(offset + chunk));
        }
        offset += chunk;
        if (raw.empty()) break;
    }
    appendU32BE(zlibData, computeAdler32(raw.data(), raw.size()));

    std::vector<uint8_t> png;
    png.reserve(zlibData.size() + 64u);
    const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    png.insert(png.end(), sig, sig + 8);

    std::vector<uint8_t> ihdr;
    appendU32BE(ihdr, width);
    appendU32BE(ihdr, height);
    ihdr.push_back(8u); // bit depth
    ihdr.push_back(6u); // color type: RGBA
    ihdr.push_back(0u); // compression
    ihdr.push_back(0u); // filter
    ihdr.push_back(0u); // interlace
    appendPngChunk(png, "IHDR", ihdr.data(), ihdr.size());
    appendPngChunk(png, "IDAT", zlibData.data(), zlibData.size());
    appendPngChunk(png, "IEND", nullptr, 0);
    return png;
}

void appendF32LE(std::vector<uint8_t>& buf, float v) {
    uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    appendU32LE(buf, bits);
}

void padTo4Bytes(std::vector<uint8_t>& buf, uint8_t padByte) {
    size_t rem = buf.size() % 4;
    if (rem != 0) {
        buf.insert(buf.end(), 4 - rem, padByte);
    }
}

struct GlbBufferView {
    size_t offset = 0;
    size_t length = 0;
    uint32_t target = 0; // 0 = omitted (e.g. image), 34962 = ARRAY_BUFFER, 34963 = ELEMENT_ARRAY_BUFFER
};

struct GlbAccessor {
    size_t bufferView = 0;
    uint32_t componentType = 0; // 5126 = FLOAT, 5125 = UNSIGNED_INT
    size_t count = 0;
    const char* type = "SCALAR";
    bool hasMinMax = false;
    Vec3 minVal{0.0f, 0.0f, 0.0f};
    Vec3 maxVal{0.0f, 0.0f, 0.0f};
};

struct GlbMeshDesc {
    std::string name;
    size_t posAccessor = 0;
    size_t normAccessor = 0;
    size_t attrAccessor = 0; // TEXCOORD_0 when atlas enabled, COLOR_0 otherwise
    size_t idxAccessor = 0;
};

} // namespace

std::string Exporter::exportOBJ(const Scene& scene, const ExportOptions& opts) {
    std::ostringstream ss;
    ss.imbue(std::locale::classic());
    ss << "# Korbelo OBJ Export\n";
    ss << std::fixed << std::setprecision(6);

    const float globalScale = sanitizeFloat(opts.scale, 1.0f);
    const Mat4 scaleMat = mb::scale(Vec3{globalScale, globalScale, globalScale});

    size_t globalVertexOffset = 1; // OBJ is 1-based

    for (const SceneObject& obj : scene.getObjects()) {
        if (!shouldIncludeObject(obj, opts)) {
            continue;
        }

        const EditableMesh workingMesh = obj.buildEvaluatedMesh(opts.applyMirror, true);

        if (workingMesh.vertices.empty() || workingMesh.faces.empty()) {
            continue;
        }

        const Mat4 model = scaleMat * obj.transform.toMatrix();
        const Mat4 nMat = normalMatrix(model);

        std::vector<Vec3> smoothNormals;
        if (obj.smoothShading) {
            smoothNormals = workingMesh.computeVertexNormals();
        }

        std::ostringstream vLines;
        std::ostringstream vnLines;
        std::ostringstream fLines;
        vLines.imbue(std::locale::classic());
        vnLines.imbue(std::locale::classic());
        fLines.imbue(std::locale::classic());
        vLines << std::fixed << std::setprecision(6);
        vnLines << std::fixed << std::setprecision(6);

        size_t localCount = 0;
        const size_t vertTotal = workingMesh.vertices.size();

        for (size_t fi = 0; fi < workingMesh.faces.size(); ++fi) {
            const Face& face = workingMesh.faces[fi];
            const auto tris = workingMesh.triangulateFace(fi);
            if (tris.empty()) {
                continue;
            }

            const ColorRGBA col = ColorRGBA::fromU32(face.colorRGBA);
            const float cr = std::clamp(sanitizeFloat(col.r, 0.8f), 0.0f, 1.0f);
            const float cg = std::clamp(sanitizeFloat(col.g, 0.8f), 0.0f, 1.0f);
            const float cb = std::clamp(sanitizeFloat(col.b, 0.8f), 0.0f, 1.0f);

            Vec3 flatWorldNormal{0.0f, 1.0f, 0.0f};
            if (!obj.smoothShading) {
                const Vec3 fn = workingMesh.computeFaceNormal(fi);
                flatWorldNormal = sanitizeNormal(transformDir(nMat, fn));
            }

            for (const auto& triIdx : tris) {
                if (triIdx[0] >= vertTotal || triIdx[1] >= vertTotal || triIdx[2] >= vertTotal) {
                    continue;
                }

                size_t objIdx[3];
                for (int k = 0; k < 3; ++k) {
                    const uint32_t vi = triIdx[k];
                    const Vec3 p = sanitizePos(transformPoint(model, workingMesh.vertices[vi]));
                    Vec3 n = flatWorldNormal;
                    if (obj.smoothShading && vi < smoothNormals.size()) {
                        n = sanitizeNormal(transformDir(nMat, smoothNormals[vi]));
                    }

                    vLines << "v " << p.x << ' ' << p.y << ' ' << p.z
                           << ' ' << cr << ' ' << cg << ' ' << cb << '\n';
                    vnLines << "vn " << n.x << ' ' << n.y << ' ' << n.z << '\n';
                    objIdx[k] = globalVertexOffset + localCount;
                    ++localCount;
                }

                fLines << "f " << objIdx[0] << "//" << objIdx[0]
                       << ' ' << objIdx[1] << "//" << objIdx[1]
                       << ' ' << objIdx[2] << "//" << objIdx[2] << '\n';
            }
        }

        if (localCount > 0) {
            ss << "o " << sanitizeObjName(obj.name, obj.id) << '\n';
            ss << vLines.str() << vnLines.str() << fLines.str();
            globalVertexOffset += localCount;
        }
    }

    return ss.str();
}

std::vector<uint8_t> Exporter::exportGLB(const Scene& scene, const ExportOptions& opts) {
    const float globalScale = sanitizeFloat(opts.scale, 1.0f);
    const Mat4 scaleMat = mb::scale(Vec3{globalScale, globalScale, globalScale});
    const bool useAtlas = opts.useTextureAtlas;

    // Collect evaluated meshes once so atlas colors & geometry match exactly
    struct PreparedObject {
        const SceneObject* obj = nullptr;
        EditableMesh mesh;
    };
    std::vector<PreparedObject> prepared;
    std::vector<uint32_t> paletteColors;
    std::unordered_map<uint32_t, uint32_t> colorToIndex;

    for (const SceneObject& obj : scene.getObjects()) {
        if (!shouldIncludeObject(obj, opts)) {
            continue;
        }
        EditableMesh workingMesh = obj.buildEvaluatedMesh(opts.applyMirror, true);
        if (workingMesh.vertices.empty() || workingMesh.faces.empty()) {
            continue;
        }
        if (useAtlas) {
            for (const Face& f : workingMesh.faces) {
                if (colorToIndex.find(f.colorRGBA) == colorToIndex.end()) {
                    colorToIndex[f.colorRGBA] = static_cast<uint32_t>(paletteColors.size());
                    paletteColors.push_back(f.colorRGBA);
                }
            }
        }
        prepared.push_back({&obj, std::move(workingMesh)});
    }

    // Build padded PNG color palette atlas when Texture Atlas mode is selected
    std::vector<uint8_t> atlasPng;
    std::vector<Vec2> paletteUvs;
    if (useAtlas && !prepared.empty()) {
        if (paletteColors.empty()) {
            paletteColors.push_back(kDefaultClayColorRGBA);
            colorToIndex[kDefaultClayColorRGBA] = 0u;
        }
        const uint32_t count = static_cast<uint32_t>(paletteColors.size());
        const uint32_t cols = std::max<uint32_t>(1u, static_cast<uint32_t>(std::ceil(std::sqrt(static_cast<double>(count)))));
        const uint32_t rows = (count + cols - 1u) / cols;
        constexpr uint32_t kInnerSize = 8u; // 8x8 color center
        constexpr uint32_t kPad = 4u;       // 4px bleed padding on all 4 sides
        constexpr uint32_t kCellSize = kInnerSize + kPad * 2u; // 16x16 per cell
        const uint32_t atlasW = cols * kCellSize;
        const uint32_t atlasH = rows * kCellSize;

        std::vector<uint8_t> rgba(static_cast<size_t>(atlasW) * atlasH * 4u, 255u);
        paletteUvs.resize(count);

        for (uint32_t idx = 0; idx < cols * rows; ++idx) {
            const uint32_t cx = idx % cols;
            const uint32_t cy = idx / cols;
            const uint32_t cVal = (idx < count) ? paletteColors[idx] : paletteColors.back();
            const uint8_t cr = static_cast<uint8_t>((cVal >> 24) & 0xFFu);
            const uint8_t cg = static_cast<uint8_t>((cVal >> 16) & 0xFFu);
            const uint8_t cb = static_cast<uint8_t>((cVal >> 8) & 0xFFu);
            const uint8_t ca = static_cast<uint8_t>(cVal & 0xFFu);

            const uint32_t x0 = cx * kCellSize;
            const uint32_t y0 = cy * kCellSize;
            for (uint32_t dy = 0; dy < kCellSize; ++dy) {
                for (uint32_t dx = 0; dx < kCellSize; ++dx) {
                    const size_t pOff = (static_cast<size_t>(y0 + dy) * atlasW + (x0 + dx)) * 4u;
                    rgba[pOff + 0] = cr;
                    rgba[pOff + 1] = cg;
                    rgba[pOff + 2] = cb;
                    rgba[pOff + 3] = ca;
                }
            }

            if (idx < count) {
                const float u = (static_cast<float>(x0) + static_cast<float>(kCellSize) * 0.5f) / static_cast<float>(atlasW);
                const float v = (static_cast<float>(y0) + static_cast<float>(kCellSize) * 0.5f) / static_cast<float>(atlasH);
                paletteUvs[idx] = {u, v};
            }
        }
        atlasPng = encodePngRGBA(atlasW, atlasH, rgba);
    }

    std::vector<uint8_t> binData;
    std::vector<GlbBufferView> bufferViews;
    std::vector<GlbAccessor> accessors;
    std::vector<GlbMeshDesc> meshes;

    for (const PreparedObject& prep : prepared) {
        const SceneObject& obj = *prep.obj;
        const EditableMesh& workingMesh = prep.mesh;

        const Mat4 model = scaleMat * obj.transform.toMatrix();
        const Mat4 nMat = normalMatrix(model);

        std::vector<Vec3> smoothNormals;
        if (obj.smoothShading) {
            smoothNormals = workingMesh.computeVertexNormals();
        }

        std::vector<Vec3> positions;
        std::vector<Vec3> normals;
        std::vector<Vec2> uvs;
        std::vector<Vec4> colors;
        std::vector<uint32_t> indices;

        Vec3 minPos{ std::numeric_limits<float>::max(),  std::numeric_limits<float>::max(),  std::numeric_limits<float>::max()};
        Vec3 maxPos{-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()};

        const size_t vertTotal = workingMesh.vertices.size();

        for (size_t fi = 0; fi < workingMesh.faces.size(); ++fi) {
            const Face& face = workingMesh.faces[fi];
            const auto tris = workingMesh.triangulateFace(fi);
            if (tris.empty()) {
                continue;
            }

            Vec2 faceUv{0.5f, 0.5f};
            Vec4 vc{0.8f, 0.8f, 0.8f, 1.0f};
            if (useAtlas) {
                auto it = colorToIndex.find(face.colorRGBA);
                if (it != colorToIndex.end() && it->second < paletteUvs.size()) {
                    faceUv = paletteUvs[it->second];
                }
            } else {
                const ColorRGBA col = ColorRGBA::fromU32(face.colorRGBA);
                vc = {
                    std::clamp(sanitizeFloat(col.r, 0.8f), 0.0f, 1.0f),
                    std::clamp(sanitizeFloat(col.g, 0.8f), 0.0f, 1.0f),
                    std::clamp(sanitizeFloat(col.b, 0.8f), 0.0f, 1.0f),
                    std::clamp(sanitizeFloat(col.a, 1.0f), 0.0f, 1.0f)
                };
            }

            Vec3 flatWorldNormal{0.0f, 1.0f, 0.0f};
            if (!obj.smoothShading) {
                const Vec3 fn = workingMesh.computeFaceNormal(fi);
                flatWorldNormal = sanitizeNormal(transformDir(nMat, fn));
            }

            // Expand every triangle corner independently so shared positions with different colors/UVs stay split
            for (const auto& triIdx : tris) {
                if (triIdx[0] >= vertTotal || triIdx[1] >= vertTotal || triIdx[2] >= vertTotal) {
                    continue;
                }

                for (int k = 0; k < 3; ++k) {
                    const uint32_t vi = triIdx[k];
                    const Vec3 p = sanitizePos(transformPoint(model, workingMesh.vertices[vi]));
                    Vec3 n = flatWorldNormal;
                    if (obj.smoothShading && vi < smoothNormals.size()) {
                        n = sanitizeNormal(transformDir(nMat, smoothNormals[vi]));
                    }

                    minPos = minVec(minPos, p);
                    maxPos = maxVec(maxPos, p);

                    const uint32_t outIndex = static_cast<uint32_t>(positions.size());
                    positions.push_back(p);
                    normals.push_back(n);
                    if (useAtlas) {
                        uvs.push_back(faceUv);
                    } else {
                        colors.push_back(vc);
                    }
                    indices.push_back(outIndex);
                }
            }
        }

        if (positions.empty() || indices.empty()) {
            continue;
        }

        // POSITION bufferView + accessor
        padTo4Bytes(binData, 0x00);
        const size_t posOffset = binData.size();
        for (const Vec3& p : positions) {
            appendF32LE(binData, p.x);
            appendF32LE(binData, p.y);
            appendF32LE(binData, p.z);
        }
        const size_t posLen = binData.size() - posOffset;
        const size_t posBv = bufferViews.size();
        bufferViews.push_back({posOffset, posLen, 34962u});
        const size_t posAcc = accessors.size();
        accessors.push_back({posBv, 5126u, positions.size(), "VEC3", true, minPos, maxPos});

        // NORMAL bufferView + accessor
        padTo4Bytes(binData, 0x00);
        const size_t normOffset = binData.size();
        for (const Vec3& n : normals) {
            appendF32LE(binData, n.x);
            appendF32LE(binData, n.y);
            appendF32LE(binData, n.z);
        }
        const size_t normLen = binData.size() - normOffset;
        const size_t normBv = bufferViews.size();
        bufferViews.push_back({normOffset, normLen, 34962u});
        const size_t normAcc = accessors.size();
        accessors.push_back({normBv, 5126u, normals.size(), "VEC3", false, {}, {}});

        // TEXCOORD_0 (atlas mode) or COLOR_0 (vertex color mode) bufferView + accessor
        padTo4Bytes(binData, 0x00);
        size_t attrAcc = 0;
        if (useAtlas) {
            const size_t uvOffset = binData.size();
            for (const Vec2& uv : uvs) {
                appendF32LE(binData, uv.x);
                appendF32LE(binData, uv.y);
            }
            const size_t uvLen = binData.size() - uvOffset;
            const size_t uvBv = bufferViews.size();
            bufferViews.push_back({uvOffset, uvLen, 34962u});
            attrAcc = accessors.size();
            accessors.push_back({uvBv, 5126u, uvs.size(), "VEC2", false, {}, {}});
        } else {
            const size_t colOffset = binData.size();
            for (const Vec4& c : colors) {
                appendF32LE(binData, c.x);
                appendF32LE(binData, c.y);
                appendF32LE(binData, c.z);
                appendF32LE(binData, c.w);
            }
            const size_t colLen = binData.size() - colOffset;
            const size_t colBv = bufferViews.size();
            bufferViews.push_back({colOffset, colLen, 34962u});
            attrAcc = accessors.size();
            accessors.push_back({colBv, 5126u, colors.size(), "VEC4", false, {}, {}});
        }

        // INDICES bufferView + accessor
        padTo4Bytes(binData, 0x00);
        const size_t idxOffset = binData.size();
        for (uint32_t idx : indices) {
            appendU32LE(binData, idx);
        }
        const size_t idxLen = binData.size() - idxOffset;
        const size_t idxBv = bufferViews.size();
        bufferViews.push_back({idxOffset, idxLen, 34963u});
        const size_t idxAcc = accessors.size();
        accessors.push_back({idxBv, 5125u, indices.size(), "SCALAR", false, {}, {}});

        std::string meshName = obj.name.empty() ? ("Object_" + std::to_string(obj.id)) : obj.name;
        meshes.push_back({std::move(meshName), posAcc, normAcc, attrAcc, idxAcc});
    }

    // Embed PNG palette atlas into the BIN chunk
    size_t pngBv = 0;
    const bool hasEmbeddedPng = useAtlas && !meshes.empty() && !atlasPng.empty();
    if (hasEmbeddedPng) {
        padTo4Bytes(binData, 0x00);
        const size_t pngOffset = binData.size();
        binData.insert(binData.end(), atlasPng.begin(), atlasPng.end());
        pngBv = bufferViews.size();
        bufferViews.push_back({pngOffset, atlasPng.size(), 0u});
    }

    padTo4Bytes(binData, 0x00);

    std::ostringstream json;
    json.imbue(std::locale::classic());
    json << std::setprecision(7);

    json << "{\"asset\":{\"version\":\"2.0\",\"generator\":\"Korbelo\"}";
    json << ",\"scene\":0";

    if (meshes.empty()) {
        json << ",\"scenes\":[{\"nodes\":[]}],\"nodes\":[],\"meshes\":[]}";
    } else {
        // scenes
        json << ",\"scenes\":[{\"nodes\":[";
        for (size_t i = 0; i < meshes.size(); ++i) {
            if (i > 0) json << ',';
            json << i;
        }
        json << "]}]";

        // nodes
        json << ",\"nodes\":[";
        for (size_t i = 0; i < meshes.size(); ++i) {
            if (i > 0) json << ',';
            json << "{\"name\":\"" << escapeJsonString(meshes[i].name) << "\",\"mesh\":" << i << '}';
        }
        json << ']';

        // meshes
        json << ",\"meshes\":[";
        for (size_t i = 0; i < meshes.size(); ++i) {
            if (i > 0) json << ',';
            const GlbMeshDesc& m = meshes[i];
            json << "{\"name\":\"" << escapeJsonString(m.name)
                 << "\",\"primitives\":[{\"attributes\":{"
                 << "\"POSITION\":" << m.posAccessor
                 << ",\"NORMAL\":" << m.normAccessor;
            if (hasEmbeddedPng) {
                json << ",\"TEXCOORD_0\":" << m.attrAccessor;
            } else {
                json << ",\"COLOR_0\":" << m.attrAccessor;
            }
            json << "},\"indices\":" << m.idxAccessor
                 << ",\"material\":0,\"mode\":4}]}";
        }
        json << ']';

        if (hasEmbeddedPng) {
            // samplers (NEAREST + CLAMP_TO_EDGE so palette cells stay razor sharp)
            json << ",\"samplers\":[{\"magFilter\":9728,\"minFilter\":9984,\"wrapS\":33071,\"wrapT\":33071}]";
            // images (embedded PNG)
            json << ",\"images\":[{\"bufferView\":" << pngBv
                 << ",\"mimeType\":\"image/png\",\"name\":\"KorbeloPalette\"}]";
            // textures
            json << ",\"textures\":[{\"sampler\":0,\"source\":0}]";
            // materials (baseColorTexture bound directly)
            json << ",\"materials\":[{\"name\":\"KorbeloPaletteMaterial\","
                 << "\"pbrMetallicRoughness\":{"
                 << "\"baseColorTexture\":{\"index\":0},"
                 << "\"metallicFactor\":0.0,"
                 << "\"roughnessFactor\":0.85"
                 << "},\"doubleSided\":false}]";
        } else {
            // materials (vertex color fallback)
            json << ",\"materials\":[{\"name\":\"KorbeloVertexColor\","
                 << "\"pbrMetallicRoughness\":{"
                 << "\"baseColorFactor\":[1,1,1,1],"
                 << "\"metallicFactor\":0.0,"
                 << "\"roughnessFactor\":0.85"
                 << "},\"doubleSided\":false}]";
        }

        // buffers
        json << ",\"buffers\":[{\"byteLength\":" << binData.size() << "}]";

        // bufferViews
        json << ",\"bufferViews\":[";
        for (size_t i = 0; i < bufferViews.size(); ++i) {
            if (i > 0) json << ',';
            const GlbBufferView& bv = bufferViews[i];
            json << "{\"buffer\":0,\"byteOffset\":" << bv.offset
                 << ",\"byteLength\":" << bv.length;
            if (bv.target != 0u) {
                json << ",\"target\":" << bv.target;
            }
            json << '}';
        }
        json << ']';

        // accessors
        json << ",\"accessors\":[";
        for (size_t i = 0; i < accessors.size(); ++i) {
            if (i > 0) json << ',';
            const GlbAccessor& a = accessors[i];
            json << "{\"bufferView\":" << a.bufferView
                 << ",\"componentType\":" << a.componentType
                 << ",\"count\":" << a.count
                 << ",\"type\":\"" << a.type << '"';
            if (a.hasMinMax) {
                json << ",\"min\":[" << a.minVal.x << ',' << a.minVal.y << ',' << a.minVal.z << ']'
                     << ",\"max\":[" << a.maxVal.x << ',' << a.maxVal.y << ',' << a.maxVal.z << ']';
            }
            json << '}';
        }
        json << ']';

        json << '}';
    }

    std::string jsonStr = json.str();
    while ((jsonStr.size() % 4) != 0) {
        jsonStr.push_back(' ');
    }

    const bool hasBin = !binData.empty();
    const uint32_t jsonChunkLen = static_cast<uint32_t>(jsonStr.size());
    const uint32_t binChunkLen = static_cast<uint32_t>(binData.size());
    const uint32_t totalLen = 12u + 8u + jsonChunkLen + (hasBin ? (8u + binChunkLen) : 0u);

    std::vector<uint8_t> glb;
    glb.reserve(totalLen);

    // 12-byte GLB header
    appendU32LE(glb, 0x46546C67u); // "glTF"
    appendU32LE(glb, 2u);          // version 2
    appendU32LE(glb, totalLen);    // total length

    // Chunk 0: JSON
    appendU32LE(glb, jsonChunkLen);
    appendU32LE(glb, 0x4E4F534Au); // "JSON"
    glb.insert(glb.end(),
               reinterpret_cast<const uint8_t*>(jsonStr.data()),
               reinterpret_cast<const uint8_t*>(jsonStr.data()) + jsonStr.size());

    // Chunk 1: BIN\0
    if (hasBin) {
        appendU32LE(glb, binChunkLen);
        appendU32LE(glb, 0x004E4942u); // "BIN\0"
        glb.insert(glb.end(), binData.begin(), binData.end());
    }

    return glb;
}

} // namespace mb
