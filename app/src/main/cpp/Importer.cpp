#include "Importer.h"

#include "Types.h"
#include "VecMath.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace mb {

namespace {

inline uint32_t readU32LE(const uint8_t* p) {
    return static_cast<uint32_t>(p[0])
         | (static_cast<uint32_t>(p[1]) << 8)
         | (static_cast<uint32_t>(p[2]) << 16)
         | (static_cast<uint32_t>(p[3]) << 24);
}

inline uint16_t readU16LE(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline float readF32LE(const uint8_t* p) {
    uint32_t bits = readU32LE(p);
    float f = 0.0f;
    std::memcpy(&f, &bits, sizeof(f));
    return f;
}

inline bool isFiniteVec3(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

inline uint32_t packRGBA(float r, float g, float b, float a = 1.0f) {
    const auto toByte = [](float x) -> uint32_t {
        if (!std::isfinite(x)) return 255u;
        return static_cast<uint32_t>(std::lround(std::clamp(x, 0.0f, 1.0f) * 255.0f));
    };
    return (toByte(r) << 24) | (toByte(g) << 16) | (toByte(b) << 8) | toByte(a);
}

std::string baseNameNoExt(const std::string& path) {
    if (path.empty()) return "Imported";
    size_t slash = path.find_last_of("/\\");
    std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1);
    size_t dot = name.find_last_of('.');
    if (dot != std::string::npos && dot > 0) name = name.substr(0, dot);
    return name.empty() ? "Imported" : name;
}

void normalizeImportedObjects(std::vector<ImportedObject>& objs) {
    AABB combined;
    for (const auto& obj : objs) {
        const AABB b = obj.mesh.computeAABB();
        if (!b.isValid()) continue;
        combined.expand(b.min);
        combined.expand(b.max);
    }
    if (!combined.isValid()) return;

    const Vec3 size = combined.max - combined.min;
    const float maxExt = std::max({size.x, size.y, size.z});
    float s = 1.0f;
    if (maxExt > 1e-5f && (maxExt < 0.25f || maxExt > 6.0f)) {
        s = 2.0f / maxExt;
    }

    const Vec3 center{(combined.min.x + combined.max.x) * 0.5f,
                      combined.min.y,
                      (combined.min.z + combined.max.z) * 0.5f};

    for (auto& obj : objs) {
        for (Vec3& v : obj.mesh.vertices) {
            v = (v - center) * s;
        }
        obj.mesh.weldCoincidentVertices(1e-5f);
        obj.mesh.compactUnusedVertices();
        obj.mesh.trisToQuads(30.0f, SelectionMode::OBJECT);
        obj.mesh.ensureSelectionArrays();
        obj.mesh.markDirty();
    }
}

// ---------- Minimal Bounded JSON Parser for glTF 2.0 ----------
struct JsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolVal = false;
    double numVal = 0.0;
    std::string strVal;
    std::vector<JsonValue> arrVal;
    std::map<std::string, JsonValue> objVal;

    bool isObject() const { return type == Type::Object; }
    bool isArray() const { return type == Type::Array; }
    bool isString() const { return type == Type::String; }
    bool isNumber() const { return type == Type::Number; }

    const JsonValue* get(const std::string& key) const {
        if (type != Type::Object) return nullptr;
        auto it = objVal.find(key);
        return (it != objVal.end()) ? &it->second : nullptr;
    }
    double getNumber(const std::string& key, double def = 0.0) const {
        const JsonValue* v = get(key);
        return (v && v->isNumber()) ? v->numVal : def;
    }
    int getInt(const std::string& key, int def = 0) const {
        const JsonValue* v = get(key);
        return (v && v->isNumber()) ? static_cast<int>(std::llround(v->numVal)) : def;
    }
    std::string getString(const std::string& key, const std::string& def = "") const {
        const JsonValue* v = get(key);
        return (v && v->isString()) ? v->strVal : def;
    }
};

class JsonParser {
public:
    JsonParser(const char* data, size_t len) : s_(data), len_(len) {}

    bool parse(JsonValue& out) {
        skipWs();
        if (!parseValue(out, 0)) return false;
        skipWs();
        return true;
    }

private:
    const char* s_;
    size_t len_;
    size_t pos_ = 0;

    void skipWs() {
        while (pos_ < len_ && std::isspace(static_cast<unsigned char>(s_[pos_]))) {
            ++pos_;
        }
    }

    bool parseValue(JsonValue& out, int depth) {
        if (depth > 64) return false;
        skipWs();
        if (pos_ >= len_) return false;
        const char c = s_[pos_];
        if (c == '{') return parseObject(out, depth + 1);
        if (c == '[') return parseArray(out, depth + 1);
        if (c == '"') {
            out.type = JsonValue::Type::String;
            return parseString(out.strVal);
        }
        if (c == 't' && pos_ + 4 <= len_ && std::memcmp(s_ + pos_, "true", 4) == 0) {
            pos_ += 4; out.type = JsonValue::Type::Bool; out.boolVal = true; return true;
        }
        if (c == 'f' && pos_ + 5 <= len_ && std::memcmp(s_ + pos_, "false", 5) == 0) {
            pos_ += 5; out.type = JsonValue::Type::Bool; out.boolVal = false; return true;
        }
        if (c == 'n' && pos_ + 4 <= len_ && std::memcmp(s_ + pos_, "null", 4) == 0) {
            pos_ += 4; out.type = JsonValue::Type::Null; return true;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return parseNumber(out);
        }
        return false;
    }

    bool parseString(std::string& out) {
        if (pos_ >= len_ || s_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < len_) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= len_) return false;
                char esc = s_[pos_++];
                switch (esc) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u':
                        if (pos_ + 4 > len_) return false;
                        pos_ += 4;
                        out.push_back('?');
                        break;
                    default:
                        return false;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parseNumber(JsonValue& out) {
        const char* start = s_ + pos_;
        char* endPtr = nullptr;
        double v = std::strtod(start, &endPtr);
        if (endPtr == start || !std::isfinite(v)) return false;
        pos_ = static_cast<size_t>(endPtr - s_);
        out.type = JsonValue::Type::Number;
        out.numVal = v;
        return true;
    }

    bool parseArray(JsonValue& out, int depth) {
        ++pos_; // skip '['
        out.type = JsonValue::Type::Array;
        skipWs();
        if (pos_ < len_ && s_[pos_] == ']') { ++pos_; return true; }
        while (pos_ < len_) {
            JsonValue elem;
            if (!parseValue(elem, depth)) return false;
            out.arrVal.push_back(std::move(elem));
            skipWs();
            if (pos_ < len_ && s_[pos_] == ',') { ++pos_; continue; }
            if (pos_ < len_ && s_[pos_] == ']') { ++pos_; return true; }
            return false;
        }
        return false;
    }

    bool parseObject(JsonValue& out, int depth) {
        ++pos_; // skip '{'
        out.type = JsonValue::Type::Object;
        skipWs();
        if (pos_ < len_ && s_[pos_] == '}') { ++pos_; return true; }
        while (pos_ < len_) {
            skipWs();
            std::string key;
            if (!parseString(key)) return false;
            skipWs();
            if (pos_ >= len_ || s_[pos_] != ':') return false;
            ++pos_;
            JsonValue val;
            if (!parseValue(val, depth)) return false;
            out.objVal[std::move(key)] = std::move(val);
            skipWs();
            if (pos_ < len_ && s_[pos_] == ',') { ++pos_; continue; }
            if (pos_ < len_ && s_[pos_] == '}') { ++pos_; return true; }
            return false;
        }
        return false;
    }
};

// ---------- Base64 Decoder for embedded glTF data URIs ----------
bool decodeBase64(const std::string& input, std::vector<uint8_t>& out) {
    static int8_t table[256];
    static bool init = false;
    if (!init) {
        std::fill(std::begin(table), std::end(table), static_cast<int8_t>(-1));
        for (int i = 0; i < 26; ++i) table[static_cast<unsigned char>('A' + i)] = static_cast<int8_t>(i);
        for (int i = 0; i < 26; ++i) table[static_cast<unsigned char>('a' + i)] = static_cast<int8_t>(26 + i);
        for (int i = 0; i < 10; ++i) table[static_cast<unsigned char>('0' + i)] = static_cast<int8_t>(52 + i);
        table[static_cast<unsigned char>('+')] = 62;
        table[static_cast<unsigned char>('/')] = 63;
        init = true;
    }
    out.clear();
    out.reserve((input.size() * 3u) / 4u);
    uint32_t val = 0;
    int bits = -8;
    for (unsigned char c : input) {
        if (c == '=' || std::isspace(c)) continue;
        int8_t d = table[c];
        if (d < 0) continue;
        val = (val << 6) | static_cast<uint32_t>(d);
        bits += 6;
        if (bits >= 0) {
            out.push_back(static_cast<uint8_t>((val >> bits) & 0xFFu));
            bits -= 8;
        }
        if (out.size() > Importer::kMaxFileBytes) return false;
    }
    return true;
}

// ---------- Quaternion -> Rotation Matrix (glTF [x,y,z,w]) ----------
Mat4 quatToMat4(float x, float y, float z, float w) {
    const float lenSq = x * x + y * y + z * z + w * w;
    if (lenSq <= kEps * kEps) return Mat4::identity();
    const float inv = 1.0f / std::sqrt(lenSq);
    x *= inv; y *= inv; z *= inv; w *= inv;
    Mat4 r = Mat4::identity();
    r.m[0] = 1.0f - 2.0f * (y * y + z * z);
    r.m[1] = 2.0f * (x * y + z * w);
    r.m[2] = 2.0f * (x * z - y * w);
    r.m[4] = 2.0f * (x * y - z * w);
    r.m[5] = 1.0f - 2.0f * (x * x + z * z);
    r.m[6] = 2.0f * (y * z + x * w);
    r.m[8] = 2.0f * (x * z + y * w);
    r.m[9] = 2.0f * (y * z - x * w);
    r.m[10] = 1.0f - 2.0f * (x * x + y * y);
    return r;
}

// ---------- OBJ Importer ----------
ImportResult parseOBJ(const uint8_t* data, size_t size, const std::string& filenameHint) {
    ImportResult res;
    std::string text(reinterpret_cast<const char*>(data), size);
    std::istringstream iss(text);
    iss.imbue(std::locale::classic());

    std::vector<Vec3> positions;
    std::vector<Vec3> normals;
    std::vector<Vec2> texcoords;
    std::vector<uint32_t> vertColors;
    std::vector<bool> vertHasColor;

    std::string currentName = baseNameNoExt(filenameHint);
    EditableMesh currentMesh;
    std::unordered_map<int, uint32_t> localVertMap;
    size_t totalVerts = 0;
    size_t totalFaces = 0;

    auto flushCurrent = [&]() {
        if (!currentMesh.faces.empty() && !currentMesh.vertices.empty()) {
            currentMesh.ensureSelectionArrays();
            currentMesh.markDirty();
            res.objects.push_back({currentName, std::move(currentMesh)});
            currentMesh = EditableMesh{};
            localVertMap.clear();
        }
    };

    auto resolveIndex = [](const std::string& idxStr, int totalCount) -> int {
        if (idxStr.empty() || totalCount <= 0) return -1;
        char* endPtr = nullptr;
        long v = std::strtol(idxStr.c_str(), &endPtr, 10);
        if (endPtr == idxStr.c_str() || v == 0) return -1;
        long resolved = (v > 0) ? (v - 1) : (static_cast<long>(totalCount) + v);
        if (resolved < 0 || resolved >= totalCount) return -1;
        return static_cast<int>(resolved);
    };

    struct FaceCorner {
        int vi = -1;
        int ti = -1;
        int ni = -1;
    };

    auto parseFaceTriple = [&](const std::string& tok) -> FaceCorner {
        FaceCorner fc;
        size_t s1 = tok.find('/');
        if (s1 == std::string::npos) {
            fc.vi = resolveIndex(tok, static_cast<int>(positions.size()));
            return fc;
        }
        fc.vi = resolveIndex(tok.substr(0, s1), static_cast<int>(positions.size()));
        size_t s2 = tok.find('/', s1 + 1);
        if (s2 == std::string::npos) {
            fc.ti = resolveIndex(tok.substr(s1 + 1), static_cast<int>(texcoords.size()));
            return fc;
        }
        fc.ti = resolveIndex(tok.substr(s1 + 1, s2 - s1 - 1), static_cast<int>(texcoords.size()));
        fc.ni = resolveIndex(tok.substr(s2 + 1), static_cast<int>(normals.size()));
        return fc;
    };

    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos || line[first] == '#') continue;

        std::istringstream ls(line.substr(first));
        ls.imbue(std::locale::classic());
        std::string tag;
        ls >> tag;

        if (tag == "o" || tag == "g") {
            std::string name;
            std::getline(ls, name);
            size_t nf = name.find_first_not_of(" \t");
            if (nf != std::string::npos) {
                name = name.substr(nf);
                if (!currentMesh.faces.empty()) {
                    flushCurrent();
                }
                currentName = name;
            }
        } else if (tag == "v") {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            if (!(ls >> x >> y >> z)) continue;
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) continue;
            if (positions.size() >= Importer::kMaxVertices) {
                res.error = ImportError::TOO_HIGH_POLY;
                return res;
            }
            float r = 0.0f, g = 0.0f, b = 0.0f;
            bool hasCol = static_cast<bool>(ls >> r >> g >> b) &&
                          std::isfinite(r) && std::isfinite(g) && std::isfinite(b);
            if (hasCol && (r > 1.0f || g > 1.0f || b > 1.0f)) {
                r /= 255.0f; g /= 255.0f; b /= 255.0f;
            }
            positions.push_back({x, y, z});
            vertHasColor.push_back(hasCol);
            vertColors.push_back(hasCol ? packRGBA(r, g, b, 1.0f) : kDefaultClayColorRGBA);
        } else if (tag == "vn") {
            float nx = 0.0f, ny = 0.0f, nz = 0.0f;
            if (!(ls >> nx >> ny >> nz)) continue;
            if (!std::isfinite(nx) || !std::isfinite(ny) || !std::isfinite(nz)) continue;
            normals.push_back(normalize({nx, ny, nz}));
        } else if (tag == "vt") {
            float u = 0.0f, v = 0.0f;
            if (!(ls >> u >> v)) continue;
            if (!std::isfinite(u) || !std::isfinite(v)) continue;
            texcoords.push_back({u, v});
        } else if (tag == "f") {
            std::vector<FaceCorner> fCorners;
            std::string tok;
            while (ls >> tok) {
                FaceCorner fc = parseFaceTriple(tok);
                if (fc.vi >= 0) fCorners.push_back(fc);
            }
            if (fCorners.size() < 3) continue;
            if (++totalFaces > Importer::kMaxFaces) {
                res.error = ImportError::TOO_HIGH_POLY;
                return res;
            }

            Face f;
            f.indices.reserve(fCorners.size());
            float sr = 0.0f, sg = 0.0f, sb = 0.0f;
            int colCount = 0;
            Vec3 avgVn{0.0f, 0.0f, 0.0f};
            int vnCount = 0;

            for (const FaceCorner& fc : fCorners) {
                const int pi = fc.vi;
                auto it = localVertMap.find(pi);
                uint32_t localVi = 0;
                if (it != localVertMap.end()) {
                    localVi = it->second;
                } else {
                    if (++totalVerts > Importer::kMaxVertices) {
                        res.error = ImportError::TOO_HIGH_POLY;
                        return res;
                    }
                    localVi = static_cast<uint32_t>(currentMesh.vertices.size());
                    currentMesh.vertices.push_back(positions[pi]);
                    localVertMap[pi] = localVi;
                }
                if (f.indices.empty() || f.indices.back() != localVi) {
                    f.indices.push_back(localVi);
                }
                if (vertHasColor[pi]) {
                    const ColorRGBA c = ColorRGBA::fromU32(vertColors[pi]);
                    sr += c.r; sg += c.g; sb += c.b;
                    ++colCount;
                }
                if (fc.ni >= 0 && static_cast<size_t>(fc.ni) < normals.size()) {
                    avgVn += normals[fc.ni];
                    ++vnCount;
                }
            }
            if (f.indices.size() >= 3 && f.indices.front() == f.indices.back()) {
                f.indices.pop_back();
            }
            if (f.indices.size() < 3) continue;

            // Align winding with imported vertex normals when provided
            if (vnCount > 0 && lengthSq(avgVn) > 1e-6f) {
                Vec3 geomN{0.0f, 0.0f, 0.0f};
                const size_t cnt = f.indices.size();
                for (size_t i = 0; i < cnt; ++i) {
                    const Vec3& a = currentMesh.vertices[f.indices[i]];
                    const Vec3& b = currentMesh.vertices[f.indices[(i + 1) % cnt]];
                    geomN.x += (a.y - b.y) * (a.z + b.z);
                    geomN.y += (a.z - b.z) * (a.x + b.x);
                    geomN.z += (a.x - b.x) * (a.y + b.y);
                }
                if (lengthSq(geomN) > 1e-6f) {
                    if (dot(normalize(geomN), normalize(avgVn)) < -0.25f) {
                        std::reverse(f.indices.begin(), f.indices.end());
                    }
                }
            }

            f.colorRGBA = (colCount > 0)
                ? packRGBA(sr / colCount, sg / colCount, sb / colCount, 1.0f)
                : kDefaultClayColorRGBA;
            f.selected = false;
            currentMesh.faces.push_back(std::move(f));
        }
        // mtllib, usemtl, s are cleanly skipped
    }

    flushCurrent();
    if (res.objects.empty()) {
        res.error = ImportError::EMPTY_GEOMETRY;
        return res;
    }
    normalizeImportedObjects(res.objects);
    res.error = ImportError::OK;
    return res;
}

// ---------- glTF 2.0 / GLB Importer ----------
size_t componentSizeBytes(int compType) {
    switch (compType) {
        case 5120: // BYTE
        case 5121: return 1; // UNSIGNED_BYTE
        case 5122: // SHORT
        case 5123: return 2; // UNSIGNED_SHORT
        case 5125: // UNSIGNED_INT
        case 5126: return 4; // FLOAT
        default:   return 0;
    }
}

size_t accessorComponentCount(const std::string& type) {
    if (type == "SCALAR") return 1;
    if (type == "VEC2")   return 2;
    if (type == "VEC3")   return 3;
    if (type == "VEC4")   return 4;
    return 0;
}

ImportResult parseGltfScene(
    const JsonValue& root,
    const std::vector<std::vector<uint8_t>>& buffers,
    const std::string& filenameHint,
    const uint8_t* baseColorRgba = nullptr,
    int baseColorW = 0,
    int baseColorH = 0
) {
    const bool hasBaseTex = (baseColorRgba != nullptr && baseColorW > 0 && baseColorH > 0);
    ImportResult res;
    const JsonValue* accessors = root.get("accessors");
    const JsonValue* bufferViews = root.get("bufferViews");
    const JsonValue* meshes = root.get("meshes");
    const JsonValue* materials = root.get("materials");
    if (!accessors || !accessors->isArray() ||
        !bufferViews || !bufferViews->isArray() ||
        !meshes || !meshes->isArray()) {
        res.error = ImportError::INVALID_OR_UNSUPPORTED;
        return res;
    }

    auto getAccessorSpan = [&](int accIdx, const uint8_t*& outPtr, size_t& outCount,
                               size_t& outStride, int& outCompType, size_t& outCompCount) -> bool {
        if (accIdx < 0 || static_cast<size_t>(accIdx) >= accessors->arrVal.size()) return false;
        const JsonValue& acc = accessors->arrVal[accIdx];
        const int bvIdx = acc.getInt("bufferView", -1);
        if (bvIdx < 0 || static_cast<size_t>(bvIdx) >= bufferViews->arrVal.size()) return false;
        const JsonValue& bv = bufferViews->arrVal[bvIdx];
        const int bufIdx = bv.getInt("buffer", 0);
        if (bufIdx < 0 || static_cast<size_t>(bufIdx) >= buffers.size()) return false;
        const auto& buf = buffers[bufIdx];

        const int compType = acc.getInt("componentType", 0);
        const size_t compSz = componentSizeBytes(compType);
        const size_t compCnt = accessorComponentCount(acc.getString("type"));
        const int countInt = acc.getInt("count", 0);
        if (compSz == 0 || compCnt == 0 || countInt <= 0) return false;

        const size_t count = static_cast<size_t>(countInt);
        const size_t elemSize = compSz * compCnt;
        const size_t bvOffset = static_cast<size_t>(std::max(0, bv.getInt("byteOffset", 0)));
        const size_t accOffset = static_cast<size_t>(std::max(0, acc.getInt("byteOffset", 0)));
        const size_t bvLen = static_cast<size_t>(std::max(0, bv.getInt("byteLength", 0)));
        const size_t strideRaw = static_cast<size_t>(std::max(0, bv.getInt("byteStride", 0)));
        const size_t stride = (strideRaw >= elemSize) ? strideRaw : elemSize;

        if (bvOffset > buf.size() || accOffset > buf.size() - bvOffset) return false;
        const size_t start = bvOffset + accOffset;
        if (bvLen > 0 && bvOffset + bvLen > buf.size()) return false;
        const size_t needed = (count - 1) * stride + elemSize;
        if (start + needed > buf.size()) return false;

        outPtr = buf.data() + start;
        outCount = count;
        outStride = stride;
        outCompType = compType;
        outCompCount = compCnt;
        return true;
    };

    auto readColorComponent = [](const uint8_t* p, int compType) -> float {
        if (compType == 5126) return std::clamp(readF32LE(p), 0.0f, 1.0f);
        if (compType == 5121) return static_cast<float>(p[0]) / 255.0f;
        if (compType == 5123) return static_cast<float>(readU16LE(p)) / 65535.0f;
        return 1.0f;
    };

    auto getMaterialColor = [&](int matIdx) -> uint32_t {
        if (!materials || !materials->isArray() || matIdx < 0 ||
            static_cast<size_t>(matIdx) >= materials->arrVal.size()) {
            return kDefaultClayColorRGBA;
        }
        const JsonValue* pbr = materials->arrVal[matIdx].get("pbrMetallicRoughness");
        const JsonValue* factor = pbr ? pbr->get("baseColorFactor") : nullptr;
        if (factor && factor->isArray() && factor->arrVal.size() >= 3) {
            const float r = static_cast<float>(factor->arrVal[0].numVal);
            const float g = static_cast<float>(factor->arrVal[1].numVal);
            const float b = static_cast<float>(factor->arrVal[2].numVal);
            const float a = (factor->arrVal.size() >= 4) ? static_cast<float>(factor->arrVal[3].numVal) : 1.0f;
            return packRGBA(r, g, b, a);
        }
        return kDefaultClayColorRGBA;
    };

    size_t totalVerts = 0;
    size_t totalFaces = 0;
    bool hitLimit = false;

    auto appendMesh = [&](int meshIdx, const Mat4& worldMat, const std::string& nodeName) {
        if (hitLimit || meshIdx < 0 || static_cast<size_t>(meshIdx) >= meshes->arrVal.size()) return;
        const JsonValue& meshJson = meshes->arrVal[meshIdx];
        const JsonValue* prims = meshJson.get("primitives");
        if (!prims || !prims->isArray()) return;

        EditableMesh outMesh;
        std::string objName = !nodeName.empty() ? nodeName : meshJson.getString("name", baseNameNoExt(filenameHint));

        for (const JsonValue& prim : prims->arrVal) {
            if (prim.getInt("mode", 4) != 4) continue; // TRIANGLES only
            const JsonValue* attrs = prim.get("attributes");
            if (!attrs || !attrs->isObject()) continue;

            const int posAcc = attrs->getInt("POSITION", -1);
            const uint8_t* posPtr = nullptr;
            size_t posCount = 0, posStride = 0, posCompCnt = 0;
            int posCompType = 0;
            if (!getAccessorSpan(posAcc, posPtr, posCount, posStride, posCompType, posCompCnt) ||
                posCompType != 5126 || posCompCnt != 3) {
                continue;
            }
            if (totalVerts + posCount > Importer::kMaxVertices) {
                hitLimit = true;
                return;
            }

            // Optional NORMAL
            const uint8_t* normPtr = nullptr;
            size_t normCount = 0, normStride = 0, normCompCnt = 0;
            int normCompType = 0;
            const bool hasNormal = getAccessorSpan(attrs->getInt("NORMAL", -1), normPtr, normCount, normStride, normCompType, normCompCnt) &&
                                   normCount == posCount && normCompCnt == 3 && normCompType == 5126;

            // Optional COLOR_0
            const uint8_t* colPtr = nullptr;
            size_t colCount = 0, colStride = 0, colCompCnt = 0;
            int colCompType = 0;
            const bool hasColor = getAccessorSpan(attrs->getInt("COLOR_0", -1), colPtr, colCount, colStride, colCompType, colCompCnt) &&
                                  colCount == posCount && (colCompCnt == 3 || colCompCnt == 4) &&
                                  (colCompType == 5126 || colCompType == 5121 || colCompType == 5123);

            // Optional TEXCOORD_0 for sampling embedded baseColorTexture
            const uint8_t* uvPtr = nullptr;
            size_t uvCount = 0, uvStride = 0, uvCompCnt = 0;
            int uvCompType = 0;
            const bool hasUV = getAccessorSpan(attrs->getInt("TEXCOORD_0", -1), uvPtr, uvCount, uvStride, uvCompType, uvCompCnt) &&
                               uvCount == posCount && uvCompCnt == 2 && uvCompType == 5126;

            const uint32_t baseV = static_cast<uint32_t>(outMesh.vertices.size());
            outMesh.vertices.reserve(outMesh.vertices.size() + posCount);
            const Mat4 nMat = normalMatrix(worldMat);
            std::vector<Vec3> vNorms;
            if (hasNormal) vNorms.reserve(posCount);
            std::vector<Vec2> vUVs;
            if (hasUV) vUVs.reserve(posCount);
            std::vector<uint32_t> vCols;
            if (hasColor) vCols.reserve(posCount);

            for (size_t i = 0; i < posCount; ++i) {
                const uint8_t* vp = posPtr + i * posStride;
                Vec3 p{readF32LE(vp), readF32LE(vp + 4), readF32LE(vp + 8)};
                if (!isFiniteVec3(p)) p = {0.0f, 0.0f, 0.0f};
                outMesh.vertices.push_back(transformPoint(worldMat, p));
                if (hasNormal) {
                    const uint8_t* np = normPtr + i * normStride;
                    Vec3 n{readF32LE(np), readF32LE(np + 4), readF32LE(np + 8)};
                    if (!isFiniteVec3(n)) n = {0.0f, 1.0f, 0.0f};
                    vNorms.push_back(normalize(transformDir(nMat, n)));
                }
                if (hasUV) {
                    const uint8_t* up = uvPtr + i * uvStride;
                    vUVs.push_back({readF32LE(up), readF32LE(up + 4)});
                }
                if (hasColor) {
                    const uint8_t* cp = colPtr + i * colStride;
                    const size_t csz = componentSizeBytes(colCompType);
                    const float cr = readColorComponent(cp, colCompType);
                    const float cg = readColorComponent(cp + csz, colCompType);
                    const float cb = readColorComponent(cp + csz * 2, colCompType);
                    const float ca = (colCompCnt == 4) ? readColorComponent(cp + csz * 3, colCompType) : 1.0f;
                    vCols.push_back(packRGBA(cr, cg, cb, ca));
                }
            }
            totalVerts += posCount;

            const uint32_t matColor = getMaterialColor(prim.getInt("material", -1));

            // Indices (optional)
            std::vector<uint32_t> idxBuf;
            const int idxAcc = prim.getInt("indices", -1);
            if (idxAcc >= 0) {
                const uint8_t* iPtr = nullptr;
                size_t iCount = 0, iStride = 0, iCompCnt = 0;
                int iCompType = 0;
                if (getAccessorSpan(idxAcc, iPtr, iCount, iStride, iCompType, iCompCnt) && iCompCnt == 1) {
                    idxBuf.reserve(iCount);
                    for (size_t i = 0; i < iCount; ++i) {
                        const uint8_t* ip = iPtr + i * iStride;
                        uint32_t idx = 0;
                        if (iCompType == 5121) idx = ip[0];
                        else if (iCompType == 5123) idx = readU16LE(ip);
                        else if (iCompType == 5125) idx = readU32LE(ip);
                        else continue;
                        if (idx < posCount) idxBuf.push_back(idx);
                    }
                }
            } else {
                idxBuf.reserve(posCount);
                for (size_t i = 0; i < posCount; ++i) idxBuf.push_back(static_cast<uint32_t>(i));
            }

            const size_t triCount = idxBuf.size() / 3u;
            if (totalFaces + triCount > Importer::kMaxFaces) {
                hitLimit = true;
                return;
            }
            for (size_t t = 0; t < triCount; ++t) {
                uint32_t i0 = idxBuf[t * 3 + 0];
                uint32_t i1 = idxBuf[t * 3 + 1];
                uint32_t i2 = idxBuf[t * 3 + 2];
                if (i0 == i1 || i1 == i2 || i0 == i2) continue;
                if (hasNormal) {
                    const Vec3 avgN = vNorms[i0] + vNorms[i1] + vNorms[i2];
                    const Vec3 p0 = outMesh.vertices[baseV + i0];
                    const Vec3 p1 = outMesh.vertices[baseV + i1];
                    const Vec3 p2 = outMesh.vertices[baseV + i2];
                    const Vec3 geomN = normalize(cross(p1 - p0, p2 - p0));
                    if (lengthSq(avgN) > 1e-6f && lengthSq(geomN) > 1e-6f && dot(geomN, normalize(avgN)) < -0.25f) {
                        std::swap(i1, i2);
                    }
                }
                Face f;
                f.indices = {baseV + i0, baseV + i1, baseV + i2};
                if (hasUV) {
                    f.uvs = {vUVs[i0], vUVs[i1], vUVs[i2]};
                }
                if (hasColor) {
                    const ColorRGBA c0 = ColorRGBA::fromU32(vCols[i0]);
                    const ColorRGBA c1 = ColorRGBA::fromU32(vCols[i1]);
                    const ColorRGBA c2 = ColorRGBA::fromU32(vCols[i2]);
                    f.colorRGBA = packRGBA((c0.r + c1.r + c2.r) / 3.0f,
                                           (c0.g + c1.g + c2.g) / 3.0f,
                                           (c0.b + c1.b + c2.b) / 3.0f,
                                           (c0.a + c1.a + c2.a) / 3.0f);
                } else if (hasUV && hasBaseTex) {
                    // Use pure white tint when texture is bound so GPU sampling shows true albedo
                    f.colorRGBA = 0xFFFFFFFFu;
                } else {
                    f.colorRGBA = matColor;
                }
                f.selected = false;
                outMesh.faces.push_back(std::move(f));
                ++totalFaces;
            }
        }

        if (!outMesh.faces.empty() && !outMesh.vertices.empty()) {
            outMesh.ensureSelectionArrays();
            outMesh.markDirty();
            res.objects.push_back({std::move(objName), std::move(outMesh)});
        }
    };

    const JsonValue* nodes = root.get("nodes");
    std::function<void(int, const Mat4&)> visitNode = [&](int nodeIdx, const Mat4& parentMat) {
        if (hitLimit || !nodes || !nodes->isArray() || nodeIdx < 0 ||
            static_cast<size_t>(nodeIdx) >= nodes->arrVal.size()) {
            return;
        }
        const JsonValue& node = nodes->arrVal[nodeIdx];
        Mat4 local = Mat4::identity();
        const JsonValue* matArr = node.get("matrix");
        if (matArr && matArr->isArray() && matArr->arrVal.size() == 16) {
            for (int i = 0; i < 16; ++i) local.m[i] = static_cast<float>(matArr->arrVal[i].numVal);
        } else {
            Vec3 t{0.0f, 0.0f, 0.0f};
            Vec3 s{1.0f, 1.0f, 1.0f};
            Mat4 r = Mat4::identity();
            if (const JsonValue* ta = node.get("translation"); ta && ta->isArray() && ta->arrVal.size() >= 3) {
                t = {static_cast<float>(ta->arrVal[0].numVal),
                     static_cast<float>(ta->arrVal[1].numVal),
                     static_cast<float>(ta->arrVal[2].numVal)};
            }
            if (const JsonValue* ra = node.get("rotation"); ra && ra->isArray() && ra->arrVal.size() >= 4) {
                r = quatToMat4(static_cast<float>(ra->arrVal[0].numVal),
                               static_cast<float>(ra->arrVal[1].numVal),
                               static_cast<float>(ra->arrVal[2].numVal),
                               static_cast<float>(ra->arrVal[3].numVal));
            }
            if (const JsonValue* sa = node.get("scale"); sa && sa->isArray() && sa->arrVal.size() >= 3) {
                s = {static_cast<float>(sa->arrVal[0].numVal),
                     static_cast<float>(sa->arrVal[1].numVal),
                     static_cast<float>(sa->arrVal[2].numVal)};
            }
            local = translate(t) * r * scale(s);
        }
        const Mat4 world = parentMat * local;
        const int meshIdx = node.getInt("mesh", -1);
        if (meshIdx >= 0) {
            appendMesh(meshIdx, world, node.getString("name"));
        }
        if (const JsonValue* children = node.get("children"); children && children->isArray()) {
            for (const JsonValue& ch : children->arrVal) {
                if (ch.isNumber()) visitNode(static_cast<int>(std::llround(ch.numVal)), world);
            }
        }
    };

    const JsonValue* scenes = root.get("scenes");
    if (scenes && scenes->isArray() && !scenes->arrVal.empty() && nodes && nodes->isArray()) {
        const int activeScene = std::clamp(root.getInt("scene", 0), 0, static_cast<int>(scenes->arrVal.size()) - 1);
        if (const JsonValue* sceneNodes = scenes->arrVal[activeScene].get("nodes"); sceneNodes && sceneNodes->isArray()) {
            for (const JsonValue& n : sceneNodes->arrVal) {
                if (n.isNumber()) visitNode(static_cast<int>(std::llround(n.numVal)), Mat4::identity());
            }
        }
    } else {
        for (size_t i = 0; i < meshes->arrVal.size(); ++i) {
            appendMesh(static_cast<int>(i), Mat4::identity(), "");
        }
    }

    if (hitLimit) {
        res.objects.clear();
        res.error = ImportError::TOO_HIGH_POLY;
        return res;
    }
    if (res.objects.empty()) {
        res.error = ImportError::EMPTY_GEOMETRY;
        return res;
    }
    normalizeImportedObjects(res.objects);
    res.error = ImportError::OK;
    return res;
}

ImportResult parseGLB(
    const uint8_t* data,
    size_t size,
    const std::string& filenameHint,
    const uint8_t* baseColorRgba = nullptr,
    int baseColorW = 0,
    int baseColorH = 0
) {
    ImportResult res;
    if (size < 20) {
        res.error = ImportError::INVALID_OR_UNSUPPORTED;
        return res;
    }
    const uint32_t magic = readU32LE(data);
    const uint32_t version = readU32LE(data + 4);
    const uint32_t totalLen = readU32LE(data + 8);
    if (magic != 0x46546C67u || version != 2u || totalLen > size) {
        res.error = ImportError::INVALID_OR_UNSUPPORTED;
        return res;
    }

    const char* jsonPtr = nullptr;
    size_t jsonLen = 0;
    std::vector<uint8_t> binChunk;

    size_t off = 12;
    while (off + 8 <= totalLen) {
        const uint32_t chunkLen = readU32LE(data + off);
        const uint32_t chunkType = readU32LE(data + off + 4);
        off += 8;
        if (off + chunkLen > totalLen) {
            res.error = ImportError::INVALID_OR_UNSUPPORTED;
            return res;
        }
        if (chunkType == 0x4E4F534Au && !jsonPtr) { // "JSON"
            jsonPtr = reinterpret_cast<const char*>(data + off);
            jsonLen = chunkLen;
        } else if (chunkType == 0x004E4942u && binChunk.empty()) { // "BIN\0"
            binChunk.assign(data + off, data + off + chunkLen);
        }
        off += chunkLen;
    }

    if (!jsonPtr || jsonLen == 0) {
        res.error = ImportError::INVALID_OR_UNSUPPORTED;
        return res;
    }
    JsonValue root;
    JsonParser parser(jsonPtr, jsonLen);
    if (!parser.parse(root) || !root.isObject()) {
        res.error = ImportError::INVALID_OR_UNSUPPORTED;
        return res;
    }

    std::vector<std::vector<uint8_t>> buffers;
    buffers.push_back(std::move(binChunk));
    return parseGltfScene(root, buffers, filenameHint, baseColorRgba, baseColorW, baseColorH);
}

ImportResult parseGLTF(
    const uint8_t* data,
    size_t size,
    const std::string& filenameHint,
    const uint8_t* baseColorRgba = nullptr,
    int baseColorW = 0,
    int baseColorH = 0
) {
    ImportResult res;
    JsonValue root;
    JsonParser parser(reinterpret_cast<const char*>(data), size);
    if (!parser.parse(root) || !root.isObject()) {
        res.error = ImportError::INVALID_OR_UNSUPPORTED;
        return res;
    }
    const JsonValue* bufArr = root.get("buffers");
    if (!bufArr || !bufArr->isArray() || bufArr->arrVal.empty()) {
        res.error = ImportError::INVALID_OR_UNSUPPORTED;
        return res;
    }
    std::vector<std::vector<uint8_t>> buffers;
    for (const JsonValue& b : bufArr->arrVal) {
        const std::string uri = b.getString("uri");
        const size_t comma = uri.find("base64,");
        if (uri.rfind("data:", 0) == 0 && comma != std::string::npos) {
            std::vector<uint8_t> decoded;
            if (!decodeBase64(uri.substr(comma + 7), decoded)) {
                res.error = ImportError::TOO_HIGH_POLY;
                return res;
            }
            buffers.push_back(std::move(decoded));
        } else {
            res.error = ImportError::EXTERNAL_BUFFER_UNSUPPORTED;
            return res;
        }
    }
    return parseGltfScene(root, buffers, filenameHint, baseColorRgba, baseColorW, baseColorH);
}

} // namespace

ImportResult Importer::importFromMemory(
    const uint8_t* data,
    size_t size,
    const std::string& filenameHint,
    const uint8_t* baseColorRgba,
    int baseColorW,
    int baseColorH
) {
    ImportResult res;
    if (!data || size == 0) {
        res.error = ImportError::INVALID_OR_UNSUPPORTED;
        return res;
    }
    if (size > kMaxFileBytes) {
        res.error = ImportError::TOO_HIGH_POLY;
        return res;
    }

    // 1. Binary glTF (.glb)
    if (size >= 12 && readU32LE(data) == 0x46546C67u) {
        return parseGLB(data, size, filenameHint, baseColorRgba, baseColorW, baseColorH);
    }

    // 2. Skip leading whitespace to detect JSON (.gltf)
    size_t first = 0;
    while (first < size && std::isspace(static_cast<unsigned char>(data[first]))) ++first;
    if (first < size && data[first] == '{') {
        return parseGLTF(data, size, filenameHint, baseColorRgba, baseColorW, baseColorH);
    }

    // 3. Wavefront .OBJ
    return parseOBJ(data, size, filenameHint);
}

} // namespace mb
