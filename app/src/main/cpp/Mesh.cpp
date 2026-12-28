#include "Mesh.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <map>
#include <queue>
#include <unordered_map>
#include <unordered_set>

namespace mb {

namespace {

std::atomic<uint64_t> gNextDirtyVersion{2};

} // namespace

void EditableMesh::markDirty() {
    dirtyVersion = gNextDirtyVersion.fetch_add(1, std::memory_order_relaxed);
}

namespace {

inline bool isValidFaceIndex(const std::vector<Face>& faces, size_t fi) {
    return fi < faces.size();
}

inline std::vector<uint32_t> sanitizeFaceIndices(const std::vector<uint32_t>& raw, size_t vertCount) {
    std::vector<uint32_t> out;
    out.reserve(raw.size());
    for (uint32_t idx : raw) {
        if (idx >= vertCount) continue;
        if (!out.empty() && out.back() == idx) continue;
        out.push_back(idx);
    }
    while (out.size() >= 2 && out.front() == out.back()) {
        out.pop_back();
    }
    return out;
}

inline uint32_t countUnique(const std::vector<uint32_t>& indices) {
    std::unordered_set<uint32_t> s(indices.begin(), indices.end());
    return static_cast<uint32_t>(s.size());
}

inline Vec3 computeUnnormalizedFaceNormal(const std::vector<Vec3>& verts, const std::vector<uint32_t>& idx) {
    Vec3 n{0.0f, 0.0f, 0.0f};
    const size_t count = idx.size();
    if (count < 3) return n;
    for (size_t i = 0; i < count; ++i) {
        uint32_t i0 = idx[i];
        uint32_t i1 = idx[(i + 1) % count];
        if (i0 >= verts.size() || i1 >= verts.size()) continue;
        const Vec3& curr = verts[i0];
        const Vec3& next = verts[i1];
        n.x += (curr.y - next.y) * (curr.z + next.z);
        n.y += (curr.z - next.z) * (curr.x + next.x);
        n.z += (curr.x - next.x) * (curr.y + next.y);
    }
    return n;
}

} // namespace

EditableMesh EditableMesh::createCube() {
    EditableMesh mesh;
    const float h = 0.5f;
    mesh.vertices = {
        {-h, -h, -h}, // 0
        { h, -h, -h}, // 1
        { h,  h, -h}, // 2
        {-h,  h, -h}, // 3
        {-h, -h,  h}, // 4
        { h, -h,  h}, // 5
        { h,  h,  h}, // 6
        {-h,  h,  h}  // 7
    };
    mesh.faces = {
        {{4, 5, 6, 7}, kDefaultClayColorRGBA, false}, // +Z front
        {{1, 0, 3, 2}, kDefaultClayColorRGBA, false}, // -Z back
        {{5, 1, 2, 6}, kDefaultClayColorRGBA, false}, // +X right
        {{0, 4, 7, 3}, kDefaultClayColorRGBA, false}, // -X left
        {{7, 6, 2, 3}, kDefaultClayColorRGBA, false}, // +Y top
        {{0, 1, 5, 4}, kDefaultClayColorRGBA, false}  // -Y bottom
    };
    mesh.ensureSelectionArrays();
    mesh.markDirty();
    return mesh;
}

EditableMesh EditableMesh::createSphere(int rings, int segments) {
    EditableMesh mesh;
    rings = std::max(3, rings);
    segments = std::max(3, segments);
    const float r = 0.5f;

    // North pole (index 0)
    mesh.vertices.push_back({0.0f, r, 0.0f});

    // Intermediate rings: 1 .. rings-1
    for (int ir = 1; ir < rings; ++ir) {
        float phi = kPi * static_cast<float>(ir) / static_cast<float>(rings);
        float y = r * std::cos(phi);
        float ringR = r * std::sin(phi);
        for (int is = 0; is < segments; ++is) {
            float theta = kTwoPi * static_cast<float>(is) / static_cast<float>(segments);
            float x = ringR * std::cos(theta);
            float z = ringR * std::sin(theta);
            mesh.vertices.push_back({x, y, z});
        }
    }

    // South pole (last index)
    uint32_t southPole = static_cast<uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back({0.0f, -r, 0.0f});

    auto ringIndex = [segments](int ir, int is) -> uint32_t {
        return static_cast<uint32_t>(1 + (ir - 1) * segments + (is % segments));
    };

    // North cap triangles (CCW outward)
    for (int is = 0; is < segments; ++is) {
        uint32_t a = 0;
        uint32_t b = ringIndex(1, is + 1);
        uint32_t c = ringIndex(1, is);
        mesh.faces.push_back({{a, b, c}, kDefaultClayColorRGBA, false});
    }

    // Middle quads (CCW outward)
    for (int ir = 1; ir < rings - 1; ++ir) {
        for (int is = 0; is < segments; ++is) {
            uint32_t a = ringIndex(ir, is);
            uint32_t b = ringIndex(ir, is + 1);
            uint32_t c = ringIndex(ir + 1, is + 1);
            uint32_t d = ringIndex(ir + 1, is);
            mesh.faces.push_back({{a, b, c, d}, kDefaultClayColorRGBA, false});
        }
    }

    // South cap triangles (CCW outward)
    for (int is = 0; is < segments; ++is) {
        uint32_t a = ringIndex(rings - 1, is);
        uint32_t b = ringIndex(rings - 1, is + 1);
        uint32_t c = southPole;
        mesh.faces.push_back({{a, b, c}, kDefaultClayColorRGBA, false});
    }

    mesh.ensureSelectionArrays();
    mesh.markDirty();
    return mesh;
}

EditableMesh EditableMesh::createCylinder(int segments) {
    EditableMesh mesh;
    segments = std::max(3, segments);
    const float r = 0.5f;
    const float h = 0.5f;

    // Bottom ring: 0..segments-1, Top ring: segments..2*segments-1
    for (int i = 0; i < segments; ++i) {
        float theta = kTwoPi * static_cast<float>(i) / static_cast<float>(segments);
        mesh.vertices.push_back({r * std::cos(theta), -h, r * std::sin(theta)});
    }
    for (int i = 0; i < segments; ++i) {
        float theta = kTwoPi * static_cast<float>(i) / static_cast<float>(segments);
        mesh.vertices.push_back({r * std::cos(theta), h, r * std::sin(theta)});
    }

    // Sides (CCW outward)
    for (int i = 0; i < segments; ++i) {
        uint32_t next = static_cast<uint32_t>((i + 1) % segments);
        uint32_t b0 = static_cast<uint32_t>(i);
        uint32_t b1 = next;
        uint32_t t1 = static_cast<uint32_t>(segments) + next;
        uint32_t t0 = static_cast<uint32_t>(segments + i);
        mesh.faces.push_back({{b0, t0, t1, b1}, kDefaultClayColorRGBA, false});
    }

    // Top cap (+Y normal => CCW viewed from +Y)
    Face topCap;
    topCap.colorRGBA = kDefaultClayColorRGBA;
    for (int i = segments - 1; i >= 0; --i) {
        topCap.indices.push_back(static_cast<uint32_t>(segments + i));
    }
    mesh.faces.push_back(std::move(topCap));

    // Bottom cap (-Y normal => CCW viewed from -Y)
    Face botCap;
    botCap.colorRGBA = kDefaultClayColorRGBA;
    for (int i = 0; i < segments; ++i) {
        botCap.indices.push_back(static_cast<uint32_t>(i));
    }
    mesh.faces.push_back(std::move(botCap));

    mesh.ensureSelectionArrays();
    mesh.markDirty();
    return mesh;
}

EditableMesh EditableMesh::createCone(int segments) {
    EditableMesh mesh;
    segments = std::max(3, segments);
    const float r = 0.5f;
    const float h = 0.5f;

    // Base ring: 0..segments-1
    for (int i = 0; i < segments; ++i) {
        float theta = kTwoPi * static_cast<float>(i) / static_cast<float>(segments);
        mesh.vertices.push_back({r * std::cos(theta), -h, r * std::sin(theta)});
    }
    // Apex
    uint32_t apex = static_cast<uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back({0.0f, h, 0.0f});

    // Side triangles (CCW outward)
    for (int i = 0; i < segments; ++i) {
        uint32_t b0 = static_cast<uint32_t>(i);
        uint32_t b1 = static_cast<uint32_t>((i + 1) % segments);
        mesh.faces.push_back({{b0, apex, b1}, kDefaultClayColorRGBA, false});
    }

    // Bottom cap (-Y normal)
    Face botCap;
    botCap.colorRGBA = kDefaultClayColorRGBA;
    for (int i = 0; i < segments; ++i) {
        botCap.indices.push_back(static_cast<uint32_t>(i));
    }
    mesh.faces.push_back(std::move(botCap));

    mesh.ensureSelectionArrays();
    mesh.markDirty();
    return mesh;
}

EditableMesh EditableMesh::createPlane() {
    EditableMesh mesh;
    const float s = 1.0f;
    mesh.vertices = {
        {-s, 0.0f,  s},
        { s, 0.0f,  s},
        { s, 0.0f, -s},
        {-s, 0.0f, -s}
    };
    mesh.faces = {
        {{0, 1, 2, 3}, kDefaultClayColorRGBA, false} // +Y normal
    };
    mesh.ensureSelectionArrays();
    mesh.markDirty();
    return mesh;
}

EditableMesh EditableMesh::createTorus(int majorSeg, int minorSeg) {
    EditableMesh mesh;
    majorSeg = std::max(3, majorSeg);
    minorSeg = std::max(3, minorSeg);
    const float majorR = 0.55f;
    const float minorR = 0.2f;

    for (int i = 0; i < majorSeg; ++i) {
        float u = kTwoPi * static_cast<float>(i) / static_cast<float>(majorSeg);
        float cu = std::cos(u);
        float su = std::sin(u);
        for (int j = 0; j < minorSeg; ++j) {
            float v = kTwoPi * static_cast<float>(j) / static_cast<float>(minorSeg);
            float cv = std::cos(v);
            float sv = std::sin(v);
            float ring = majorR + minorR * cv;
            mesh.vertices.push_back({ring * cu, minorR * sv, ring * su});
        }
    }

    auto idx = [majorSeg, minorSeg](int i, int j) -> uint32_t {
        return static_cast<uint32_t>((i % majorSeg) * minorSeg + (j % minorSeg));
    };

    for (int i = 0; i < majorSeg; ++i) {
        for (int j = 0; j < minorSeg; ++j) {
            uint32_t a = idx(i, j);
            uint32_t b = idx(i, j + 1);
            uint32_t c = idx(i + 1, j + 1);
            uint32_t d = idx(i + 1, j);
            mesh.faces.push_back({{a, b, c, d}, kDefaultClayColorRGBA, false});
        }
    }

    mesh.ensureSelectionArrays();
    mesh.markDirty();
    return mesh;
}

EditableMesh EditableMesh::createPrimitive(PrimitiveType type) {
    switch (type) {
        case PrimitiveType::CUBE:     return createCube();
        case PrimitiveType::SPHERE:   return createSphere();
        case PrimitiveType::CYLINDER: return createCylinder();
        case PrimitiveType::CONE:     return createCone();
        case PrimitiveType::PLANE:    return createPlane();
        case PrimitiveType::TORUS:    return createTorus();
    }
    return createCube();
}

Vec3 EditableMesh::computeFaceNormal(size_t faceIndex) const {
    if (!isValidFaceIndex(faces, faceIndex)) return {0.0f, 1.0f, 0.0f};
    Vec3 n = computeUnnormalizedFaceNormal(vertices, faces[faceIndex].indices);
    if (lengthSq(n) <= kEps * kEps) return {0.0f, 1.0f, 0.0f};
    return normalize(n);
}

Vec3 EditableMesh::computeFaceCentroid(size_t faceIndex) const {
    if (!isValidFaceIndex(faces, faceIndex)) return {0.0f, 0.0f, 0.0f};
    const auto& idx = faces[faceIndex].indices;
    if (idx.empty()) return {0.0f, 0.0f, 0.0f};
    Vec3 sum{0.0f, 0.0f, 0.0f};
    size_t valid = 0;
    for (uint32_t v : idx) {
        if (v < vertices.size()) {
            sum += vertices[v];
            ++valid;
        }
    }
    return (valid > 0) ? (sum / static_cast<float>(valid)) : Vec3{0.0f, 0.0f, 0.0f};
}

std::vector<Vec3> EditableMesh::computeVertexNormals() const {
    std::vector<Vec3> normals(vertices.size(), Vec3{0.0f, 0.0f, 0.0f});
    for (const Face& f : faces) {
        Vec3 n = computeUnnormalizedFaceNormal(vertices, f.indices);
        for (uint32_t v : f.indices) {
            if (v < normals.size()) {
                normals[v] += n;
            }
        }
    }
    for (Vec3& n : normals) {
        if (lengthSq(n) <= kEps * kEps) {
            n = {0.0f, 1.0f, 0.0f};
        } else {
            n = normalize(n);
        }
    }
    return normals;
}

AABB EditableMesh::computeAABB() const {
    if (cachedAABBVersion_ == dirtyVersion) {
        return cachedAABB_;
    }
    AABB box;
    for (const Vec3& v : vertices) {
        box.expand(v);
    }
    cachedAABB_ = box;
    cachedAABBVersion_ = dirtyVersion;
    return box;
}

std::vector<std::array<uint32_t, 3>> EditableMesh::triangulateFace(size_t faceIndex) const {
    std::vector<std::array<uint32_t, 3>> tris;
    if (!isValidFaceIndex(faces, faceIndex)) return tris;
    const auto& idx = faces[faceIndex].indices;
    if (idx.size() < 3) return tris;
    uint32_t v0 = idx[0];
    if (v0 >= vertices.size()) return tris;
    for (size_t i = 1; i + 1 < idx.size(); ++i) {
        uint32_t v1 = idx[i];
        uint32_t v2 = idx[i + 1];
        if (v1 >= vertices.size() || v2 >= vertices.size()) continue;
        if (v0 == v1 || v1 == v2 || v0 == v2) continue;
        tris.push_back({v0, v1, v2});
    }
    return tris;
}

std::vector<uint32_t> EditableMesh::getSelectedVertexIndices(SelectionMode mode) const {
    std::set<uint32_t> unique;
    const uint32_t vCount = static_cast<uint32_t>(vertices.size());

    if (mode == SelectionMode::OBJECT) {
        std::vector<uint32_t> all;
        all.reserve(vCount);
        for (uint32_t i = 0; i < vCount; ++i) all.push_back(i);
        return all;
    }

    if (mode == SelectionMode::VERTEX) {
        const size_t limit = std::min(selectedVertices.size(), vertices.size());
        for (size_t i = 0; i < limit; ++i) {
            if (selectedVertices[i]) unique.insert(static_cast<uint32_t>(i));
        }
    } else if (mode == SelectionMode::EDGE) {
        for (const EdgeKey& e : selectedEdges) {
            if (e.a < vCount) unique.insert(e.a);
            if (e.b < vCount) unique.insert(e.b);
        }
    } else if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        for (const Face& f : faces) {
            if (!f.selected) continue;
            for (uint32_t v : f.indices) {
                if (v < vCount) unique.insert(v);
            }
        }
    }

    return std::vector<uint32_t>(unique.begin(), unique.end());
}

std::vector<EdgeKey> EditableMesh::getUniqueEdges() const {
    std::set<EdgeKey> edges;
    const uint32_t vCount = static_cast<uint32_t>(vertices.size());
    for (const Face& f : faces) {
        const size_t n = f.indices.size();
        if (n < 2) continue;
        for (size_t i = 0; i < n; ++i) {
            uint32_t a = f.indices[i];
            uint32_t b = f.indices[(i + 1) % n];
            if (a < vCount && b < vCount && a != b) {
                edges.emplace(a, b);
            }
        }
    }
    return std::vector<EdgeKey>(edges.begin(), edges.end());
}

void EditableMesh::ensureSelectionArrays() {
    if (selectedVertices.size() != vertices.size()) {
        selectedVertices.resize(vertices.size(), false);
    }
    if (sculptMask.size() != vertices.size()) {
        sculptMask.resize(vertices.size(), 0.0f);
    }
    const uint32_t vCount = static_cast<uint32_t>(vertices.size());
    for (auto it = selectedEdges.begin(); it != selectedEdges.end(); ) {
        if (it->a >= vCount || it->b >= vCount || it->a == it->b) {
            it = selectedEdges.erase(it);
        } else {
            ++it;
        }
    }
}

void EditableMesh::selectAll(SelectionMode mode) {
    ensureSelectionArrays();
    if (mode == SelectionMode::VERTEX) {
        std::fill(selectedVertices.begin(), selectedVertices.end(), true);
    } else if (mode == SelectionMode::EDGE) {
        selectedEdges.clear();
        for (const EdgeKey& e : getUniqueEdges()) {
            selectedEdges.insert(e);
        }
    } else if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        for (Face& f : faces) f.selected = true;
    }
    markDirty();
}

void EditableMesh::clearSelection() {
    std::fill(selectedVertices.begin(), selectedVertices.end(), false);
    selectedEdges.clear();
    for (Face& f : faces) f.selected = false;
    markDirty();
}

void EditableMesh::invertSelection(SelectionMode mode) {
    ensureSelectionArrays();
    if (mode == SelectionMode::VERTEX) {
        for (size_t i = 0; i < selectedVertices.size(); ++i) {
            selectedVertices[i] = !selectedVertices[i];
        }
    } else if (mode == SelectionMode::EDGE) {
        std::set<EdgeKey> next;
        for (const EdgeKey& e : getUniqueEdges()) {
            if (selectedEdges.count(e) == 0) next.insert(e);
        }
        selectedEdges = std::move(next);
    } else if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        for (Face& f : faces) f.selected = !f.selected;
    }
    markDirty();
}

bool EditableMesh::selectLoop(SelectionMode mode) {
    ensureSelectionArrays();
    const size_t vCount = vertices.size();
    if (vCount == 0 || faces.empty()) return false;

    // Build edge -> incident face indices and vertex -> neighbor vertices maps
    std::map<EdgeKey, std::vector<size_t>> edgeToFaces;
    std::map<uint32_t, std::vector<uint32_t>> vertAdj;
    std::set<EdgeKey> allEdges;

    for (size_t fi = 0; fi < faces.size(); ++fi) {
        const auto& idx = faces[fi].indices;
        const size_t n = idx.size();
        if (n < 3) continue;
        for (size_t i = 0; i < n; ++i) {
            uint32_t a = idx[i];
            uint32_t b = idx[(i + 1) % n];
            if (a >= vCount || b >= vCount || a == b) continue;
            EdgeKey ek(a, b);
            edgeToFaces[ek].push_back(fi);
            if (allEdges.insert(ek).second) {
                vertAdj[a].push_back(b);
                vertAdj[b].push_back(a);
            }
        }
    }

    auto facesShareEdge = [&](const EdgeKey& e1, const EdgeKey& e2) -> bool {
        auto it1 = edgeToFaces.find(e1);
        auto it2 = edgeToFaces.find(e2);
        if (it1 == edgeToFaces.end() || it2 == edgeToFaces.end()) return false;
        for (size_t f1 : it1->second) {
            for (size_t f2 : it2->second) {
                if (f1 == f2) return true;
            }
        }
        return false;
    };

    auto hasNgonCap = [&](const EdgeKey& ek) -> bool {
        auto it = edgeToFaces.find(ek);
        if (it == edgeToFaces.end()) return false;
        for (size_t fi : it->second) {
            if (faces[fi].indices.size() > 4) return true;
        }
        return false;
    };

    auto commonFaceCount = [&](const EdgeKey& e1, const EdgeKey& e2, size_t minFaceSize) -> int {
        auto it1 = edgeToFaces.find(e1);
        auto it2 = edgeToFaces.find(e2);
        if (it1 == edgeToFaces.end() || it2 == edgeToFaces.end()) return 0;
        int cnt = 0;
        for (size_t f1 : it1->second) {
            if (faces[f1].indices.size() < minFaceSize) continue;
            for (size_t f2 : it2->second) {
                if (f1 == f2) ++cnt;
            }
        }
        return cnt;
    };

    auto pickNextEdgeVertex = [&](uint32_t prev, uint32_t curr) -> uint32_t {
        auto itAdj = vertAdj.find(curr);
        if (itAdj == vertAdj.end()) return UINT32_MAX;
        const auto& nbs = itAdj->second;
        const EdgeKey curEdge(prev, curr);

        // Rule 1: Classic 4-valence quad-grid edge loop (unique opposite edge sharing zero faces)
        if (nbs.size() == 4) {
            uint32_t found = UINT32_MAX;
            int count = 0;
            for (uint32_t nb : nbs) {
                if (nb == prev) continue;
                if (!facesShareEdge(curEdge, EdgeKey(curr, nb))) {
                    found = nb;
                    ++count;
                }
            }
            if (count == 1) return found;
        }

        // Rule 2: N-gon cap ring (e.g. cylinder top/bottom cap)
        const bool onCap = hasNgonCap(curEdge);
        if (onCap) {
            for (uint32_t nb : nbs) {
                if (nb == prev) continue;
                if (commonFaceCount(curEdge, EdgeKey(curr, nb), 5) > 0) {
                    return nb;
                }
            }
        }

        // Rule 3: Boundary edge loop
        const auto itCurF = edgeToFaces.find(curEdge);
        const bool isBoundary = (itCurF != edgeToFaces.end() && itCurF->second.size() == 1);
        if (isBoundary) {
            for (uint32_t nb : nbs) {
                if (nb == prev) continue;
                auto itNbF = edgeToFaces.find(EdgeKey(curr, nb));
                if (itNbF != edgeToFaces.end() && itNbF->second.size() == 1) {
                    return nb;
                }
            }
        }

        // Rule 4: Straightest continuation fallback
        const Vec3 dirIn = normalize(vertices[prev] - vertices[curr]);
        float bestDot = -0.35f;
        uint32_t bestNb = UINT32_MAX;
        for (uint32_t nb : nbs) {
            if (nb == prev) continue;
            const Vec3 dirOut = normalize(vertices[nb] - vertices[curr]);
            const float d = dot(dirIn, dirOut);
            if (d < bestDot) {
                bestDot = d;
                bestNb = nb;
            }
        }
        return bestNb;
    };

    auto walkEdgeLoopFrom = [&](const EdgeKey& seed, std::set<EdgeKey>& outEdges) {
        outEdges.insert(seed);
        for (int dir = 0; dir < 2; ++dir) {
            uint32_t prev = (dir == 0) ? seed.a : seed.b;
            uint32_t curr = (dir == 0) ? seed.b : seed.a;
            for (size_t step = 0; step < allEdges.size(); ++step) {
                uint32_t next = pickNextEdgeVertex(prev, curr);
                if (next == UINT32_MAX) break;
                EdgeKey ne(curr, next);
                if (outEdges.count(ne) > 0) break;
                outEdges.insert(ne);
                prev = curr;
                curr = next;
            }
        }
    };

    if (mode == SelectionMode::EDGE) {
        if (selectedEdges.empty()) return false;
        std::set<EdgeKey> seeds = selectedEdges;
        std::set<EdgeKey> result = selectedEdges;
        for (const EdgeKey& s : seeds) {
            walkEdgeLoopFrom(s, result);
        }
        selectedEdges = std::move(result);
        markDirty();
        return true;
    }

    if (mode == SelectionMode::VERTEX) {
        std::vector<EdgeKey> seedEdges;
        for (const EdgeKey& e : allEdges) {
            if (e.a < selectedVertices.size() && selectedVertices[e.a] &&
                e.b < selectedVertices.size() && selectedVertices[e.b]) {
                seedEdges.push_back(e);
            }
        }
        if (seedEdges.empty()) return false;
        std::set<EdgeKey> loopEdges;
        for (const EdgeKey& s : seedEdges) {
            walkEdgeLoopFrom(s, loopEdges);
        }
        for (const EdgeKey& e : loopEdges) {
            if (e.a < selectedVertices.size()) selectedVertices[e.a] = true;
            if (e.b < selectedVertices.size()) selectedVertices[e.b] = true;
        }
        markDirty();
        return true;
    }

    if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        std::vector<size_t> selFaces;
        for (size_t fi = 0; fi < faces.size(); ++fi) {
            if (faces[fi].selected && faces[fi].indices.size() == 4) {
                selFaces.push_back(fi);
            }
        }
        if (selFaces.empty()) return false;

        auto walkFaceLoop = [&](size_t startFace, int enterEdgeIdx) {
            for (int dir = 0; dir < 2; ++dir) {
                size_t currF = startFace;
                int eIdx = (dir == 0) ? enterEdgeIdx : ((enterEdgeIdx + 2) % 4);
                std::unordered_set<size_t> visited;
                visited.insert(currF);
                while (true) {
                    const auto& fidx = faces[currF].indices;
                    if (fidx.size() != 4) break;
                    EdgeKey ek(fidx[eIdx], fidx[(eIdx + 1) % 4]);
                    auto itF = edgeToFaces.find(ek);
                    if (itF == edgeToFaces.end() || itF->second.size() != 2) break;
                    size_t nextF = (itF->second[0] == currF) ? itF->second[1] : itF->second[0];
                    if (visited.count(nextF) || faces[nextF].indices.size() != 4) break;

                    faces[nextF].selected = true;
                    visited.insert(nextF);

                    // Find shared edge index in nextF and step to opposite edge
                    const auto& nidx = faces[nextF].indices;
                    int sharedIdx = -1;
                    for (int i = 0; i < 4; ++i) {
                        if (EdgeKey(nidx[i], nidx[(i + 1) % 4]) == ek) {
                            sharedIdx = i;
                            break;
                        }
                    }
                    if (sharedIdx < 0) break;
                    currF = nextF;
                    eIdx = (sharedIdx + 2) % 4;
                }
            }
        };

        auto pairHasQuadNeighbors = [&](size_t fi, int edgeA) -> int {
            const auto& fidx = faces[fi].indices;
            int score = 0;
            for (int offset : {0, 2}) {
                int ei = (edgeA + offset) % 4;
                EdgeKey ek(fidx[ei], fidx[(ei + 1) % 4]);
                auto itF = edgeToFaces.find(ek);
                if (itF != edgeToFaces.end() && itF->second.size() == 2) {
                    size_t otherF = (itF->second[0] == fi) ? itF->second[1] : itF->second[0];
                    if (faces[otherF].indices.size() == 4) ++score;
                }
            }
            return score;
        };

        if (selFaces.size() >= 2) {
            // If two selected quads share an edge, follow that direction
            bool walked = false;
            std::unordered_set<size_t> selSet(selFaces.begin(), selFaces.end());
            for (size_t fi : selFaces) {
                const auto& fidx = faces[fi].indices;
                for (int i = 0; i < 4; ++i) {
                    EdgeKey ek(fidx[i], fidx[(i + 1) % 4]);
                    auto itF = edgeToFaces.find(ek);
                    if (itF == edgeToFaces.end() || itF->second.size() != 2) continue;
                    size_t otherF = (itF->second[0] == fi) ? itF->second[1] : itF->second[0];
                    if (selSet.count(otherF)) {
                        walkFaceLoop(fi, i);
                        walked = true;
                        break;
                    }
                }
                if (walked) break;
            }
            if (!walked) {
                for (size_t fi : selFaces) {
                    int s0 = pairHasQuadNeighbors(fi, 0);
                    int s1 = pairHasQuadNeighbors(fi, 1);
                    walkFaceLoop(fi, (s1 > s0) ? 1 : 0);
                }
            }
        } else {
            size_t fi = selFaces[0];
            int s0 = pairHasQuadNeighbors(fi, 0);
            int s1 = pairHasQuadNeighbors(fi, 1);
            walkFaceLoop(fi, (s1 > s0) ? 1 : 0);
        }

        markDirty();
        return true;
    }

    return false;
}

bool EditableMesh::selectEdgeRing() {
    ensureSelectionArrays();
    if (selectedEdges.empty() || faces.empty()) return false;

    std::map<EdgeKey, std::vector<size_t>> edgeToFaces;
    for (size_t fi = 0; fi < faces.size(); ++fi) {
        const auto& idx = faces[fi].indices;
        const size_t n = idx.size();
        if (n < 3) continue;
        for (size_t i = 0; i < n; ++i) {
            edgeToFaces[EdgeKey(idx[i], idx[(i + 1) % n])].push_back(fi);
        }
    }

    std::queue<EdgeKey> q;
    for (const EdgeKey& e : selectedEdges) q.push(e);

    while (!q.empty()) {
        EdgeKey cur = q.front();
        q.pop();
        auto itF = edgeToFaces.find(cur);
        if (itF == edgeToFaces.end()) continue;
        for (size_t fi : itF->second) {
            const auto& fidx = faces[fi].indices;
            if (fidx.size() != 4) continue;
            for (int i = 0; i < 4; ++i) {
                if (EdgeKey(fidx[i], fidx[(i + 1) % 4]) == cur) {
                    int opp = (i + 2) % 4;
                    EdgeKey oppEdge(fidx[opp], fidx[(opp + 1) % 4]);
                    if (selectedEdges.insert(oppEdge).second) {
                        q.push(oppEdge);
                    }
                    break;
                }
            }
        }
    }

    markDirty();
    return true;
}

bool EditableMesh::selectLinked(SelectionMode mode) {
    ensureSelectionArrays();
    const size_t vCount = vertices.size();
    if (vCount == 0 || faces.empty()) return false;

    std::vector<bool> seedVerts(vCount, false);
    bool anySeed = false;

    if (mode == SelectionMode::VERTEX) {
        for (size_t i = 0; i < std::min(selectedVertices.size(), vCount); ++i) {
            if (selectedVertices[i]) { seedVerts[i] = true; anySeed = true; }
        }
    } else if (mode == SelectionMode::EDGE) {
        for (const EdgeKey& e : selectedEdges) {
            if (e.a < vCount) { seedVerts[e.a] = true; anySeed = true; }
            if (e.b < vCount) { seedVerts[e.b] = true; anySeed = true; }
        }
    } else if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        for (const Face& f : faces) {
            if (!f.selected) continue;
            for (uint32_t v : f.indices) {
                if (v < vCount) { seedVerts[v] = true; anySeed = true; }
            }
        }
    }
    if (!anySeed) return false;

    std::vector<std::vector<uint32_t>> adj(vCount);
    for (const Face& f : faces) {
        const size_t n = f.indices.size();
        for (size_t i = 0; i < n; ++i) {
            uint32_t a = f.indices[i];
            uint32_t b = f.indices[(i + 1) % n];
            if (a < vCount && b < vCount && a != b) {
                adj[a].push_back(b);
                adj[b].push_back(a);
            }
        }
    }

    std::queue<uint32_t> q;
    for (size_t i = 0; i < vCount; ++i) {
        if (seedVerts[i]) q.push(static_cast<uint32_t>(i));
    }
    while (!q.empty()) {
        uint32_t u = q.front();
        q.pop();
        for (uint32_t nb : adj[u]) {
            if (!seedVerts[nb]) {
                seedVerts[nb] = true;
                q.push(nb);
            }
        }
    }

    if (mode == SelectionMode::VERTEX) {
        selectedVertices = seedVerts;
    } else if (mode == SelectionMode::EDGE) {
        for (const EdgeKey& e : getUniqueEdges()) {
            if (e.a < vCount && e.b < vCount && seedVerts[e.a] && seedVerts[e.b]) {
                selectedEdges.insert(e);
            }
        }
    } else if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        for (Face& f : faces) {
            for (uint32_t v : f.indices) {
                if (v < vCount && seedVerts[v]) {
                    f.selected = true;
                    break;
                }
            }
        }
    }

    markDirty();
    return true;
}

bool EditableMesh::growSelection(SelectionMode mode) {
    ensureSelectionArrays();
    const size_t vCount = vertices.size();
    if (vCount == 0 || faces.empty()) return false;

    std::vector<uint32_t> selVerts = getSelectedVertexIndices(mode);
    if (selVerts.empty()) return false;
    std::unordered_set<uint32_t> vertSet(selVerts.begin(), selVerts.end());

    if (mode == SelectionMode::VERTEX) {
        std::vector<bool> next = selectedVertices;
        for (const EdgeKey& e : getUniqueEdges()) {
            if (vertSet.count(e.a) && e.b < next.size()) next[e.b] = true;
            if (vertSet.count(e.b) && e.a < next.size()) next[e.a] = true;
        }
        selectedVertices = std::move(next);
    } else if (mode == SelectionMode::EDGE) {
        for (const EdgeKey& e : getUniqueEdges()) {
            if (vertSet.count(e.a) || vertSet.count(e.b)) {
                selectedEdges.insert(e);
            }
        }
    } else if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        for (Face& f : faces) {
            if (f.selected) continue;
            for (uint32_t v : f.indices) {
                if (vertSet.count(v)) {
                    f.selected = true;
                    break;
                }
            }
        }
    } else {
        return false;
    }

    markDirty();
    return true;
}

bool EditableMesh::shrinkSelection(SelectionMode mode) {
    ensureSelectionArrays();
    const size_t vCount = vertices.size();
    if (vCount == 0 || faces.empty()) return false;

    if (mode == SelectionMode::VERTEX) {
        std::vector<bool> next = selectedVertices;
        bool any = false;
        for (const EdgeKey& e : getUniqueEdges()) {
            bool sa = (e.a < selectedVertices.size()) && selectedVertices[e.a];
            bool sb = (e.b < selectedVertices.size()) && selectedVertices[e.b];
            if (sa && !sb) next[e.a] = false;
            if (sb && !sa) next[e.b] = false;
        }
        for (bool b : next) if (b) { any = true; break; }
        selectedVertices = std::move(next);
        markDirty();
        return any;
    }

    if (mode == SelectionMode::EDGE) {
        if (selectedEdges.empty()) return false;
        std::unordered_set<uint32_t> boundaryVerts;
        for (const EdgeKey& e : getUniqueEdges()) {
            if (selectedEdges.count(e) == 0) {
                boundaryVerts.insert(e.a);
                boundaryVerts.insert(e.b);
            }
        }
        std::set<EdgeKey> next;
        for (const EdgeKey& e : selectedEdges) {
            if (boundaryVerts.count(e.a) == 0 && boundaryVerts.count(e.b) == 0) {
                next.insert(e);
            }
        }
        selectedEdges = std::move(next);
        markDirty();
        return true;
    }

    if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        std::unordered_set<uint32_t> unselectedVerts;
        for (const Face& f : faces) {
            if (!f.selected) {
                for (uint32_t v : f.indices) unselectedVerts.insert(v);
            }
        }
        for (Face& f : faces) {
            if (!f.selected) continue;
            for (uint32_t v : f.indices) {
                if (unselectedVerts.count(v)) {
                    f.selected = false;
                    break;
                }
            }
        }
        markDirty();
        return true;
    }

    return false;
}

void EditableMesh::paintFace(size_t faceIndex, uint32_t rgba, bool mirrorX) {
    if (!isValidFaceIndex(faces, faceIndex)) return;
    faces[faceIndex].colorRGBA = rgba;

    if (mirrorX) {
        Vec3 c = computeFaceCentroid(faceIndex);
        Vec3 target{-c.x, c.y, c.z};
        float bestDistSq = 0.05f * 0.05f;
        size_t bestIdx = faces.size();
        for (size_t i = 0; i < faces.size(); ++i) {
            if (i == faceIndex) continue;
            Vec3 other = computeFaceCentroid(i);
            float d2 = lengthSq(other - target);
            if (d2 < bestDistSq) {
                bestDistSq = d2;
                bestIdx = i;
            }
        }
        if (bestIdx < faces.size()) {
            faces[bestIdx].colorRGBA = rgba;
        }
    }

    markDirty();
}

void EditableMesh::paintSelectedFaces(uint32_t rgba) {
    bool changed = false;
    for (Face& f : faces) {
        if (f.selected) {
            f.colorRGBA = rgba;
            changed = true;
        }
    }
    if (changed) markDirty();
}

void EditableMesh::compactUnusedVertices() {
    std::vector<bool> used(vertices.size(), false);
    for (const Face& f : faces) {
        for (uint32_t v : f.indices) {
            if (v < used.size()) used[v] = true;
        }
    }

    std::vector<int32_t> remap(vertices.size(), -1);
    std::vector<Vec3> newVerts;
    std::vector<bool> newSelVerts;
    newVerts.reserve(vertices.size());
    newSelVerts.reserve(vertices.size());

    for (size_t i = 0; i < vertices.size(); ++i) {
        if (used[i]) {
            remap[i] = static_cast<int32_t>(newVerts.size());
            newVerts.push_back(vertices[i]);
            newSelVerts.push_back(i < selectedVertices.size() ? selectedVertices[i] : false);
        }
    }

    if (newVerts.size() == vertices.size()) {
        ensureSelectionArrays();
        return;
    }

    vertices = std::move(newVerts);
    selectedVertices = std::move(newSelVerts);

    for (Face& f : faces) {
        for (uint32_t& v : f.indices) {
            v = (v < remap.size() && remap[v] >= 0) ? static_cast<uint32_t>(remap[v]) : 0;
        }
    }

    std::set<EdgeKey> newEdges;
    for (const EdgeKey& e : selectedEdges) {
        if (e.a < remap.size() && e.b < remap.size() && remap[e.a] >= 0 && remap[e.b] >= 0) {
            uint32_t na = static_cast<uint32_t>(remap[e.a]);
            uint32_t nb = static_cast<uint32_t>(remap[e.b]);
            if (na != nb) newEdges.emplace(na, nb);
        }
    }
    selectedEdges = std::move(newEdges);

    std::map<EdgeKey, float> newCreases;
    for (const auto& kv : edgeCreases) {
        const EdgeKey& e = kv.first;
        if (e.a < remap.size() && e.b < remap.size() && remap[e.a] >= 0 && remap[e.b] >= 0) {
            uint32_t na = static_cast<uint32_t>(remap[e.a]);
            uint32_t nb = static_cast<uint32_t>(remap[e.b]);
            if (na != nb && kv.second > 1e-4f) {
                newCreases[EdgeKey(na, nb)] = kv.second;
            }
        }
    }
    edgeCreases = std::move(newCreases);
    ensureSelectionArrays();
}

bool EditableMesh::extrudeSelectedFaces(float distance) {
    ensureSelectionArrays();
    std::vector<size_t> selFaces;
    for (size_t i = 0; i < faces.size(); ++i) {
        if (faces[i].selected && faces[i].indices.size() >= 3) {
            selFaces.push_back(i);
        }
    }
    if (selFaces.empty()) return false;

    // Average normal of selected faces
    Vec3 avgNormal{0.0f, 0.0f, 0.0f};
    for (size_t fi : selFaces) {
        avgNormal += computeFaceNormal(fi);
    }
    if (lengthSq(avgNormal) <= kEps * kEps) {
        avgNormal = {0.0f, 1.0f, 0.0f};
    } else {
        avgNormal = normalize(avgNormal);
    }

    // Track directed edges belonging to selected faces
    using DirectedEdge = std::pair<uint32_t, uint32_t>;
    std::map<DirectedEdge, size_t> directedOwner;
    for (size_t fi : selFaces) {
        const auto& idx = faces[fi].indices;
        const size_t n = idx.size();
        for (size_t i = 0; i < n; ++i) {
            uint32_t u = idx[i];
            uint32_t v = idx[(i + 1) % n];
            directedOwner[{u, v}] = fi;
        }
    }

    // Boundary edges are those whose opposite directed edge is not in selected faces
    std::vector<std::pair<DirectedEdge, uint32_t>> boundaryEdges;
    for (const auto& entry : directedOwner) {
        const DirectedEdge& de = entry.first;
        if (directedOwner.count({de.second, de.first}) == 0) {
            boundaryEdges.push_back({de, faces[entry.second].colorRGBA});
        }
    }

    // Duplicate vertices used by selected faces and translate along avgNormal
    std::unordered_map<uint32_t, uint32_t> dupMap;
    for (size_t fi : selFaces) {
        for (uint32_t v : faces[fi].indices) {
            if (v >= vertices.size()) continue;
            if (dupMap.count(v) == 0) {
                uint32_t newIdx = static_cast<uint32_t>(vertices.size());
                vertices.push_back(vertices[v] + avgNormal * distance);
                selectedVertices.push_back(false);
                dupMap[v] = newIdx;
            }
        }
    }

    // Point selected faces to duplicated vertices (keeps top faces selected)
    for (size_t fi : selFaces) {
        for (uint32_t& v : faces[fi].indices) {
            auto it = dupMap.find(v);
            if (it != dupMap.end()) v = it->second;
        }
        faces[fi].selected = true;
    }

    // Build side quads for boundary edges
    for (const auto& be : boundaryEdges) {
        uint32_t u = be.first.first;
        uint32_t v = be.first.second;
        auto itU = dupMap.find(u);
        auto itV = dupMap.find(v);
        if (itU == dupMap.end() || itV == dupMap.end()) continue;
        Face side;
        side.indices = {u, v, itV->second, itU->second};
        side.colorRGBA = be.second;
        side.selected = false;
        faces.push_back(std::move(side));
    }

    compactUnusedVertices();
    ensureSelectionArrays();
    markDirty();
    return true;
}

bool EditableMesh::extrudeIndividualFaces(float distance) {
    ensureSelectionArrays();
    std::vector<size_t> selFaces;
    for (size_t i = 0; i < faces.size(); ++i) {
        if (faces[i].selected && faces[i].indices.size() >= 3) {
            selFaces.push_back(i);
        }
    }
    if (selFaces.empty()) return false;

    std::vector<Face> sideFaces;
    for (size_t fi : selFaces) {
        Face& f = faces[fi];
        Vec3 n = computeFaceNormal(fi);
        if (lengthSq(n) <= kEps * kEps) n = {0.0f, 1.0f, 0.0f};
        else n = normalize(n);

        const std::vector<uint32_t> orig = f.indices;
        const size_t k = orig.size();
        std::vector<uint32_t> dup;
        dup.reserve(k);
        for (size_t i = 0; i < k; ++i) {
            uint32_t ov = orig[i];
            if (ov >= vertices.size()) continue;
            uint32_t nv = static_cast<uint32_t>(vertices.size());
            vertices.push_back(vertices[ov] + n * distance);
            selectedVertices.push_back(false);
            dup.push_back(nv);
        }
        if (dup.size() < 3) continue;

        for (size_t i = 0; i < dup.size(); ++i) {
            size_t next = (i + 1) % dup.size();
            Face side;
            side.indices = {orig[i], orig[next], dup[next], dup[i]};
            side.colorRGBA = f.colorRGBA;
            side.selected = false;
            sideFaces.push_back(std::move(side));
        }

        f.indices = std::move(dup);
        f.selected = true;
    }

    for (Face& sf : sideFaces) {
        faces.push_back(std::move(sf));
    }

    ensureSelectionArrays();
    markDirty();
    return true;
}

bool EditableMesh::insetSelectedFaces(float amount, bool individual, float depth) {
    ensureSelectionArrays();
    amount = std::clamp(amount, 0.01f, 0.95f);
    depth = std::clamp(depth, -2.0f, 2.0f);
    const bool hasDepth = (std::fabs(depth) > 1e-6f);

    std::vector<size_t> selFaces;
    for (size_t i = 0; i < faces.size(); ++i) {
        if (faces[i].selected && faces[i].indices.size() >= 3) {
            selFaces.push_back(i);
        }
    }
    if (selFaces.empty()) return false;

    const std::vector<Vec3> origVertPos = vertices;

    auto projectOntoPlane = [](const Vec3& v, const Vec3& fn) -> Vec3 {
        return v - fn * dot(v, fn);
    };

    auto computeFaceInradius = [&](size_t fi, const Vec3& fc, const Vec3& fn) -> float {
        const auto& idx = faces[fi].indices;
        const size_t n = idx.size();
        float minDist = 1e9f;
        for (size_t i = 0; i < n; ++i) {
            const uint32_t u = idx[i];
            const uint32_t v = idx[(i + 1) % n];
            if (u >= origVertPos.size() || v >= origVertPos.size()) continue;
            Vec3 e = projectOntoPlane(origVertPos[v] - origVertPos[u], fn);
            if (lengthSq(e) <= kEps * kEps) continue;
            Vec3 d = normalize(e);
            Vec3 inN = cross(fn, d);
            if (lengthSq(inN) <= kEps * kEps) continue;
            inN = normalize(inN);
            const float dist = std::fabs(dot(fc - origVertPos[u], inN));
            if (dist > 1e-5f && dist < minDist) {
                minDist = dist;
            }
        }
        return (minDist < 1e8f) ? minDist : 0.05f;
    };

    auto computePlanarMiter = [&](const Vec3& prevPos, const Vec3& currPos, const Vec3& nextPos,
                                  const Vec3& fn, float offsetDist) -> Vec3 {
        Vec3 e1 = projectOntoPlane(currPos - prevPos, fn);
        Vec3 e2 = projectOntoPlane(nextPos - currPos, fn);
        const bool ok1 = (lengthSq(e1) > kEps * kEps);
        const bool ok2 = (lengthSq(e2) > kEps * kEps);
        if (!ok1 && !ok2) return {0.0f, 0.0f, 0.0f};
        Vec3 n1{0.0f, 0.0f, 0.0f};
        Vec3 n2{0.0f, 0.0f, 0.0f};
        if (ok1) {
            Vec3 c1 = cross(fn, normalize(e1));
            if (lengthSq(c1) > kEps * kEps) n1 = normalize(c1);
        }
        if (ok2) {
            Vec3 c2 = cross(fn, normalize(e2));
            if (lengthSq(c2) > kEps * kEps) n2 = normalize(c2);
        }
        Vec3 miter{0.0f, 0.0f, 0.0f};
        if (lengthSq(n1) > 0.5f && lengthSq(n2) > 0.5f) {
            Vec3 bis = n1 + n2;
            if (lengthSq(bis) > 1e-8f) {
                Vec3 b = normalize(bis);
                const float denom = std::max(dot(b, n1), 0.25f);
                miter = b * (offsetDist / denom);
            } else {
                miter = n1 * offsetDist;
            }
        } else {
            miter = (lengthSq(n1) > 0.5f ? n1 : n2) * offsetDist;
        }
        // Strictly keep displacement inside the face plane
        return projectOntoPlane(miter, fn);
    };

    if (individual) {
        // Individual Inset: per-face planar miter/bisector inset with strict plane projection
        for (size_t fi : selFaces) {
            const std::vector<uint32_t> origIdx = faces[fi].indices;
            const size_t n = origIdx.size();
            if (n < 3) continue;

            const Vec3 fc = computeFaceCentroid(fi);
            Vec3 fn = computeFaceNormal(fi);
            if (lengthSq(fn) > kEps * kEps) fn = normalize(fn);
            else continue;

            const float inradius = computeFaceInradius(fi, fc, fn);
            const float offsetDist = amount * inradius;
            const uint32_t fColor = faces[fi].colorRGBA;

            std::vector<Vec3> miter(n, Vec3{0.0f, 0.0f, 0.0f});
            for (size_t i = 0; i < n; ++i) {
                const uint32_t vp = origIdx[(i + n - 1) % n];
                const uint32_t vc = origIdx[i];
                const uint32_t vn = origIdx[(i + 1) % n];
                if (vp >= origVertPos.size() || vc >= origVertPos.size() || vn >= origVertPos.size()) continue;
                miter[i] = computePlanarMiter(origVertPos[vp], origVertPos[vc], origVertPos[vn], fn, offsetDist);
            }

            // Clamp so no inner edge shrinks past zero or inverts
            float minScale = 1.0f;
            for (size_t i = 0; i < n; ++i) {
                const size_t ni = (i + 1) % n;
                const uint32_t u = origIdx[i];
                const uint32_t v = origIdx[ni];
                if (u >= origVertPos.size() || v >= origVertPos.size()) continue;
                const Vec3 origE = origVertPos[v] - origVertPos[u];
                const Vec3 dM = miter[ni] - miter[i];
                const float L2 = lengthSq(origE);
                const float proj = dot(dM, origE);
                if (L2 > kEps && proj < -kEps) {
                    minScale = std::min(minScale, (0.95f * L2) / (-proj));
                }
            }
            minScale = std::clamp(minScale, 0.0f, 1.0f);

            std::vector<uint32_t> innerIdx;
            innerIdx.reserve(n);
            for (size_t i = 0; i < n; ++i) {
                const uint32_t v = origIdx[i];
                const Vec3 basePos = (v < origVertPos.size()) ? origVertPos[v] : fc;
                Vec3 newPos = basePos + miter[i] * minScale;
                // Explicit plane projection guarantees zero normal drift
                newPos -= fn * dot(newPos - basePos, fn);
                if (hasDepth) {
                    newPos += fn * depth;
                }
                const uint32_t nv = static_cast<uint32_t>(vertices.size());
                vertices.push_back(newPos);
                selectedVertices.push_back(false);
                innerIdx.push_back(nv);
            }

            // Rim quads around this face
            for (size_t i = 0; i < n; ++i) {
                const size_t ni = (i + 1) % n;
                Face border;
                border.indices = {origIdx[i], origIdx[ni], innerIdx[ni], innerIdx[i]};
                border.colorRGBA = fColor;
                border.selected = false;
                faces.push_back(std::move(border));
            }

            // Update original face in-place to its new inner ring
            faces[fi].indices = std::move(innerIdx);
            faces[fi].selected = true;
        }

        ensureSelectionArrays();
        markDirty();
        return true;
    }

    // Group Inset: build directed edge map for selected region to find outer boundary edges
    using DirectedEdge = std::pair<uint32_t, uint32_t>;
    std::map<DirectedEdge, size_t> directedOwner;
    std::unordered_map<size_t, Vec3> faceNormal;
    std::unordered_map<uint32_t, Vec3> vertNormalSum;
    float regionInradius = 1e9f;

    for (size_t fi : selFaces) {
        const Vec3 fc = computeFaceCentroid(fi);
        Vec3 fn = computeFaceNormal(fi);
        if (lengthSq(fn) > kEps * kEps) fn = normalize(fn);
        else fn = {0.0f, 1.0f, 0.0f};
        faceNormal[fi] = fn;

        const float inR = computeFaceInradius(fi, fc, fn);
        if (inR < regionInradius) regionInradius = inR;

        const auto& idx = faces[fi].indices;
        const size_t n = idx.size();
        for (size_t i = 0; i < n; ++i) {
            directedOwner[{idx[i], idx[(i + 1) % n]}] = fi;
            if (idx[i] < origVertPos.size()) {
                vertNormalSum[idx[i]] += fn;
            }
        }
    }
    if (regionInradius > 1e8f) regionInradius = 0.05f;
    const float offsetDist = amount * regionInradius;

    // Collect boundary edges (reverse directed edge not in selected region)
    struct BoundaryInfo {
        uint32_t prev = 0;
        size_t face = 0;
    };
    struct BoundaryOut {
        uint32_t next = 0;
        size_t face = 0;
    };
    std::vector<std::pair<DirectedEdge, uint32_t>> boundaryEdges;
    std::unordered_set<uint32_t> boundaryVerts;
    std::unordered_map<uint32_t, BoundaryInfo> inEdge;
    std::unordered_map<uint32_t, BoundaryOut> outEdge;
    std::unordered_map<uint32_t, int> inCount;
    std::unordered_map<uint32_t, int> outCount;

    for (const auto& entry : directedOwner) {
        const DirectedEdge& de = entry.first;
        if (directedOwner.count({de.second, de.first}) == 0) {
            boundaryEdges.push_back({de, faces[entry.second].colorRGBA});
            boundaryVerts.insert(de.first);
            boundaryVerts.insert(de.second);
            outEdge[de.first] = {de.second, entry.second};
            inEdge[de.second] = {de.first, entry.second};
            outCount[de.first] += 1;
            inCount[de.second] += 1;
        }
    }

    auto getAvgNormal = [&](uint32_t v) -> Vec3 {
        auto it = vertNormalSum.find(v);
        if (it != vertNormalSum.end() && lengthSq(it->second) > kEps * kEps) {
            return normalize(it->second);
        }
        return {0.0f, 1.0f, 0.0f};
    };

    // Compute in-plane displacement per boundary vertex
    std::unordered_map<uint32_t, Vec3> vertMiter;
    std::unordered_map<uint32_t, size_t> sameFaceOwner;
    for (uint32_t v : boundaryVerts) {
        if (v >= origVertPos.size()) continue;
        if (inCount[v] == 1 && outCount[v] == 1) {
            const auto& ie = inEdge[v];
            const auto& oe = outEdge[v];
            const Vec3& fn1 = faceNormal[ie.face];
            const Vec3& fn2 = faceNormal[oe.face];

            if (ie.face == oe.face) {
                vertMiter[v] = computePlanarMiter(origVertPos[ie.prev], origVertPos[v], origVertPos[oe.next], fn1, offsetDist);
                sameFaceOwner[v] = ie.face;
            } else {
                Vec3 e1 = projectOntoPlane(origVertPos[v] - origVertPos[ie.prev], fn1);
                Vec3 e2 = projectOntoPlane(origVertPos[oe.next] - origVertPos[v], fn2);
                Vec3 in1 = (lengthSq(e1) > kEps * kEps) ? cross(fn1, normalize(e1)) : Vec3{0.0f, 0.0f, 0.0f};
                Vec3 in2 = (lengthSq(e2) > kEps * kEps) ? cross(fn2, normalize(e2)) : Vec3{0.0f, 0.0f, 0.0f};
                if (lengthSq(in1) > kEps * kEps) in1 = normalize(in1);
                if (lengthSq(in2) > kEps * kEps) in2 = normalize(in2);

                if (dot(fn1, fn2) >= 0.999f) {
                    Vec3 fn = normalize(fn1 + fn2);
                    Vec3 bis = in1 + in2;
                    if (lengthSq(bis) > 1e-8f) {
                        Vec3 b = normalize(bis);
                        const float denom = std::max(dot(b, in1), 0.25f);
                        vertMiter[v] = projectOntoPlane(b * (offsetDist / denom), fn);
                    } else {
                        vertMiter[v] = projectOntoPlane(in1 * offsetDist, fn);
                    }
                    sameFaceOwner[v] = ie.face;
                } else {
                    // Non-coplanar shared crease (e.g. Cube Top + Front): slide strictly along
                    // the plane-plane intersection line so BOTH faces stay exactly coplanar!
                    Vec3 lineDir = cross(fn1, fn2);
                    if (lengthSq(lineDir) > kEps * kEps) {
                        lineDir = normalize(lineDir);
                        if (dot(lineDir, in1 + in2) < 0.0f) {
                            lineDir = lineDir * -1.0f;
                        }
                        const float proj = 0.5f * (dot(lineDir, in1) + dot(lineDir, in2));
                        if (proj > 0.25f) {
                            const float mag = std::min(offsetDist / proj, offsetDist * 4.0f);
                            vertMiter[v] = lineDir * mag;
                        } else {
                            vertMiter[v] = lineDir * offsetDist;
                        }
                    } else {
                        vertMiter[v] = projectOntoPlane((in1 + in2) * 0.5f * offsetDist, getAvgNormal(v));
                    }
                }
            }
        } else {
            // Fallback for bow-tie boundary vertices
            Vec3 avgN = getAvgNormal(v);
            Vec3 sumIn{0.0f, 0.0f, 0.0f};
            for (const auto& be : boundaryEdges) {
                if (be.first.first != v && be.first.second != v) continue;
                const Vec3 pA = origVertPos[be.first.first];
                const Vec3 pB = origVertPos[be.first.second];
                const Vec3 e = pB - pA;
                if (lengthSq(e) <= kEps * kEps) continue;
                Vec3 inN = cross(avgN, normalize(e));
                if (lengthSq(inN) > kEps * kEps) sumIn += normalize(inN);
            }
            if (lengthSq(sumIn) > kEps * kEps) {
                vertMiter[v] = projectOntoPlane(normalize(sumIn) * offsetDist, avgN);
            } else {
                vertMiter[v] = {0.0f, 0.0f, 0.0f};
            }
        }
    }

    // Global edge-inversion clamp across all selected faces
    float minScale = 1.0f;
    for (size_t fi : selFaces) {
        const auto& idx = faces[fi].indices;
        const size_t n = idx.size();
        for (size_t i = 0; i < n; ++i) {
            const uint32_t a = idx[i];
            const uint32_t b = idx[(i + 1) % n];
            if (a >= origVertPos.size() || b >= origVertPos.size()) continue;
            const auto itMa = vertMiter.find(a);
            const auto itMb = vertMiter.find(b);
            const Vec3 Ma = (itMa != vertMiter.end()) ? itMa->second : Vec3{0.0f, 0.0f, 0.0f};
            const Vec3 Mb = (itMb != vertMiter.end()) ? itMb->second : Vec3{0.0f, 0.0f, 0.0f};
            const Vec3 origE = origVertPos[b] - origVertPos[a];
            const Vec3 dM = Mb - Ma;
            const float L2 = lengthSq(origE);
            const float proj = dot(dM, origE);
            if (L2 > kEps && proj < -kEps) {
                minScale = std::min(minScale, (0.95f * L2) / (-proj));
            }
        }
    }
    minScale = std::clamp(minScale, 0.0f, 1.0f);

    // Map interior vertices in-place (zero duplication) and create new vertices for boundary
    std::unordered_map<uint32_t, uint32_t> insetMap;
    for (const auto& kv : vertNormalSum) {
        const uint32_t v = kv.first;
        if (boundaryVerts.count(v) == 0) {
            insetMap[v] = v;
            if (hasDepth && v < vertices.size()) {
                vertices[v] += getAvgNormal(v) * depth;
            }
        }
    }

    for (uint32_t v : boundaryVerts) {
        if (v >= origVertPos.size()) continue;
        Vec3 newPos = origVertPos[v] + vertMiter[v] * minScale;
        auto itOwner = sameFaceOwner.find(v);
        if (itOwner != sameFaceOwner.end()) {
            const Vec3& fn = faceNormal[itOwner->second];
            newPos -= fn * dot(newPos - origVertPos[v], fn);
        }
        if (hasDepth) {
            newPos += getAvgNormal(v) * depth;
        }
        const uint32_t nv = static_cast<uint32_t>(vertices.size());
        vertices.push_back(newPos);
        selectedVertices.push_back(false);
        insetMap[v] = nv;
    }

    // Remap selected faces to inset vertices (keep them selected)
    for (size_t fi : selFaces) {
        for (uint32_t& v : faces[fi].indices) {
            auto it = insetMap.find(v);
            if (it != insetMap.end()) v = it->second;
        }
        faces[fi].selected = true;
    }

    // Build border quads ONLY along the outer boundary of the selected region
    for (const auto& be : boundaryEdges) {
        uint32_t u = be.first.first;
        uint32_t v = be.first.second;
        auto itU = insetMap.find(u);
        auto itV = insetMap.find(v);
        if (itU == insetMap.end() || itV == insetMap.end()) continue;
        Face border;
        border.indices = {u, v, itV->second, itU->second};
        border.colorRGBA = be.second;
        border.selected = false;
        faces.push_back(std::move(border));
    }

    ensureSelectionArrays();
    markDirty();
    return true;
}

bool EditableMesh::gridFillSelected(SelectionMode mode) {
    ensureSelectionArrays();
    const size_t vCount = vertices.size();
    if (vCount < 4) return false;

    auto buildCoonsQuads = [&](const std::vector<uint32_t>& loop, uint32_t colorRGBA, std::vector<Face>& outQuads) -> bool {
        const size_t N = loop.size();
        if (N < 4 || (N % 2) != 0) return false;
        const size_t half = N / 2;
        const size_t cols = std::max<size_t>(1, half / 2);
        const size_t rows = half - cols;
        if (cols < 1 || rows < 1) return false;

        // Grid G[rows+1][cols+1] mapped counterclockwise around loop L[0..N-1]:
        // Bottom row (r=0, c=0..cols):          L[0 .. cols]
        // Right col  (c=cols, r=0..rows):       L[cols .. cols+rows]
        // Top row    (r=rows, c=cols..0):       L[cols+rows .. 2*cols+rows]
        // Left col   (c=0, r=rows..0):          L[2*cols+rows .. N-1], wrap L[0]
        std::vector<std::vector<uint32_t>> grid(rows + 1, std::vector<uint32_t>(cols + 1, 0));
        for (size_t c = 0; c <= cols; ++c) grid[0][c] = loop[c];
        for (size_t r = 0; r <= rows; ++r) grid[r][cols] = loop[cols + r];
        for (size_t c = 0; c <= cols; ++c) grid[rows][cols - c] = loop[cols + rows + c];
        for (size_t r = 1; r < rows; ++r) grid[rows - r][0] = loop[2 * cols + rows + r];

        const Vec3 p00 = vertices[grid[0][0]];
        const Vec3 p10 = vertices[grid[0][cols]];
        const Vec3 p01 = vertices[grid[rows][0]];
        const Vec3 p11 = vertices[grid[rows][cols]];

        for (size_t r = 1; r < rows; ++r) {
            const float v = static_cast<float>(r) / static_cast<float>(rows);
            const Vec3 pLeft = vertices[grid[r][0]];
            const Vec3 pRight = vertices[grid[r][cols]];
            for (size_t c = 1; c < cols; ++c) {
                const float u = static_cast<float>(c) / static_cast<float>(cols);
                const Vec3 pBot = vertices[grid[0][c]];
                const Vec3 pTop = vertices[grid[rows][c]];

                const Vec3 pu = lerp(pLeft, pRight, u);
                const Vec3 pv = lerp(pBot, pTop, v);
                const Vec3 pBilin = lerp(lerp(p00, p10, u), lerp(p01, p11, u), v);
                const Vec3 pos = pu + pv - pBilin;

                const uint32_t vi = static_cast<uint32_t>(vertices.size());
                vertices.push_back(pos);
                selectedVertices.push_back(false);
                sculptMask.push_back(0.0f);
                grid[r][c] = vi;
            }
        }

        for (size_t r = 0; r < rows; ++r) {
            for (size_t c = 0; c < cols; ++c) {
                Face q;
                q.indices = {grid[r][c], grid[r][c + 1], grid[r + 1][c + 1], grid[r + 1][c]};
                q.colorRGBA = colorRGBA;
                q.selected = true;
                outQuads.push_back(std::move(q));
            }
        }
        return true;
    };

    // Case 1: FACE mode — convert selected even n-gon caps (6, 8, 12, 16...) into clean quad grids
    if (mode == SelectionMode::FACE) {
        std::vector<Face> newFaces;
        newFaces.reserve(faces.size() + 32);
        bool changed = false;
        for (const Face& f : faces) {
            if (f.selected && f.indices.size() >= 6 && (f.indices.size() % 2) == 0) {
                std::vector<Face> quads;
                if (buildCoonsQuads(f.indices, f.colorRGBA, quads)) {
                    for (Face& q : quads) newFaces.push_back(std::move(q));
                    changed = true;
                    continue;
                }
            }
            newFaces.push_back(f);
        }
        if (changed) {
            faces = std::move(newFaces);
            ensureSelectionArrays();
            markDirty();
        }
        return changed;
    }

    // Case 2: EDGE or VERTEX mode — trace a single even closed loop from selection
    std::vector<EdgeKey> loopEdges;
    if (mode == SelectionMode::EDGE) {
        loopEdges.assign(selectedEdges.begin(), selectedEdges.end());
    } else {
        std::unordered_set<uint32_t> selV;
        for (size_t i = 0; i < std::min(selectedVertices.size(), vCount); ++i) {
            if (selectedVertices[i]) selV.insert(static_cast<uint32_t>(i));
        }
        std::set<EdgeKey> seen;
        for (const Face& f : faces) {
            const size_t fn = f.indices.size();
            for (size_t i = 0; i < fn; ++i) {
                const uint32_t a = f.indices[i];
                const uint32_t b = f.indices[(i + 1) % fn];
                if (selV.count(a) && selV.count(b)) seen.insert(EdgeKey(a, b));
            }
        }
        loopEdges.assign(seen.begin(), seen.end());
    }

    if (loopEdges.size() < 4 || (loopEdges.size() % 2) != 0) return false;

    std::unordered_map<uint32_t, std::vector<uint32_t>> adj;
    for (const EdgeKey& e : loopEdges) {
        if (e.a >= vCount || e.b >= vCount || e.a == e.b) return false;
        adj[e.a].push_back(e.b);
        adj[e.b].push_back(e.a);
    }
    for (const auto& kv : adj) {
        if (kv.second.size() != 2) return false;
    }

    std::vector<uint32_t> loop;
    loop.reserve(adj.size());
    const uint32_t start = loopEdges.front().a;
    uint32_t prev = UINT32_MAX;
    uint32_t cur = start;
    for (size_t step = 0; step < adj.size(); ++step) {
        loop.push_back(cur);
        const auto& nbrs = adj[cur];
        uint32_t next = (nbrs[0] != prev) ? nbrs[0] : nbrs[1];
        prev = cur;
        cur = next;
    }
    if (cur != start || loop.size() < 4 || (loop.size() % 2) != 0) return false;

    // Orient loop to oppose existing half-edges (proper outward CCW winding)
    using DE = std::pair<uint32_t, uint32_t>;
    std::set<DE> existingDE;
    uint32_t inheritColor = kDefaultClayColorRGBA;
    bool hasColor = false;
    for (const Face& f : faces) {
        const size_t fn = f.indices.size();
        for (size_t i = 0; i < fn; ++i) {
            existingDE.insert({f.indices[i], f.indices[(i + 1) % fn]});
        }
    }
    int sameDir = 0, oppDir = 0;
    for (size_t i = 0; i < loop.size(); ++i) {
        const uint32_t a = loop[i];
        const uint32_t b = loop[(i + 1) % loop.size()];
        if (existingDE.count({a, b})) ++sameDir;
        if (existingDE.count({b, a})) ++oppDir;
    }
    if (sameDir > oppDir) {
        std::reverse(loop.begin(), loop.end());
    }
    std::unordered_set<uint32_t> loopSet(loop.begin(), loop.end());
    for (const Face& f : faces) {
        for (uint32_t vi : f.indices) {
            if (loopSet.count(vi)) { inheritColor = f.colorRGBA; hasColor = true; break; }
        }
        if (hasColor) break;
    }

    std::vector<Face> quads;
    if (!buildCoonsQuads(loop, inheritColor, quads)) return false;
    for (Face& q : quads) faces.push_back(std::move(q));
    ensureSelectionArrays();
    markDirty();
    return true;
}

bool EditableMesh::fillSelected(SelectionMode mode) {
    ensureSelectionArrays();
    const size_t vCount = vertices.size();
    if (vCount == 0) return false;

    auto faceSetExists = [this](const std::vector<uint32_t>& cand) -> bool {
        std::set<uint32_t> cs(cand.begin(), cand.end());
        for (const Face& f : faces) {
            if (f.indices.size() != cs.size()) continue;
            std::set<uint32_t> fs(f.indices.begin(), f.indices.end());
            if (fs == cs) return true;
        }
        return false;
    };

    auto orientAndPushFace = [&](std::vector<uint32_t> loop) -> bool {
        loop = sanitizeFaceIndices(loop, vCount);
        if (loop.size() < 3 || countUnique(loop) < 3) return false;
        if (faceSetExists(loop)) return false;

        // Check half-edge opposition against existing faces (prefer opposite directed edge!)
        using DirectedEdge = std::pair<uint32_t, uint32_t>;
        std::set<DirectedEdge> existingDirected;
        Vec3 adjNormalSum{0.0f, 0.0f, 0.0f};
        uint32_t inheritColor = kDefaultClayColorRGBA;
        bool hasColor = false;

        std::unordered_set<uint32_t> loopSet(loop.begin(), loop.end());
        for (size_t fi = 0; fi < faces.size(); ++fi) {
            const auto& fidx = faces[fi].indices;
            const size_t fn = fidx.size();
            bool sharesAny = false;
            for (size_t i = 0; i < fn; ++i) {
                uint32_t a = fidx[i];
                uint32_t b = fidx[(i + 1) % fn];
                existingDirected.insert({a, b});
                if (loopSet.count(a)) sharesAny = true;
            }
            if (sharesAny) {
                adjNormalSum += computeFaceNormal(fi);
                if (!hasColor) {
                    inheritColor = faces[fi].colorRGBA;
                    hasColor = true;
                }
            }
        }

        int sameDirCount = 0;
        int oppDirCount = 0;
        const size_t ln = loop.size();
        for (size_t i = 0; i < ln; ++i) {
            uint32_t a = loop[i];
            uint32_t b = loop[(i + 1) % ln];
            if (existingDirected.count({a, b})) ++sameDirCount;
            if (existingDirected.count({b, a})) ++oppDirCount;
        }

        if (sameDirCount > oppDirCount) {
            std::reverse(loop.begin(), loop.end());
        } else if (sameDirCount == 0 && oppDirCount == 0 && lengthSq(adjNormalSum) > kEps * kEps) {
            Vec3 fn = computeUnnormalizedFaceNormal(vertices, loop);
            if (dot(fn, adjNormalSum) < 0.0f) {
                std::reverse(loop.begin(), loop.end());
            }
        }

        Face nf;
        nf.indices = std::move(loop);
        nf.colorRGBA = inheritColor;
        nf.selected = true;
        faces.push_back(std::move(nf));
        return true;
    };

    if (mode == SelectionMode::VERTEX) {
        std::vector<uint32_t> selVerts;
        for (size_t i = 0; i < std::min(selectedVertices.size(), vCount); ++i) {
            if (selectedVertices[i]) selVerts.push_back(static_cast<uint32_t>(i));
        }
        if (selVerts.size() < 2) return false;

        // 2 vertices: split an existing quad/ngon face OR fill triangle with common neighbor
        if (selVerts.size() == 2) {
            uint32_t u = selVerts[0];
            uint32_t v = selVerts[1];

            for (size_t fi = 0; fi < faces.size(); ++fi) {
                const auto& idx = faces[fi].indices;
                const size_t n = idx.size();
                if (n < 4) continue;
                int posU = -1, posV = -1;
                for (size_t i = 0; i < n; ++i) {
                    if (idx[i] == u) posU = static_cast<int>(i);
                    if (idx[i] == v) posV = static_cast<int>(i);
                }
                if (posU < 0 || posV < 0) continue;
                int diff = std::abs(posU - posV);
                if (diff == 1 || diff == static_cast<int>(n) - 1) continue; // already adjacent

                if (posU > posV) std::swap(posU, posV);
                std::vector<uint32_t> fA, fB;
                for (int i = posU; i <= posV; ++i) fA.push_back(idx[i]);
                for (int i = posV; i < static_cast<int>(n); ++i) fB.push_back(idx[i]);
                for (int i = 0; i <= posU; ++i) fB.push_back(idx[i]);

                if (fA.size() >= 3 && fB.size() >= 3) {
                    uint32_t col = faces[fi].colorRGBA;
                    faces[fi].indices = std::move(fA);
                    faces[fi].selected = false;
                    Face second;
                    second.indices = std::move(fB);
                    second.colorRGBA = col;
                    second.selected = false;
                    faces.push_back(std::move(second));

                    std::fill(selectedVertices.begin(), selectedVertices.end(), false);
                    selectedEdges.clear();
                    selectedEdges.emplace(u, v);
                    markDirty();
                    return true;
                }
            }

            // Fallback: look for a shared neighbor forming a missing triangle
            auto edges = getUniqueEdges();
            std::unordered_set<uint32_t> adjU, adjV;
            for (const EdgeKey& e : edges) {
                if (e.a == u) adjU.insert(e.b);
                else if (e.b == u) adjU.insert(e.a);
                if (e.a == v) adjV.insert(e.b);
                else if (e.b == v) adjV.insert(e.a);
            }
            for (uint32_t w : adjU) {
                if (adjV.count(w) && orientAndPushFace({u, v, w})) {
                    std::fill(selectedVertices.begin(), selectedVertices.end(), false);
                    markDirty();
                    return true;
                }
            }
            return false;
        }

        // 3+ vertices: order topologically if they form a simple path/cycle, else angular sort
        std::unordered_set<uint32_t> selSet(selVerts.begin(), selVerts.end());
        std::map<uint32_t, std::vector<uint32_t>> adj;
        for (const EdgeKey& e : getUniqueEdges()) {
            if (selSet.count(e.a) && selSet.count(e.b)) {
                adj[e.a].push_back(e.b);
                adj[e.b].push_back(e.a);
            }
        }

        std::vector<uint32_t> ordered;
        bool validTopo = true;
        uint32_t startV = selVerts[0];
        for (uint32_t sv : selVerts) {
            size_t deg = adj[sv].size();
            if (deg == 1) startV = sv;
            else if (deg != 2) { validTopo = false; break; }
        }
        if (validTopo && !adj.empty()) {
            std::unordered_set<uint32_t> visited;
            uint32_t curr = startV;
            uint32_t prev = UINT32_MAX;
            while (visited.size() < selVerts.size()) {
                ordered.push_back(curr);
                visited.insert(curr);
                uint32_t next = UINT32_MAX;
                for (uint32_t nb : adj[curr]) {
                    if (nb != prev && !visited.count(nb)) { next = nb; break; }
                }
                if (next == UINT32_MAX) break;
                prev = curr;
                curr = next;
            }
        }

        if (ordered.size() != selVerts.size()) {
            // Angular sort around centroid in best-fit plane
            Vec3 centroid{0.0f, 0.0f, 0.0f};
            for (uint32_t v : selVerts) centroid += vertices[v];
            centroid /= static_cast<float>(selVerts.size());

            Vec3 planeN{0.0f, 0.0f, 0.0f};
            for (size_t fi = 0; fi < faces.size(); ++fi) {
                for (uint32_t v : faces[fi].indices) {
                    if (selSet.count(v)) { planeN += computeFaceNormal(fi); break; }
                }
            }
            if (lengthSq(planeN) <= kEps * kEps && selVerts.size() >= 3) {
                planeN = cross(vertices[selVerts[1]] - vertices[selVerts[0]],
                               vertices[selVerts[2]] - vertices[selVerts[0]]);
            }
            if (lengthSq(planeN) <= kEps * kEps) planeN = {0.0f, 1.0f, 0.0f};
            planeN = normalize(planeN);

            Vec3 refUp = (std::fabs(planeN.y) < 0.9f) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
            Vec3 basisU = normalize(cross(refUp, planeN));
            Vec3 basisW = normalize(cross(planeN, basisU));

            std::vector<std::pair<float, uint32_t>> ang;
            ang.reserve(selVerts.size());
            for (uint32_t v : selVerts) {
                Vec3 rel = vertices[v] - centroid;
                ang.push_back({std::atan2(dot(rel, basisW), dot(rel, basisU)), v});
            }
            std::sort(ang.begin(), ang.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            ordered.clear();
            for (const auto& a : ang) ordered.push_back(a.second);
        }

        if (orientAndPushFace(std::move(ordered))) {
            std::fill(selectedVertices.begin(), selectedVertices.end(), false);
            markDirty();
            return true;
        }
        return false;
    }

    if (mode == SelectionMode::EDGE) {
        if (selectedEdges.empty()) return false;

        std::vector<EdgeKey> edges(selectedEdges.begin(), selectedEdges.end());
        if (edges.size() == 2) {
            std::set<uint32_t> uniq{edges[0].a, edges[0].b, edges[1].a, edges[1].b};
            if (uniq.size() == 4) {
                // Bridge 2 opposite edges cleanly without twist
                uint32_t a = edges[0].a, b = edges[0].b;
                uint32_t c = edges[1].a, d = edges[1].b;
                float d1 = length(vertices[b] - vertices[c]) + length(vertices[d] - vertices[a]);
                float d2 = length(vertices[b] - vertices[d]) + length(vertices[c] - vertices[a]);
                std::vector<uint32_t> quad = (d1 <= d2)
                    ? std::vector<uint32_t>{a, b, c, d}
                    : std::vector<uint32_t>{a, b, d, c};
                if (orientAndPushFace(std::move(quad))) {
                    selectedEdges.clear();
                    markDirty();
                    return true;
                }
                return false;
            }
        }

        // Build adjacency map from selected edges
        std::map<uint32_t, std::vector<uint32_t>> adj;
        for (const EdgeKey& e : edges) {
            if (e.a < vCount && e.b < vCount && e.a != e.b) {
                adj[e.a].push_back(e.b);
                adj[e.b].push_back(e.a);
            }
        }
        if (adj.size() < 3) return false;

        uint32_t startV = adj.begin()->first;
        for (const auto& kv : adj) {
            if (kv.second.size() == 1) {
                startV = kv.first;
                break;
            }
        }

        std::vector<uint32_t> loop;
        std::unordered_set<uint32_t> visited;
        uint32_t curr = startV;
        uint32_t prev = UINT32_MAX;
        while (true) {
            loop.push_back(curr);
            visited.insert(curr);
            uint32_t next = UINT32_MAX;
            for (uint32_t nb : adj[curr]) {
                if (nb != prev && !visited.count(nb)) {
                    next = nb;
                    break;
                }
            }
            if (next == UINT32_MAX) break;
            prev = curr;
            curr = next;
        }

        if (loop.size() >= 3 && orientAndPushFace(std::move(loop))) {
            selectedEdges.clear();
            markDirty();
            return true;
        }
        return false;
    }

    return false;
}

bool EditableMesh::duplicateSelected(SelectionMode mode, const Vec3& offset) {
    ensureSelectionArrays();
    const size_t vCount = vertices.size();
    if (vCount == 0 || faces.empty()) return false;

    std::vector<size_t> srcFaces;
    if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        for (size_t fi = 0; fi < faces.size(); ++fi) {
            if (faces[fi].selected) srcFaces.push_back(fi);
        }
    } else if (mode == SelectionMode::EDGE) {
        if (selectedEdges.empty()) return false;
        for (size_t fi = 0; fi < faces.size(); ++fi) {
            const auto& idx = faces[fi].indices;
            const size_t n = idx.size();
            for (size_t i = 0; i < n; ++i) {
                if (selectedEdges.count(EdgeKey(idx[i], idx[(i + 1) % n]))) {
                    srcFaces.push_back(fi);
                    break;
                }
            }
        }
    } else if (mode == SelectionMode::VERTEX) {
        for (size_t fi = 0; fi < faces.size(); ++fi) {
            bool allSel = !faces[fi].indices.empty();
            for (uint32_t v : faces[fi].indices) {
                if (v >= selectedVertices.size() || !selectedVertices[v]) { allSel = false; break; }
            }
            if (allSel) srcFaces.push_back(fi);
        }
        if (srcFaces.empty()) {
            for (size_t fi = 0; fi < faces.size(); ++fi) {
                for (uint32_t v : faces[fi].indices) {
                    if (v < selectedVertices.size() && selectedVertices[v]) {
                        srcFaces.push_back(fi);
                        break;
                    }
                }
            }
        }
    } else {
        return false;
    }

    if (srcFaces.empty()) return false;

    const Vec3 shift = offset;

    std::unordered_map<uint32_t, uint32_t> dupMap;
    for (size_t fi : srcFaces) {
        for (uint32_t v : faces[fi].indices) {
            if (v >= vCount || dupMap.count(v)) continue;
            uint32_t nv = static_cast<uint32_t>(vertices.size());
            vertices.push_back(vertices[v] + shift);
            selectedVertices.push_back(false);
            dupMap[v] = nv;
        }
    }

    clearSelection();

    for (size_t fi : srcFaces) {
        Face nf;
        nf.colorRGBA = faces[fi].colorRGBA;
        nf.selected = (mode == SelectionMode::FACE || mode == SelectionMode::PAINT);
        nf.indices.reserve(faces[fi].indices.size());
        for (uint32_t v : faces[fi].indices) {
            auto it = dupMap.find(v);
            if (it != dupMap.end()) {
                nf.indices.push_back(it->second);
            }
        }
        if (nf.indices.size() >= 3) {
            if (mode == SelectionMode::VERTEX) {
                for (uint32_t nv : nf.indices) {
                    if (nv < selectedVertices.size()) selectedVertices[nv] = true;
                }
            } else if (mode == SelectionMode::EDGE) {
                const size_t n = nf.indices.size();
                for (size_t i = 0; i < n; ++i) {
                    selectedEdges.emplace(nf.indices[i], nf.indices[(i + 1) % n]);
                }
            }
            faces.push_back(std::move(nf));
        }
    }

    ensureSelectionArrays();
    markDirty();
    return true;
}

void EditableMesh::weldCoincidentVertices(float epsilon) {
    ensureSelectionArrays();
    const size_t n = vertices.size();
    if (n <= 1) return;

    const float cellSize = std::max(epsilon * 2.0f, 1e-5f);
    const float epsSq = epsilon * epsilon;

    auto cellCoord = [cellSize](float v) -> int64_t {
        return static_cast<int64_t>(std::floor(v / cellSize));
    };

    struct CellKey {
        int64_t x, y, z;
        bool operator==(const CellKey& o) const { return x == o.x && y == o.y && z == o.z; }
    };
    struct CellKeyHash {
        size_t operator()(const CellKey& k) const {
            size_t h1 = std::hash<int64_t>{}(k.x);
            size_t h2 = std::hash<int64_t>{}(k.y);
            size_t h3 = std::hash<int64_t>{}(k.z);
            return h1 ^ (h2 * 0x9e3779b97f4a7c15ULL + 0x9e3779b9 + (h1 << 6) + (h1 >> 2))
                      ^ (h3 * 0x517cc1b727220a95ULL);
        }
    };

    std::unordered_map<CellKey, std::vector<uint32_t>, CellKeyHash> grid;
    std::vector<uint32_t> remap(n, 0);
    std::vector<Vec3> weldedVerts;
    std::vector<bool> weldedSel;
    weldedVerts.reserve(n);
    weldedSel.reserve(n);

    for (size_t i = 0; i < n; ++i) {
        const Vec3& p = vertices[i];
        int64_t cx = cellCoord(p.x);
        int64_t cy = cellCoord(p.y);
        int64_t cz = cellCoord(p.z);

        int32_t found = -1;
        for (int64_t dx = -1; dx <= 1 && found < 0; ++dx) {
            for (int64_t dy = -1; dy <= 1 && found < 0; ++dy) {
                for (int64_t dz = -1; dz <= 1 && found < 0; ++dz) {
                    auto it = grid.find({cx + dx, cy + dy, cz + dz});
                    if (it == grid.end()) continue;
                    for (uint32_t candidate : it->second) {
                        if (lengthSq(weldedVerts[candidate] - p) <= epsSq) {
                            found = static_cast<int32_t>(candidate);
                            break;
                        }
                    }
                }
            }
        }

        if (found >= 0) {
            uint32_t target = static_cast<uint32_t>(found);
            remap[i] = target;
            if (i < selectedVertices.size() && selectedVertices[i]) {
                weldedSel[target] = true;
            }
        } else {
            uint32_t newIdx = static_cast<uint32_t>(weldedVerts.size());
            weldedVerts.push_back(p);
            weldedSel.push_back(i < selectedVertices.size() ? selectedVertices[i] : false);
            grid[{cx, cy, cz}].push_back(newIdx);
            remap[i] = newIdx;
        }
    }

    if (weldedVerts.size() == n) {
        return;
    }

    vertices = std::move(weldedVerts);
    selectedVertices = std::move(weldedSel);

    std::vector<Face> validFaces;
    validFaces.reserve(faces.size());
    for (Face& f : faces) {
        for (uint32_t& v : f.indices) {
            v = (v < remap.size()) ? remap[v] : 0;
        }
        f.indices = sanitizeFaceIndices(f.indices, vertices.size());
        if (f.indices.size() >= 3 && countUnique(f.indices) >= 3) {
            validFaces.push_back(std::move(f));
        }
    }
    faces = std::move(validFaces);

    std::set<EdgeKey> newEdges;
    for (const EdgeKey& e : selectedEdges) {
        if (e.a < remap.size() && e.b < remap.size()) {
            uint32_t na = remap[e.a];
            uint32_t nb = remap[e.b];
            if (na != nb) newEdges.emplace(na, nb);
        }
    }
    selectedEdges = std::move(newEdges);
    ensureSelectionArrays();
}

bool EditableMesh::bevelSelected(float width, SelectionMode mode, int segments, bool clampOverlap, float profile) {
    ensureSelectionArrays();
    width = std::clamp(width, 0.005f, 2.0f);
    segments = std::clamp(segments, 1, 8);
    profile = std::clamp(profile, 0.15f, 1.0f);

    // Ensure coincident vertices are merged so manifold edges always have 2 incident faces
    weldCoincidentVertices(1e-4f);

    // Case 1: Vertex Bevel (mode == VERTEX and at least one vertex selected)
    if (mode == SelectionMode::VERTEX) {
        std::vector<uint32_t> selVerts;
        for (size_t i = 0; i < std::min(selectedVertices.size(), vertices.size()); ++i) {
            if (selectedVertices[i]) selVerts.push_back(static_cast<uint32_t>(i));
        }
        if (!selVerts.empty()) {
            const float maxEdgeFrac = clampOverlap ? 0.48f : 0.95f;
            std::unordered_set<uint32_t> selSet(selVerts.begin(), selVerts.end());

            // Precompute average outward vertex normals and default colors
            std::vector<Vec3> vertNormals(vertices.size(), {0.0f, 0.0f, 0.0f});
            std::vector<uint32_t> vertColors(vertices.size(), kDefaultClayColorRGBA);
            std::vector<bool> hasColor(vertices.size(), false);
            for (size_t fi = 0; fi < faces.size(); ++fi) {
                const Vec3 fn = computeFaceNormal(fi);
                for (uint32_t v : faces[fi].indices) {
                    if (v >= vertices.size()) continue;
                    vertNormals[v] += fn;
                    if (!hasColor[v]) {
                        vertColors[v] = faces[fi].colorRGBA;
                        hasColor[v] = true;
                    }
                }
            }

            // Create slid vertex for each directed edge (selectedV -> neighbor)
            std::map<std::pair<uint32_t, uint32_t>, uint32_t> edgeVert;
            std::map<uint32_t, std::vector<uint32_t>> vertToNewVerts;

            for (const Face& f : faces) {
                const size_t n = f.indices.size();
                if (n < 3) continue;
                for (size_t i = 0; i < n; ++i) {
                    uint32_t v = f.indices[i];
                    if (selSet.count(v) == 0) continue;
                    uint32_t prev = f.indices[(i + n - 1) % n];
                    uint32_t next = f.indices[(i + 1) % n];
                    for (uint32_t nb : {prev, next}) {
                        auto key = std::make_pair(v, nb);
                        if (edgeVert.count(key) > 0) continue;
                        const Vec3 edgeVec = vertices[nb] - vertices[v];
                        const float edgeLen = length(edgeVec);
                        const float step = (edgeLen > kEps) ? std::min(width, maxEdgeFrac * edgeLen) : 0.0f;
                        const Vec3 newPos = (edgeLen > kEps) ? (vertices[v] + (edgeVec / edgeLen) * step) : vertices[v];
                        uint32_t nv = static_cast<uint32_t>(vertices.size());
                        vertices.push_back(newPos);
                        selectedVertices.push_back(false);
                        edgeVert[key] = nv;
                        vertToNewVerts[v].push_back(nv);
                    }
                }
            }

            if (edgeVert.empty()) return false;

            // Replace each selected vertex in every incident face with (edgeVert(v,prev), edgeVert(v,next))
            for (Face& f : faces) {
                const size_t n = f.indices.size();
                if (n < 3) continue;
                std::vector<uint32_t> updated;
                updated.reserve(n + 2);
                for (size_t i = 0; i < n; ++i) {
                    uint32_t v = f.indices[i];
                    if (selSet.count(v) == 0) {
                        updated.push_back(v);
                        continue;
                    }
                    uint32_t prev = f.indices[(i + n - 1) % n];
                    uint32_t next = f.indices[(i + 1) % n];
                    auto itP = edgeVert.find({v, prev});
                    auto itN = edgeVert.find({v, next});
                    if (itP != edgeVert.end()) updated.push_back(itP->second);
                    if (itN != edgeVert.end() && (itP == edgeVert.end() || itN->second != itP->second)) {
                        updated.push_back(itN->second);
                    }
                }
                auto cleaned = sanitizeFaceIndices(updated, vertices.size());
                if (cleaned.size() >= 3) {
                    f.indices = std::move(cleaned);
                }
            }

            // Emit chamfer corner face for each selected vertex with >= 3 distinct slid vertices
            for (const auto& entry : vertToNewVerts) {
                const uint32_t origV = entry.first;
                const auto& clones = entry.second;
                if (clones.size() < 3) continue;

                Vec3 vNorm = vertNormals[origV];
                if (lengthSq(vNorm) <= kEps * kEps) vNorm = {0.0f, 1.0f, 0.0f};
                else vNorm = normalize(vNorm);

                Vec3 refUp = (std::fabs(vNorm.y) < 0.9f) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
                Vec3 basisU = normalize(cross(refUp, vNorm));
                Vec3 basisW = normalize(cross(vNorm, basisU));

                Vec3 centroid{0.0f, 0.0f, 0.0f};
                for (uint32_t cIdx : clones) centroid += vertices[cIdx];
                centroid /= static_cast<float>(clones.size());

                std::vector<std::pair<float, uint32_t>> sorted;
                sorted.reserve(clones.size());
                for (uint32_t cIdx : clones) {
                    const Vec3 rel = vertices[cIdx] - centroid;
                    sorted.push_back({std::atan2(dot(rel, basisW), dot(rel, basisU)), cIdx});
                }
                std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
                    return a.first < b.first;
                });

                std::vector<uint32_t> capIndices;
                capIndices.reserve(sorted.size());
                for (const auto& s : sorted) capIndices.push_back(s.second);

                const Vec3 capN = computeUnnormalizedFaceNormal(vertices, capIndices);
                if (length(capN) <= 1e-7f) continue;
                if (dot(capN, vNorm) < 0.0f) {
                    std::reverse(capIndices.begin(), capIndices.end());
                }

                Face cap;
                cap.indices = std::move(capIndices);
                cap.colorRGBA = vertColors[origV];
                cap.selected = true;
                faces.push_back(std::move(cap));
            }

            std::fill(selectedVertices.begin(), selectedVertices.end(), false);
            compactUnusedVertices();
            ensureSelectionArrays();
            markDirty();
            return true;
        }
    }

    // Case 2: Edge / Face / Object Bevel
    std::set<EdgeKey> candidateEdges;
    if (!selectedEdges.empty() && mode != SelectionMode::FACE && mode != SelectionMode::OBJECT) {
        for (const EdgeKey& e : selectedEdges) {
            if (e.a < vertices.size() && e.b < vertices.size() && e.a != e.b) {
                candidateEdges.insert(e);
            }
        }
    } else if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        using DirectedEdge = std::pair<uint32_t, uint32_t>;
        std::set<DirectedEdge> selDirected;
        for (const Face& f : faces) {
            if (!f.selected || f.indices.size() < 3) continue;
            const size_t n = f.indices.size();
            for (size_t i = 0; i < n; ++i) {
                selDirected.emplace(f.indices[i], f.indices[(i + 1) % n]);
            }
        }
        for (const DirectedEdge& de : selDirected) {
            if (selDirected.count({de.second, de.first}) == 0) {
                candidateEdges.emplace(de.first, de.second);
            }
        }
        if (candidateEdges.empty()) {
            for (const DirectedEdge& de : selDirected) {
                candidateEdges.emplace(de.first, de.second);
            }
        }
    } else if (!selectedEdges.empty()) {
        for (const EdgeKey& e : selectedEdges) {
            if (e.a < vertices.size() && e.b < vertices.size() && e.a != e.b) {
                candidateEdges.insert(e);
            }
        }
    } else if (mode == SelectionMode::OBJECT) {
        for (const EdgeKey& e : getUniqueEdges()) {
            candidateEdges.insert(e);
        }
    }

    if (candidateEdges.empty()) return false;

    // Map each undirected edge -> list of incident face indices
    std::map<EdgeKey, std::vector<size_t>> edgeToFaces;
    for (size_t fi = 0; fi < faces.size(); ++fi) {
        const auto& idx = faces[fi].indices;
        const size_t n = idx.size();
        if (n < 3) continue;
        for (size_t i = 0; i < n; ++i) {
            EdgeKey ek(idx[i], idx[(i + 1) % n]);
            edgeToFaces[ek].push_back(fi);
        }
    }

    // Filter to manifold interior edges (2 incident faces) so open rims never leave orphan clones
    std::set<EdgeKey> targetEdges;
    for (const EdgeKey& e : candidateEdges) {
        auto it = edgeToFaces.find(e);
        if (it != edgeToFaces.end() && it->second.size() == 2) {
            targetEdges.insert(e);
        }
    }
    if (targetEdges.empty()) return false;

    // Snapshot original vertex positions, face centroids & normals before modifying
    const std::vector<Vec3> origVertPos = vertices;
    std::vector<Vec3> faceCentroids(faces.size());
    std::vector<Vec3> faceNormals(faces.size());
    for (size_t fi = 0; fi < faces.size(); ++fi) {
        faceCentroids[fi] = computeFaceCentroid(fi);
        faceNormals[fi] = computeFaceNormal(fi);
    }

    // Track vertices touched by target edges and count beveled edges per vertex
    std::unordered_set<uint32_t> touchedVerts;
    std::map<uint32_t, int> vertBevelDegree;
    for (const EdgeKey& e : targetEdges) {
        touchedVerts.insert(e.a);
        touchedVerts.insert(e.b);
        vertBevelDegree[e.a]++;
        vertBevelDegree[e.b]++;
    }

    // Global Clamp Overlap pass: keep width safely below half of shortest adjacent edge / corner span
    float effectiveWidth = width;
    if (clampOverlap) {
        float maxSafeWidth = width;
        for (const auto& kv : edgeToFaces) {
            const EdgeKey& e = kv.first;
            if (targetEdges.count(e) > 0) continue;
            const bool aTouched = touchedVerts.count(e.a) > 0;
            const bool bTouched = touchedVerts.count(e.b) > 0;
            if (aTouched || bTouched) {
                const float elen = length(origVertPos[e.b] - origVertPos[e.a]);
                if (elen > kEps) {
                    const float frac = (aTouched && bTouched) ? 0.48f : 0.95f;
                    maxSafeWidth = std::min(maxSafeWidth, frac * elen);
                }
            }
        }
        for (size_t fi = 0; fi < faces.size(); ++fi) {
            const auto& idx = faces[fi].indices;
            const size_t n = idx.size();
            if (n < 3) continue;
            for (size_t i = 0; i < n; ++i) {
                const uint32_t v = idx[i];
                const uint32_t prev = idx[(i + n - 1) % n];
                const uint32_t next = idx[(i + 1) % n];
                if (targetEdges.count(EdgeKey(prev, v)) > 0 && targetEdges.count(EdgeKey(v, next)) > 0) {
                    const Vec3 p = origVertPos[v];
                    const Vec3 uPrev = normalize(origVertPos[prev] - p);
                    const Vec3 uNext = normalize(origVertPos[next] - p);
                    const float cosA = std::clamp(dot(uPrev, uNext), -0.995f, 0.995f);
                    const float sinHalf = std::max(std::sqrt((1.0f - cosA) * 0.5f), 0.25f);
                    const float distToCenter = length(faceCentroids[fi] - p);
                    if (distToCenter > kEps) {
                        maxSafeWidth = std::min(maxSafeWidth, 0.48f * distToCenter * sinHalf);
                    }
                }
            }
        }
        effectiveWidth = std::max(std::min(width, maxSafeWidth), 1e-4f);
    }

    // Shared edge-slide cache keyed by directed (v, nonBeveledNeighbor) so adjacent faces
    // share the EXACT SAME vertex index on non-beveled edges -> zero split seams!
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> edgeSlideVert;
    auto getOrCreateEdgeSlide = [&](uint32_t v, uint32_t neighbor) -> uint32_t {
        auto key = std::make_pair(v, neighbor);
        auto it = edgeSlideVert.find(key);
        if (it != edgeSlideVert.end()) {
            return it->second;
        }
        const Vec3 p = origVertPos[v];
        const Vec3 edgeVec = origVertPos[neighbor] - p;
        const float edgeLen = length(edgeVec);
        const float frac = clampOverlap ? ((touchedVerts.count(neighbor) > 0) ? 0.48f : 0.95f) : 0.95f;
        const float step = (edgeLen > kEps) ? std::min(effectiveWidth, frac * edgeLen) : 0.0f;
        const Vec3 newPos = (edgeLen > kEps) ? (p + (edgeVec / edgeLen) * step) : p;
        uint32_t nv = static_cast<uint32_t>(vertices.size());
        vertices.push_back(newPos);
        selectedVertices.push_back(false);
        edgeSlideVert[key] = nv;
        return nv;
    };

    // Clone corners for each face incident to a target edge
    // key: (faceIndex, vertexIndex) -> newVertexIndex
    std::map<std::pair<size_t, uint32_t>, uint32_t> faceVertClone;

    for (size_t fi = 0; fi < faces.size(); ++fi) {
        const auto& idx = faces[fi].indices;
        const size_t n = idx.size();
        if (n < 3) continue;

        bool hasBevelEdge = false;
        for (size_t i = 0; i < n; ++i) {
            if (targetEdges.count(EdgeKey(idx[i], idx[(i + 1) % n]))) {
                hasBevelEdge = true;
                break;
            }
        }
        if (!hasBevelEdge) continue;

        for (size_t i = 0; i < n; ++i) {
            uint32_t v = idx[i];
            if (touchedVerts.count(v) == 0) continue;
            auto key = std::make_pair(fi, v);
            if (faceVertClone.count(key)) continue;

            const uint32_t prev = idx[(i + n - 1) % n];
            const uint32_t next = idx[(i + 1) % n];
            const bool prevBeveled = targetEdges.count(EdgeKey(prev, v)) > 0;
            const bool nextBeveled = targetEdges.count(EdgeKey(v, next)) > 0;

            uint32_t nv = v;
            if (prevBeveled && !nextBeveled) {
                nv = getOrCreateEdgeSlide(v, next);
            } else if (nextBeveled && !prevBeveled) {
                nv = getOrCreateEdgeSlide(v, prev);
            } else if (prevBeveled && nextBeveled) {
                // Exact inward face-plane bisector offset (handles both cubes & N-gon caps)
                const Vec3 p = origVertPos[v];
                const Vec3 uPrev = normalize(origVertPos[prev] - p);
                const Vec3 uNext = normalize(origVertPos[next] - p);
                const Vec3 toCenter = faceCentroids[fi] - p;
                const float distToCenter = length(toCenter);

                Vec3 bis = uPrev + uNext;
                Vec3 newPos = p;
                if (length(bis) > kEps && dot(bis, toCenter) > 0.0f) {
                    const Vec3 bisDir = normalize(bis);
                    const float cosA = std::clamp(dot(uPrev, uNext), -0.995f, 0.995f);
                    const float sinHalf = std::max(std::sqrt((1.0f - cosA) * 0.5f), 0.25f);
                    float d = effectiveWidth / sinHalf;
                    if (clampOverlap && distToCenter > kEps) {
                        d = std::min(d, 0.48f * distToCenter);
                    }
                    newPos = p + bisDir * d;
                } else if (distToCenter > kEps) {
                    const float d = clampOverlap ? std::min(effectiveWidth, 0.48f * distToCenter) : effectiveWidth;
                    newPos = p + (toCenter / distToCenter) * d;
                }

                nv = static_cast<uint32_t>(vertices.size());
                vertices.push_back(newPos);
                selectedVertices.push_back(false);
            } else {
                // Vertex touched only by another face's beveled edge -> keep original index
                continue;
            }

            faceVertClone[key] = nv;
        }
    }

    if (faceVertClone.empty()) return false;

    // Collect unique clones per original vertex
    std::map<uint32_t, std::vector<uint32_t>> origToClones;
    for (const auto& entry : faceVertClone) {
        auto& vec = origToClones[entry.first.second];
        if (std::find(vec.begin(), vec.end(), entry.second) == vec.end()) {
            vec.push_back(entry.second);
        }
    }

    // Rational quadratic Bezier helper for rounded circular/superellipse bevel profile
    auto evalRationalQuadBezier = [](const Vec3& A0, const Vec3& C, const Vec3& A1, float t, float prof) -> Vec3 {
        const Vec3 d0 = A0 - C;
        const Vec3 d1 = A1 - C;
        const float l0 = length(d0);
        const float l1 = length(d1);
        if (l0 < kEps || l1 < kEps) {
            return A0 * (1.0f - t) + A1 * t;
        }
        const Vec3 u0 = d0 / l0;
        const Vec3 u1 = d1 / l1;
        const float wCirc = std::sqrt(std::max(0.5f * (1.0f - dot(u0, u1)), 0.05f));
        float w = wCirc;
        if (prof < 0.5f) {
            w = wCirc * (prof / 0.5f);
        } else if (prof > 0.5f) {
            const float f = (prof - 0.5f) / 0.5f;
            w = wCirc + f * (4.0f - wCirc);
        }
        const float omt = 1.0f - t;
        const float b0 = omt * omt;
        const float b1 = 2.0f * t * omt * w;
        const float b2 = t * t;
        const float denom = b0 + b1 + b2;
        if (denom < kEps) return A0 * omt + A1 * t;
        return (A0 * b0 + C * b1 + A1 * b2) / denom;
    };

    // 3-point Quadratic Lagrange interpolation through (A0, C, A1) — preserves curvature on smooth loops
    auto evalQuadLagrange = [](const Vec3& A0, const Vec3& C, const Vec3& A1, float t) -> Vec3 {
        const float w0 = (1.0f - t) * (1.0f - 2.0f * t);
        const float w1 = 4.0f * t * (1.0f - t);
        const float w2 = t * (2.0f * t - 1.0f);
        return A0 * w0 + C * w1 + A1 * w2;
    };

    // Shared arc vertex map keyed by EdgeKey(c0, c1) -> ordered [vFirst, m_1, ..., m_{S-1}, vLast]
    std::map<EdgeKey, std::vector<uint32_t>> sharedArcMap;
    auto lookupArcOrdered = [&](uint32_t cStart, uint32_t cEnd, std::vector<uint32_t>& out) -> bool {
        auto it = sharedArcMap.find(EdgeKey(cStart, cEnd));
        if (it == sharedArcMap.end()) return false;
        out = it->second;
        if (out.front() != cStart) {
            std::reverse(out.begin(), out.end());
        }
        return true;
    };
    auto getOrCreateArc = [&](uint32_t origV, uint32_t cStart, uint32_t cEnd, const Vec3& edgeDir, bool isMiterCorner, bool smoothSurfaceLoop) -> std::vector<uint32_t> {
        std::vector<uint32_t> existing;
        if (lookupArcOrdered(cStart, cEnd, existing)) {
            return existing;
        }
        std::vector<uint32_t> arc;
        arc.reserve(static_cast<size_t>(segments + 1));
        arc.push_back(cStart);
        if (segments > 1 && cStart != cEnd) {
            const Vec3 A0 = vertices[cStart];
            const Vec3 A1 = vertices[cEnd];
            Vec3 C = origVertPos[origV];
            if (!isMiterCorner) {
                const Vec3 mid = (A0 + A1) * 0.5f;
                C = origVertPos[origV] - edgeDir * dot(origVertPos[origV] - mid, edgeDir);
            }
            for (int s = 1; s < segments; ++s) {
                const float t = static_cast<float>(s) / static_cast<float>(segments);
                const Vec3 pos = smoothSurfaceLoop
                    ? evalQuadLagrange(A0, C, A1, t)
                    : evalRationalQuadBezier(A0, C, A1, t, profile);
                const uint32_t nv = static_cast<uint32_t>(vertices.size());
                vertices.push_back(pos);
                selectedVertices.push_back(false);
                arc.push_back(nv);
            }
        }
        arc.push_back(cEnd);
        sharedArcMap[EdgeKey(cStart, cEnd)] = arc;
        return arc;
    };

    std::vector<Face> newBevelFaces;
    std::set<EdgeKey> newStripEdges;

    // For each bevel edge shared by 2 faces, build `segments` bevel quads along rounded arcs
    for (const EdgeKey& ek : targetEdges) {
        auto it = edgeToFaces.find(ek);
        if (it == edgeToFaces.end() || it->second.size() != 2) continue;

        size_t f0 = it->second[0];
        size_t f1 = it->second[1];

        auto it0a = faceVertClone.find({f0, ek.a});
        auto it0b = faceVertClone.find({f0, ek.b});
        auto it1a = faceVertClone.find({f1, ek.a});
        auto it1b = faceVertClone.find({f1, ek.b});
        if (it0a == faceVertClone.end() || it0b == faceVertClone.end() ||
            it1a == faceVertClone.end() || it1b == faceVertClone.end()) {
            continue;
        }

        const uint32_t v0a = it0a->second;
        const uint32_t v0b = it0b->second;
        const uint32_t v1a = it1a->second;
        const uint32_t v1b = it1b->second;
        if (v0a == v0b || v1a == v1b) continue;

        Vec3 edgeDir = origVertPos[ek.b] - origVertPos[ek.a];
        const float elen = length(edgeDir);
        edgeDir = (elen > kEps) ? (edgeDir / elen) : Vec3{1.0f, 0.0f, 0.0f};

        const bool miterA = (origToClones[ek.a].size() == 2 && vertBevelDegree[ek.a] >= 2);
        const bool miterB = (origToClones[ek.b].size() == 2 && vertBevelDegree[ek.b] >= 2);
        const bool smoothSurfaceLoop = (dot(faceNormals[f0], faceNormals[f1]) >= 0.75f);

        const std::vector<uint32_t> arcA = getOrCreateArc(ek.a, v0a, v1a, edgeDir, miterA, smoothSurfaceLoop);
        const std::vector<uint32_t> arcB = getOrCreateArc(ek.b, v0b, v1b, edgeDir, miterB, smoothSurfaceLoop);
        if (arcA.size() != arcB.size() || arcA.size() < 2) continue;

        for (size_t s = 0; s < arcA.size(); ++s) {
            if (arcA[s] != arcB[s]) {
                newStripEdges.emplace(arcA[s], arcB[s]);
            }
        }

        const Vec3 avgN = faceNormals[f0] + faceNormals[f1];
        for (size_t s = 0; s + 1 < arcA.size(); ++s) {
            std::vector<uint32_t> qIdx = {arcA[s], arcB[s], arcB[s + 1], arcA[s + 1]};
            qIdx = sanitizeFaceIndices(qIdx, vertices.size());
            if (qIdx.size() < 3 || countUnique(qIdx) < 3) continue;

            const Vec3 qN = computeUnnormalizedFaceNormal(vertices, qIdx);
            if (length(qN) <= 1e-7f) continue;

            Face q;
            q.indices = std::move(qIdx);
            if (dot(qN, avgN) < 0.0f) {
                std::reverse(q.indices.begin(), q.indices.end());
            }
            q.colorRGBA = faces[f0].colorRGBA;
            q.selected = true;
            newBevelFaces.push_back(std::move(q));
        }
    }

    // Remember original vertex normals and colors for corner capping
    std::map<uint32_t, Vec3> origVertNormals;
    std::map<uint32_t, uint32_t> origVertColors;
    for (size_t fi = 0; fi < faces.size(); ++fi) {
        for (uint32_t v : faces[fi].indices) {
            if (touchedVerts.count(v) == 0) continue;
            origVertNormals[v] += faceNormals[fi];
            if (origVertColors.count(v) == 0) {
                origVertColors[v] = faces[fi].colorRGBA;
            }
        }
    }

    // Update cloned faces to use their new/shared vertices
    for (size_t fi = 0; fi < faces.size(); ++fi) {
        Face& f = faces[fi];
        for (uint32_t& v : f.indices) {
            auto it = faceVertClone.find({fi, v});
            if (it != faceVertClone.end()) {
                v = it->second;
            }
        }
    }

    // Helper to orient and append a face safely
    auto emitOrientedFace = [&](std::vector<uint32_t> idx, const Vec3& targetN, uint32_t color) {
        idx = sanitizeFaceIndices(idx, vertices.size());
        if (idx.size() < 3 || countUnique(idx) < 3) return;
        const Vec3 fn = computeUnnormalizedFaceNormal(vertices, idx);
        if (length(fn) <= 1e-8f) return;
        if (dot(fn, targetN) < 0.0f) {
            std::reverse(idx.begin(), idx.end());
        }
        Face nf;
        nf.indices = std::move(idx);
        nf.colorRGBA = color;
        nf.selected = true;
        newBevelFaces.push_back(std::move(nf));
    };

    // Emit watertight corner cap (N-gon for segments==1; smooth Coons patch / grid / fan for segments>1)
    for (const auto& entry : origToClones) {
        const uint32_t origV = entry.first;
        const auto& clones = entry.second;
        if (clones.size() < 3) continue;

        Vec3 vNorm = origVertNormals[origV];
        if (lengthSq(vNorm) <= kEps * kEps) vNorm = {0.0f, 1.0f, 0.0f};
        else vNorm = normalize(vNorm);

        const uint32_t capColor = (origVertColors.count(origV) > 0) ? origVertColors[origV] : kDefaultClayColorRGBA;

        Vec3 refUp = (std::fabs(vNorm.y) < 0.9f) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
        Vec3 basisU = normalize(cross(refUp, vNorm));
        Vec3 basisW = normalize(cross(vNorm, basisU));

        Vec3 centroid{0.0f, 0.0f, 0.0f};
        for (uint32_t cIdx : clones) centroid += vertices[cIdx];
        centroid /= static_cast<float>(clones.size());

        std::vector<std::pair<float, uint32_t>> sortedClones;
        sortedClones.reserve(clones.size());
        for (uint32_t cIdx : clones) {
            const Vec3 rel = vertices[cIdx] - centroid;
            sortedClones.push_back({std::atan2(dot(rel, basisW), dot(rel, basisU)), cIdx});
        }
        std::sort(sortedClones.begin(), sortedClones.end(), [](const auto& a, const auto& b) {
            return a.first < b.first;
        });

        const size_t K = sortedClones.size();
        std::vector<uint32_t> corners(K);
        for (size_t i = 0; i < K; ++i) corners[i] = sortedClones[i].second;

        if (segments == 1) {
            emitOrientedFace(corners, vNorm, capColor);
            continue;
        }

        // Check if every cyclic corner edge has a segments-step arc in sharedArcMap
        bool allHaveArcs = true;
        std::vector<std::vector<uint32_t>> sideArcs(K);
        for (size_t i = 0; i < K; ++i) {
            if (!lookupArcOrdered(corners[i], corners[(i + 1) % K], sideArcs[i]) ||
                static_cast<int>(sideArcs[i].size()) != segments + 1) {
                allHaveArcs = false;
            }
        }

        if (allHaveArcs && K == 3) {
            // Exact Triangular Coons Patch (zero T-junctions on 3-way cube/box corners!)
            const int S = segments;
            const auto& E01 = sideArcs[0]; // C0 -> C1
            const auto& E12 = sideArcs[1]; // C1 -> C2
            const auto& E20 = sideArcs[2]; // C2 -> C0

            const Vec3 P0 = vertices[corners[0]];
            const Vec3 P1 = vertices[corners[1]];
            const Vec3 P2 = vertices[corners[2]];

            auto samplePolyline = [&](const std::vector<uint32_t>& arc, float t) -> Vec3 {
                t = std::clamp(t, 0.0f, 1.0f);
                const float f = t * static_cast<float>(S);
                int idx0 = std::clamp(static_cast<int>(std::floor(f)), 0, S - 1);
                float frac = f - static_cast<float>(idx0);
                return vertices[arc[idx0]] * (1.0f - frac) + vertices[arc[idx0 + 1]] * frac;
            };

            // grid[b][c] where a = S - b - c >= 0
            std::vector<std::vector<uint32_t>> grid(static_cast<size_t>(S + 1));
            for (int b = 0; b <= S; ++b) {
                grid[b].resize(static_cast<size_t>(S - b + 1), 0);
                for (int c = 0; c <= S - b; ++c) {
                    const int a = S - b - c;
                    if (c == 0) {
                        grid[b][c] = E01[b];
                    } else if (a == 0) {
                        grid[b][c] = E12[c];
                    } else if (b == 0) {
                        grid[b][c] = E20[a];
                    } else {
                        const float u = static_cast<float>(a) / static_cast<float>(S);
                        const float v = static_cast<float>(b) / static_cast<float>(S);
                        const float w = static_cast<float>(c) / static_cast<float>(S);

                        const float uv = u + v;
                        const float vw = v + w;
                        const float wu = w + u;

                        const Vec3 D01 = samplePolyline(E01, v / uv) - (P0 * (u / uv) + P1 * (v / uv));
                        const Vec3 D12 = samplePolyline(E12, w / vw) - (P1 * (v / vw) + P2 * (w / vw));
                        const Vec3 D20 = samplePolyline(E20, u / wu) - (P2 * (w / wu) + P0 * (u / wu));

                        const float sumProd = u * v + v * w + w * u + kEps;
                        const float w01 = 0.77f * uv + 0.23f * ((u * v) / sumProd);
                        const float w12 = 0.77f * vw + 0.23f * ((v * w) / sumProd);
                        const float w20 = 0.77f * wu + 0.23f * ((w * u) / sumProd);

                        const Vec3 pos = (P0 * u + P1 * v + P2 * w) + (D01 * w01 + D12 * w12 + D20 * w20);
                        const uint32_t nv = static_cast<uint32_t>(vertices.size());
                        vertices.push_back(pos);
                        selectedVertices.push_back(false);
                        grid[b][c] = nv;
                    }
                }
            }

            for (int b = 0; b < S; ++b) {
                for (int c = 0; c < S - b; ++c) {
                    emitOrientedFace({grid[b][c], grid[b + 1][c], grid[b][c + 1]}, vNorm, capColor);
                    if (c + 1 < S - b) {
                        emitOrientedFace({grid[b + 1][c], grid[b + 1][c + 1], grid[b][c + 1]}, vNorm, capColor);
                    }
                }
            }
            continue;
        }

        if (allHaveArcs && K == 4) {
            // Exact Bilinear Coons Quad Grid for 4-way rounded corners
            const int S = segments;
            const auto& bottom = sideArcs[0]; // C0 -> C1
            const auto& right  = sideArcs[1]; // C1 -> C2
            const auto& top    = sideArcs[2]; // C2 -> C3 (reversed: top[S - i])
            const auto& left   = sideArcs[3]; // C3 -> C0 (reversed: left[S - j])

            const Vec3 P00 = vertices[corners[0]];
            const Vec3 P10 = vertices[corners[1]];
            const Vec3 P11 = vertices[corners[2]];
            const Vec3 P01 = vertices[corners[3]];

            std::vector<std::vector<uint32_t>> grid(static_cast<size_t>(S + 1), std::vector<uint32_t>(static_cast<size_t>(S + 1), 0));
            for (int j = 0; j <= S; ++j) {
                const float v = static_cast<float>(j) / static_cast<float>(S);
                for (int i = 0; i <= S; ++i) {
                    if (j == 0) grid[j][i] = bottom[i];
                    else if (j == S) grid[j][i] = top[S - i];
                    else if (i == 0) grid[j][i] = left[S - j];
                    else if (i == S) grid[j][i] = right[j];
                    else {
                        const float u = static_cast<float>(i) / static_cast<float>(S);
                        const Vec3 Lc = vertices[left[S - j]] * (1.0f - u) + vertices[right[j]] * u;
                        const Vec3 Lr = vertices[bottom[i]] * (1.0f - v) + vertices[top[S - i]] * v;
                        const Vec3 B = P00 * ((1.0f - u) * (1.0f - v))
                                     + P10 * (u * (1.0f - v))
                                     + P11 * (u * v)
                                     + P01 * ((1.0f - u) * v);
                        const uint32_t nv = static_cast<uint32_t>(vertices.size());
                        vertices.push_back(Lc + Lr - B);
                        selectedVertices.push_back(false);
                        grid[j][i] = nv;
                    }
                }
            }
            for (int j = 0; j < S; ++j) {
                for (int i = 0; i < S; ++i) {
                    emitOrientedFace({grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]}, vNorm, capColor);
                }
            }
            continue;
        }

        // General K >= 3 or mixed bevel/non-bevel corner: expand arcs into cyclic ring
        std::vector<uint32_t> cornerRing;
        for (size_t i = 0; i < K; ++i) {
            std::vector<uint32_t> arc;
            if (lookupArcOrdered(corners[i], corners[(i + 1) % K], arc) && arc.size() >= 2) {
                for (size_t s = 0; s + 1 < arc.size(); ++s) {
                    cornerRing.push_back(arc[s]);
                }
            } else {
                cornerRing.push_back(corners[i]);
            }
        }
        cornerRing = sanitizeFaceIndices(cornerRing, vertices.size());
        if (cornerRing.size() < 3) continue;
        if (cornerRing.size() <= 4) {
            emitOrientedFace(cornerRing, vNorm, capColor);
        } else {
            Vec3 ringC{0.0f, 0.0f, 0.0f};
            for (uint32_t rv : cornerRing) ringC += vertices[rv];
            ringC /= static_cast<float>(cornerRing.size());
            // Nudge center smoothly toward original vertex along normal without overshooting
            const float projOut = dot(origVertPos[origV] - ringC, vNorm);
            if (projOut > 0.0f) {
                ringC += vNorm * (projOut * 0.45f);
            }
            const uint32_t vCenter = static_cast<uint32_t>(vertices.size());
            vertices.push_back(ringC);
            selectedVertices.push_back(false);
            const size_t M = cornerRing.size();
            for (size_t i = 0; i < M; ++i) {
                emitOrientedFace({vCenter, cornerRing[i], cornerRing[(i + 1) % M]}, vNorm, capColor);
            }
        }
    }

    // Seal non-cloned faces sharing a touched vertex cleanly (expanding sharedArcMap to avoid T-junctions!)
    std::unordered_set<size_t> clonedFaceSet;
    for (const auto& entry : faceVertClone) {
        clonedFaceSet.insert(entry.first.first);
    }

    for (size_t fi = 0; fi < faces.size(); ++fi) {
        if (clonedFaceSet.count(fi)) continue;
        Face& f = faces[fi];
        const size_t n = f.indices.size();
        if (n < 3) continue;

        bool touched = false;
        for (uint32_t v : f.indices) {
            if (origToClones.count(v)) {
                touched = true;
                break;
            }
        }
        if (!touched) continue;

        std::vector<uint32_t> updated;
        updated.reserve(n + static_cast<size_t>(segments * 2));
        for (size_t i = 0; i < n; ++i) {
            uint32_t prev = f.indices[(i + n - 1) % n];
            uint32_t curr = f.indices[i];
            uint32_t next = f.indices[(i + 1) % n];

            auto itClones = origToClones.find(curr);
            if (itClones == origToClones.end()) {
                updated.push_back(curr);
                continue;
            }

            auto findSharedClone = [&](uint32_t neighbor) -> uint32_t {
                EdgeKey ek(curr, neighbor);
                auto itF = edgeToFaces.find(ek);
                if (itF == edgeToFaces.end()) return curr;
                for (size_t otherF : itF->second) {
                    if (otherF == fi) continue;
                    auto itC = faceVertClone.find({otherF, curr});
                    if (itC != faceVertClone.end()) return itC->second;
                }
                return curr;
            };

            uint32_t cPrev = findSharedClone(prev);
            uint32_t cNext = findSharedClone(next);

            if (cPrev == curr && cNext == curr) {
                updated.push_back(curr);
            } else if (cPrev == cNext) {
                updated.push_back(cPrev);
            } else if (cPrev != curr && cNext != curr) {
                std::vector<uint32_t> arc;
                if (lookupArcOrdered(cPrev, cNext, arc) && arc.size() >= 2) {
                    for (uint32_t av : arc) updated.push_back(av);
                } else {
                    updated.push_back(cPrev);
                    updated.push_back(cNext);
                }
            } else {
                if (cPrev != curr) updated.push_back(cPrev);
                if (cNext != curr && cNext != cPrev) updated.push_back(cNext);
                if (updated.empty()) updated.push_back(curr);
            }
        }

        auto cleaned = sanitizeFaceIndices(updated, vertices.size());
        if (cleaned.size() >= 3) {
            f.indices = std::move(cleaned);
        }
    }

    for (Face& bf : newBevelFaces) {
        faces.push_back(std::move(bf));
    }

    // Drop any degenerate faces
    faces.erase(
        std::remove_if(faces.begin(), faces.end(), [this](const Face& f) {
            return f.indices.size() < 3 || countUnique(sanitizeFaceIndices(f.indices, vertices.size())) < 3;
        }),
        faces.end()
    );

    if (mode == SelectionMode::EDGE) {
        selectedEdges = std::move(newStripEdges);
    } else {
        selectedEdges.clear();
    }
    compactUnusedVertices();
    ensureSelectionArrays();
    markDirty();
    return true;
}

bool EditableMesh::subdivideSelectedFaces(int cuts, float smoothness) {
    ensureSelectionArrays();
    if (faces.empty()) return false;

    cuts = std::clamp(cuts, 1, 6);
    smoothness = std::clamp(smoothness, 0.0f, 1.0f);
    const int N = cuts + 1;

    std::vector<bool> target(faces.size(), false);
    bool anySelected = false;
    for (size_t i = 0; i < faces.size(); ++i) {
        if (faces[i].selected && faces[i].indices.size() >= 3) {
            target[i] = true;
            anySelected = true;
        }
    }
    if (!anySelected) {
        for (size_t i = 0; i < faces.size(); ++i) {
            if (faces[i].indices.size() >= 3) {
                target[i] = true;
                anySelected = true;
            }
        }
    }
    if (!anySelected) return false;

    const std::vector<Vec3> origVerts = vertices;
    const std::vector<Vec3> origNormals = (smoothness > 1e-4f) ? computeVertexNormals() : std::vector<Vec3>{};

    // Maps normalized EdgeKey(a, b) -> interior vertex indices ordered from ek.a to ek.b (size == cuts)
    std::map<EdgeKey, std::vector<uint32_t>> edgeSplits;
    auto evalEdgePoint = [&](uint32_t a, uint32_t b, float t) -> Vec3 {
        const Vec3& pA = origVerts[a];
        const Vec3& pB = origVerts[b];
        const Vec3 lin = pA * (1.0f - t) + pB * t;
        if (smoothness <= 1e-4f || a >= origNormals.size() || b >= origNormals.size()) {
            return lin;
        }
        const Vec3& nA = origNormals[a];
        const Vec3& nB = origNormals[b];
        const Vec3 d = pB - pA;
        const Vec3 d3 = d * (1.0f / 3.0f);
        const Vec3 q0 = pA + d3 - nA * dot(d3, nA);
        const Vec3 q1 = pB - d3 - nB * dot(-d3, nB);
        const float u = 1.0f - t;
        const Vec3 bez = pA * (u * u * u)
            + q0 * (3.0f * u * u * t)
            + q1 * (3.0f * u * t * t)
            + pB * (t * t * t);
        return lin * (1.0f - smoothness) + bez * smoothness;
    };

    auto getEdgeChain = [&](uint32_t a, uint32_t b) -> std::vector<uint32_t> {
        EdgeKey ek(a, b);
        auto it = edgeSplits.find(ek);
        if (it == edgeSplits.end()) {
            std::vector<uint32_t> mids;
            mids.reserve(static_cast<size_t>(cuts));
            for (int k = 1; k <= cuts; ++k) {
                float t = static_cast<float>(k) / static_cast<float>(N);
                Vec3 pos = evalEdgePoint(ek.a, ek.b, t);
                uint32_t idx = static_cast<uint32_t>(vertices.size());
                vertices.push_back(pos);
                selectedVertices.push_back(false);
                mids.push_back(idx);
            }
            it = edgeSplits.emplace(ek, std::move(mids)).first;
        }
        std::vector<uint32_t> chain;
        chain.reserve(static_cast<size_t>(cuts));
        if (a == ek.a) {
            chain = it->second;
        } else {
            chain.assign(it->second.rbegin(), it->second.rend());
        }
        return chain;
    };

    // Snapshot original faces before replacing
    const std::vector<Face> oldFaces = faces;
    std::vector<Face> newFaces;
    newFaces.reserve(oldFaces.size() * static_cast<size_t>(N * N));

    // Subdivide target faces
    for (size_t fi = 0; fi < oldFaces.size(); ++fi) {
        if (!target[fi]) continue;
        const Face& f = oldFaces[fi];
        const size_t n = f.indices.size();

        if (n == 4) {
            const uint32_t v0 = f.indices[0];
            const uint32_t v1 = f.indices[1];
            const uint32_t v2 = f.indices[2];
            const uint32_t v3 = f.indices[3];

            const auto botChain = getEdgeChain(v0, v1); // u: 0 -> 1, v = 0
            const auto rightChain = getEdgeChain(v1, v2); // u = 1, v: 0 -> 1
            const auto topChain = getEdgeChain(v3, v2); // u: 0 -> 1, v = 1
            const auto leftChain = getEdgeChain(v0, v3); // u = 0, v: 0 -> 1

            std::vector<std::vector<uint32_t>> grid(
                static_cast<size_t>(N + 1),
                std::vector<uint32_t>(static_cast<size_t>(N + 1), 0)
            );
            grid[0][0] = v0;
            grid[static_cast<size_t>(N)][0] = v1;
            grid[static_cast<size_t>(N)][static_cast<size_t>(N)] = v2;
            grid[0][static_cast<size_t>(N)] = v3;

            for (int k = 1; k <= cuts; ++k) {
                grid[static_cast<size_t>(k)][0] = botChain[static_cast<size_t>(k - 1)];
                grid[static_cast<size_t>(k)][static_cast<size_t>(N)] = topChain[static_cast<size_t>(k - 1)];
                grid[0][static_cast<size_t>(k)] = leftChain[static_cast<size_t>(k - 1)];
                grid[static_cast<size_t>(N)][static_cast<size_t>(k)] = rightChain[static_cast<size_t>(k - 1)];
            }

            const Vec3 p0 = origVerts[v0];
            const Vec3 p1 = origVerts[v1];
            const Vec3 p2 = origVerts[v2];
            const Vec3 p3 = origVerts[v3];

            for (int iu = 1; iu <= cuts; ++iu) {
                const float u = static_cast<float>(iu) / static_cast<float>(N);
                const Vec3& bPt = vertices[grid[static_cast<size_t>(iu)][0]];
                const Vec3& tPt = vertices[grid[static_cast<size_t>(iu)][static_cast<size_t>(N)]];
                for (int iv = 1; iv <= cuts; ++iv) {
                    const float v = static_cast<float>(iv) / static_cast<float>(N);
                    const Vec3 bilin = p0 * ((1.0f - u) * (1.0f - v))
                        + p1 * (u * (1.0f - v))
                        + p2 * (u * v)
                        + p3 * ((1.0f - u) * v);
                    Vec3 pos = bilin;
                    if (smoothness > 1e-4f) {
                        const Vec3& lPt = vertices[grid[0][static_cast<size_t>(iv)]];
                        const Vec3& rPt = vertices[grid[static_cast<size_t>(N)][static_cast<size_t>(iv)]];
                        const Vec3 coons = bPt * (1.0f - v) + tPt * v + lPt * (1.0f - u) + rPt * u - bilin;
                        pos = bilin * (1.0f - smoothness) + coons * smoothness;
                    }
                    uint32_t idx = static_cast<uint32_t>(vertices.size());
                    vertices.push_back(pos);
                    selectedVertices.push_back(false);
                    grid[static_cast<size_t>(iu)][static_cast<size_t>(iv)] = idx;
                }
            }

            for (int iu = 0; iu < N; ++iu) {
                for (int iv = 0; iv < N; ++iv) {
                    Face q;
                    q.indices = {
                        grid[static_cast<size_t>(iu)][static_cast<size_t>(iv)],
                        grid[static_cast<size_t>(iu + 1)][static_cast<size_t>(iv)],
                        grid[static_cast<size_t>(iu + 1)][static_cast<size_t>(iv + 1)],
                        grid[static_cast<size_t>(iu)][static_cast<size_t>(iv + 1)]
                    };
                    q.colorRGBA = f.colorRGBA;
                    q.selected = f.selected;
                    newFaces.push_back(std::move(q));
                }
            }
        } else {
            // Non-quad (triangle or N-gon): split each edge into N segments and fan around center
            Vec3 centerPos{0.0f, 0.0f, 0.0f};
            for (uint32_t vi : f.indices) centerPos += origVerts[vi];
            centerPos /= static_cast<float>(n);

            if (smoothness > 1e-4f) {
                Vec3 smoothCenter{0.0f, 0.0f, 0.0f};
                size_t cnt = 0;
                for (size_t i = 0; i < n; ++i) {
                    uint32_t a = f.indices[i];
                    uint32_t b = f.indices[(i + 1) % n];
                    auto ch = getEdgeChain(a, b);
                    for (uint32_t m : ch) {
                        smoothCenter += vertices[m];
                        ++cnt;
                    }
                }
                if (cnt > 0) {
                    smoothCenter /= static_cast<float>(cnt);
                    centerPos = centerPos * (1.0f - smoothness) + smoothCenter * smoothness;
                }
            }

            const uint32_t centerIdx = static_cast<uint32_t>(vertices.size());
            vertices.push_back(centerPos);
            selectedVertices.push_back(false);

            std::vector<uint32_t> ring;
            ring.reserve(n * static_cast<size_t>(N));
            for (size_t i = 0; i < n; ++i) {
                uint32_t a = f.indices[i];
                uint32_t b = f.indices[(i + 1) % n];
                ring.push_back(a);
                auto ch = getEdgeChain(a, b);
                for (uint32_t m : ch) ring.push_back(m);
            }

            if (cuts == 1) {
                // Keep exact classic 1-cut quad fan behavior
                for (size_t i = 0; i < n; ++i) {
                    uint32_t currV = ring[i * 2];
                    uint32_t currMid = ring[i * 2 + 1];
                    uint32_t prevMid = ring[((i + n - 1) % n) * 2 + 1];
                    Face q;
                    q.indices = {currV, currMid, centerIdx, prevMid};
                    q.colorRGBA = f.colorRGBA;
                    q.selected = f.selected;
                    newFaces.push_back(std::move(q));
                }
            } else {
                const size_t rCount = ring.size();
                for (size_t i = 0; i < rCount; ++i) {
                    Face tri;
                    tri.indices = {ring[i], ring[(i + 1) % rCount], centerIdx};
                    tri.colorRGBA = f.colorRGBA;
                    tri.selected = f.selected;
                    newFaces.push_back(std::move(tri));
                }
            }
        }
    }

    // Keep non-target faces intact, inserting intermediate vertices on shared edges to avoid T-junctions
    for (size_t fi = 0; fi < oldFaces.size(); ++fi) {
        if (target[fi]) continue;
        const Face& f = oldFaces[fi];
        const size_t n = f.indices.size();
        std::vector<uint32_t> updated;
        updated.reserve(n * static_cast<size_t>(N));
        for (size_t i = 0; i < n; ++i) {
            uint32_t a = f.indices[i];
            uint32_t b = f.indices[(i + 1) % n];
            updated.push_back(a);
            EdgeKey ek(a, b);
            auto it = edgeSplits.find(ek);
            if (it != edgeSplits.end()) {
                if (a == ek.a) {
                    for (uint32_t m : it->second) updated.push_back(m);
                } else {
                    for (auto rit = it->second.rbegin(); rit != it->second.rend(); ++rit) {
                        updated.push_back(*rit);
                    }
                }
            }
        }
        Face nf;
        nf.indices = std::move(updated);
        nf.colorRGBA = f.colorRGBA;
        nf.selected = false;
        newFaces.push_back(std::move(nf));
    }

    faces = std::move(newFaces);
    selectedEdges.clear();
    ensureSelectionArrays();
    markDirty();
    return true;
}

bool EditableMesh::toSphereSelected(float factor, SelectionMode mode) {
    ensureSelectionArrays();
    if (vertices.size() < 3) return false;

    std::vector<uint32_t> targets = (mode == SelectionMode::OBJECT)
        ? std::vector<uint32_t>{}
        : getSelectedVertexIndices(mode);
    if (targets.empty()) {
        targets.reserve(vertices.size());
        for (uint32_t i = 0; i < static_cast<uint32_t>(vertices.size()); ++i) {
            targets.push_back(i);
        }
    }
    if (targets.size() < 3) return false;

    Vec3 center{0.0f, 0.0f, 0.0f};
    for (uint32_t vi : targets) center += vertices[vi];
    center /= static_cast<float>(targets.size());

    float avgRadius = 0.0f;
    for (uint32_t vi : targets) avgRadius += length(vertices[vi] - center);
    avgRadius /= static_cast<float>(targets.size());
    if (avgRadius <= kEps) return false;

    const float t = std::clamp(factor, 0.0f, 1.0f);
    for (uint32_t vi : targets) {
        const Vec3 dir = vertices[vi] - center;
        const float lSq = lengthSq(dir);
        if (lSq <= kEps * kEps) continue;
        const Vec3 targetPos = center + (dir * (avgRadius / std::sqrt(lSq)));
        vertices[vi] = vertices[vi] * (1.0f - t) + targetPos * t;
    }

    markDirty();
    return true;
}

bool EditableMesh::smoothSelected(float factor, int iterations, SelectionMode mode) {
    ensureSelectionArrays();
    const size_t vCount = vertices.size();
    if (vCount < 3 || faces.empty()) return false;

    std::vector<uint32_t> targets = (mode == SelectionMode::OBJECT)
        ? std::vector<uint32_t>{}
        : getSelectedVertexIndices(mode);
    std::vector<bool> isTarget(vCount, false);
    if (targets.empty()) {
        std::fill(isTarget.begin(), isTarget.end(), true);
    } else {
        for (uint32_t vi : targets) {
            if (vi < vCount) isTarget[vi] = true;
        }
    }

    std::vector<std::unordered_set<uint32_t>> adjSets(vCount);
    for (const Face& f : faces) {
        const size_t n = f.indices.size();
        if (n < 2) continue;
        for (size_t i = 0; i < n; ++i) {
            uint32_t a = f.indices[i];
            uint32_t b = f.indices[(i + 1) % n];
            if (a < vCount && b < vCount && a != b) {
                adjSets[a].insert(b);
                adjSets[b].insert(a);
            }
        }
    }

    std::vector<std::vector<uint32_t>> adj(vCount);
    for (size_t i = 0; i < vCount; ++i) {
        adj[i].assign(adjSets[i].begin(), adjSets[i].end());
    }

    const float t = std::clamp(factor, 0.0f, 1.0f);
    const int iters = std::clamp(iterations, 1, 10);
    std::vector<Vec3> nextPos = vertices;

    for (int it = 0; it < iters; ++it) {
        for (size_t i = 0; i < vCount; ++i) {
            if (!isTarget[i] || adj[i].empty()) {
                nextPos[i] = vertices[i];
                continue;
            }
            Vec3 avg{0.0f, 0.0f, 0.0f};
            for (uint32_t nb : adj[i]) avg += vertices[nb];
            avg /= static_cast<float>(adj[i].size());
            nextPos[i] = vertices[i] * (1.0f - t) + avg * t;
        }
        vertices = nextPos;
    }

    markDirty();
    return true;
}

bool EditableMesh::decimate(float ratio) {
    ensureSelectionArrays();
    if (vertices.size() < 4 || faces.empty()) return false;
    ratio = std::clamp(ratio, 0.05f, 1.0f);
    if (ratio >= 0.999f) return false;

    struct WorkTri {
        uint32_t v[3] = {0, 0, 0};
        uint32_t colorRGBA = kDefaultClayColorRGBA;
        bool alive = true;
    };

    struct SymMat4 {
        double m[10] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        // Layout: [a00, a01, a02, a03, a11, a12, a13, a22, a23, a33]
        void addPlane(double a, double b, double c, double d, double weight = 1.0) {
            m[0] += a * a * weight;
            m[1] += a * b * weight;
            m[2] += a * c * weight;
            m[3] += a * d * weight;
            m[4] += b * b * weight;
            m[5] += b * c * weight;
            m[6] += b * d * weight;
            m[7] += c * c * weight;
            m[8] += c * d * weight;
            m[9] += d * d * weight;
        }
        SymMat4 operator+(const SymMat4& o) const {
            SymMat4 r;
            for (int i = 0; i < 10; ++i) r.m[i] = m[i] + o.m[i];
            return r;
        }
        SymMat4& operator+=(const SymMat4& o) {
            for (int i = 0; i < 10; ++i) m[i] += o.m[i];
            return *this;
        }
        double evaluate(const Vec3& p) const {
            const double x = p.x, y = p.y, z = p.z;
            double e = m[0]*x*x + 2.0*m[1]*x*y + 2.0*m[2]*x*z + 2.0*m[3]*x
                     + m[4]*y*y + 2.0*m[5]*y*z + 2.0*m[6]*y
                     + m[7]*z*z + 2.0*m[8]*z + m[9];
            return (e < 0.0) ? 0.0 : e;
        }
        bool solveOptimal(Vec3& out) const {
            const double a00 = m[0], a01 = m[1], a02 = m[2], b0 = -m[3];
            const double a11 = m[4], a12 = m[5], b1 = -m[6];
            const double a22 = m[7], b2 = -m[8];
            const double det = a00 * (a11 * a22 - a12 * a12)
                             - a01 * (a01 * a22 - a12 * a02)
                             + a02 * (a01 * a12 - a11 * a02);
            if (std::fabs(det) <= 1e-7) return false;
            const double invDet = 1.0 / det;
            const double x = (b0 * (a11 * a22 - a12 * a12)
                            - a01 * (b1 * a22 - a12 * b2)
                            + a02 * (b1 * a12 - a11 * b2)) * invDet;
            const double y = (a00 * (b1 * a22 - a12 * b2)
                            - b0 * (a01 * a22 - a12 * a02)
                            + a02 * (a01 * b2 - b1 * a02)) * invDet;
            const double z = (a00 * (a11 * b2 - b1 * a12)
                            - a01 * (a01 * b2 - b1 * a02)
                            + b0 * (a01 * a12 - a11 * a02)) * invDet;
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return false;
            out = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
            return true;
        }
    };

    std::vector<WorkTri> tris;
    std::vector<std::vector<size_t>> vertTris(vertices.size());
    std::map<EdgeKey, std::vector<size_t>> edgeTris;

    for (size_t fi = 0; fi < faces.size(); ++fi) {
        auto ft = triangulateFace(fi);
        uint32_t col = faces[fi].colorRGBA;
        for (const auto& t : ft) {
            size_t ti = tris.size();
            tris.push_back({{t[0], t[1], t[2]}, col, true});
            for (int k = 0; k < 3; ++k) {
                vertTris[t[k]].push_back(ti);
                edgeTris[EdgeKey(t[k], t[(k + 1) % 3])].push_back(ti);
            }
        }
    }

    if (tris.size() <= 4) return false;
    size_t aliveTris = tris.size();
    const size_t targetTris = std::max<size_t>(
        4,
        static_cast<size_t>(std::round(static_cast<double>(tris.size()) * ratio))
    );
    if (aliveTris <= targetTris) return false;

    std::vector<SymMat4> Q(vertices.size());
    for (const auto& t : tris) {
        const Vec3& p0 = vertices[t.v[0]];
        const Vec3& p1 = vertices[t.v[1]];
        const Vec3& p2 = vertices[t.v[2]];
        Vec3 n = cross(p1 - p0, p2 - p0);
        const float len = length(n);
        if (len <= kEps) continue;
        n /= len;
        const double d = -static_cast<double>(dot(n, p0));
        for (int k = 0; k < 3; ++k) {
            Q[t.v[k]].addPlane(n.x, n.y, n.z, d, 1.0);
        }
    }

    // Track boundary vertices so open rims keep their silhouette
    std::vector<bool> isBoundary(vertices.size(), false);
    for (const auto& kv : edgeTris) {
        if (kv.second.size() != 1) continue;
        isBoundary[kv.first.a] = true;
        isBoundary[kv.first.b] = true;
        const WorkTri& t = tris[kv.second[0]];
        const Vec3& p0 = vertices[t.v[0]];
        const Vec3& p1 = vertices[t.v[1]];
        const Vec3& p2 = vertices[t.v[2]];
        Vec3 fn = cross(p1 - p0, p2 - p0);
        const float fnLen = length(fn);
        if (fnLen <= kEps) continue;
        fn /= fnLen;
        const Vec3& ea = vertices[kv.first.a];
        const Vec3& eb = vertices[kv.first.b];
        Vec3 ed = eb - ea;
        const float edLen = length(ed);
        if (edLen <= kEps) continue;
        ed /= edLen;
        Vec3 bn = cross(ed, fn);
        const float bnLen = length(bn);
        if (bnLen <= kEps) continue;
        bn /= bnLen;
        const double d = -static_cast<double>(dot(bn, ea));
        Q[kv.first.a].addPlane(bn.x, bn.y, bn.z, d, 10.0);
        Q[kv.first.b].addPlane(bn.x, bn.y, bn.z, d, 10.0);
    }

    struct EdgeCollapse {
        double cost = 0.0;
        uint32_t u = 0;
        uint32_t v = 0;
        uint32_t verU = 0;
        uint32_t verV = 0;
        Vec3 pos{0.0f, 0.0f, 0.0f};
        bool operator>(const EdgeCollapse& o) const { return cost > o.cost; }
    };

    std::vector<bool> vertAlive(vertices.size(), true);
    std::vector<uint32_t> vertVer(vertices.size(), 0);
    std::priority_queue<EdgeCollapse, std::vector<EdgeCollapse>, std::greater<EdgeCollapse>> heap;

    auto evalEdge = [&](uint32_t u, uint32_t v) -> EdgeCollapse {
        EdgeCollapse ec;
        ec.u = u;
        ec.v = v;
        ec.verU = vertVer[u];
        ec.verV = vertVer[v];
        const SymMat4 qSum = Q[u] + Q[v];
        const Vec3 mid = (vertices[u] + vertices[v]) * 0.5f;
        const float edgeLen = length(vertices[u] - vertices[v]);
        const double lenPenalty = 1e-6 * static_cast<double>(edgeLen) * static_cast<double>(edgeLen);

        if (isBoundary[u] && !isBoundary[v]) {
            ec.pos = vertices[u];
            ec.cost = qSum.evaluate(ec.pos) + lenPenalty;
        } else if (isBoundary[v] && !isBoundary[u]) {
            ec.pos = vertices[v];
            ec.cost = qSum.evaluate(ec.pos) + lenPenalty;
        } else {
            ec.pos = mid;
            ec.cost = qSum.evaluate(mid);
            const double costU = qSum.evaluate(vertices[u]);
            if (costU < ec.cost) { ec.cost = costU; ec.pos = vertices[u]; }
            const double costV = qSum.evaluate(vertices[v]);
            if (costV < ec.cost) { ec.cost = costV; ec.pos = vertices[v]; }

            Vec3 opt{};
            if (qSum.solveOptimal(opt) && length(opt - mid) < 1.5f * std::max(edgeLen, 1e-4f)) {
                const double costOpt = qSum.evaluate(opt);
                if (costOpt < ec.cost) { ec.cost = costOpt; ec.pos = opt; }
            }
            ec.cost += lenPenalty;
        }
        return ec;
    };

    for (const auto& kv : edgeTris) {
        heap.push(evalEdge(kv.first.a, kv.first.b));
    }

    auto violatesLinkCondition = [&](uint32_t u, uint32_t v) -> bool {
        std::unordered_set<uint32_t> nu;
        size_t sharedTris = 0;
        for (size_t ti : vertTris[u]) {
            const WorkTri& t = tris[ti];
            if (!t.alive) continue;
            bool hasV = false;
            for (int k = 0; k < 3; ++k) {
                uint32_t w = t.v[k];
                if (w == v) hasV = true;
                else if (w != u && vertAlive[w]) nu.insert(w);
            }
            if (hasV) ++sharedTris;
        }
        if (sharedTris == 0) return true;
        if (isBoundary[u] && isBoundary[v] && sharedTris >= 2) return true;
        std::unordered_set<uint32_t> common;
        size_t vAliveTris = 0;
        for (size_t ti : vertTris[v]) {
            const WorkTri& t = tris[ti];
            if (!t.alive) continue;
            ++vAliveTris;
            for (int k = 0; k < 3; ++k) {
                uint32_t w = t.v[k];
                if (w != u && w != v && vertAlive[w] && nu.count(w)) {
                    common.insert(w);
                }
            }
        }
        if (common.size() != sharedTris) return true;
        if (vAliveTris <= sharedTris && vertTris[u].size() <= sharedTris) return true;
        return false;
    };

    auto wouldFlipNormal = [&](uint32_t u, uint32_t v, const Vec3& newPos) -> bool {
        auto checkList = [&](uint32_t owner) -> bool {
            for (size_t ti : vertTris[owner]) {
                const WorkTri& t = tris[ti];
                if (!t.alive) continue;
                bool hasU = (t.v[0] == u || t.v[1] == u || t.v[2] == u);
                bool hasV = (t.v[0] == v || t.v[1] == v || t.v[2] == v);
                if (hasU && hasV) continue;
                const Vec3 o0 = vertices[t.v[0]];
                const Vec3 o1 = vertices[t.v[1]];
                const Vec3 o2 = vertices[t.v[2]];
                const Vec3 oldN = cross(o1 - o0, o2 - o0);
                const float oldLen = length(oldN);
                if (oldLen <= 1e-7f) continue;
                const Vec3 n0 = (t.v[0] == u || t.v[0] == v) ? newPos : o0;
                const Vec3 n1 = (t.v[1] == u || t.v[1] == v) ? newPos : o1;
                const Vec3 n2 = (t.v[2] == u || t.v[2] == v) ? newPos : o2;
                const Vec3 newN = cross(n1 - n0, n2 - n0);
                const float newLen = length(newN);
                if (newLen <= 1e-7f) return true;
                if (dot(oldN / oldLen, newN / newLen) <= 0.05f) return true;
            }
            return false;
        };
        return checkList(u) || checkList(v);
    };

    bool anyCollapsed = false;
    while (aliveTris > targetTris && !heap.empty()) {
        const EdgeCollapse ec = heap.top();
        heap.pop();
        if (!vertAlive[ec.u] || !vertAlive[ec.v] || ec.u == ec.v) continue;
        if (ec.verU != vertVer[ec.u] || ec.verV != vertVer[ec.v]) continue;
        if (violatesLinkCondition(ec.u, ec.v)) continue;
        if (wouldFlipNormal(ec.u, ec.v, ec.pos)) continue;

        vertices[ec.u] = ec.pos;
        Q[ec.u] += Q[ec.v];
        isBoundary[ec.u] = isBoundary[ec.u] || isBoundary[ec.v];
        vertAlive[ec.v] = false;
        vertVer[ec.u]++;
        anyCollapsed = true;

        std::unordered_set<size_t> uTriSet(vertTris[ec.u].begin(), vertTris[ec.u].end());
        for (size_t ti : vertTris[ec.v]) {
            WorkTri& t = tris[ti];
            if (!t.alive) continue;
            for (int k = 0; k < 3; ++k) {
                if (t.v[k] == ec.v) t.v[k] = ec.u;
            }
            if (t.v[0] == t.v[1] || t.v[1] == t.v[2] || t.v[0] == t.v[2]) {
                t.alive = false;
                if (aliveTris > 0) --aliveTris;
            } else if (uTriSet.insert(ti).second) {
                vertTris[ec.u].push_back(ti);
            }
        }
        vertTris[ec.v].clear();

        // Compact dead triangles on u and collect unique neighbor vertices
        std::vector<size_t> kept;
        std::unordered_set<uint32_t> neighbors;
        kept.reserve(vertTris[ec.u].size());
        for (size_t ti : vertTris[ec.u]) {
            if (!tris[ti].alive) continue;
            kept.push_back(ti);
            for (int k = 0; k < 3; ++k) {
                uint32_t nv = tris[ti].v[k];
                if (nv != ec.u && vertAlive[nv]) {
                    neighbors.insert(nv);
                }
            }
        }
        vertTris[ec.u] = std::move(kept);
        for (uint32_t nv : neighbors) {
            heap.push(evalEdge(ec.u, nv));
        }
    }

    if (!anyCollapsed) return false;

    std::vector<Face> newFaces;
    newFaces.reserve(aliveTris);
    for (const auto& t : tris) {
        if (!t.alive) continue;
        Face f;
        f.indices = {t.v[0], t.v[1], t.v[2]};
        f.colorRGBA = t.colorRGBA;
        f.selected = false;
        newFaces.push_back(std::move(f));
    }
    faces = std::move(newFaces);
    clearSelection();
    compactUnusedVertices();
    ensureSelectionArrays();
    markDirty();
    return true;
}

bool EditableMesh::bridgeEdgeLoops(SelectionMode mode, int cuts, int twist, bool cubic, float strength) {
    ensureSelectionArrays();
    const size_t vCount = vertices.size();
    if (vCount == 0 || faces.empty()) return false;

    std::set<EdgeKey> candidateEdges;
    std::vector<bool> removedFaceMask(faces.size(), false);
    bool removeSelectedFaces = false;
    uint32_t origColor = kDefaultClayColorRGBA;
    bool hasColor = false;

    if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        std::vector<size_t> selFaces;
        for (size_t fi = 0; fi < faces.size(); ++fi) {
            if (faces[fi].selected && faces[fi].indices.size() >= 3) {
                selFaces.push_back(fi);
                if (!hasColor) {
                    origColor = faces[fi].colorRGBA;
                    hasColor = true;
                }
            }
        }
        if (selFaces.size() < 2) return false;

        std::map<EdgeKey, std::vector<size_t>> selEdgeToFaces;
        for (size_t fi : selFaces) {
            const auto& idx = faces[fi].indices;
            for (size_t i = 0; i < idx.size(); ++i) {
                selEdgeToFaces[EdgeKey(idx[i], idx[(i + 1) % idx.size()])].push_back(fi);
            }
        }
        // Extract boundary edges of selected face islands
        for (const auto& kv : selEdgeToFaces) {
            if (kv.second.size() == 1) candidateEdges.insert(kv.first);
        }
        for (size_t fi : selFaces) removedFaceMask[fi] = true;
        removeSelectedFaces = true;
    } else if (mode == SelectionMode::EDGE) {
        candidateEdges = selectedEdges;
    } else if (mode == SelectionMode::VERTEX) {
        for (const EdgeKey& e : getUniqueEdges()) {
            if (e.a < selectedVertices.size() && selectedVertices[e.a] &&
                e.b < selectedVertices.size() && selectedVertices[e.b]) {
                candidateEdges.insert(e);
            }
        }
    } else {
        return false;
    }

    if (candidateEdges.size() < 2) return false;

    // Build adjacency among candidate edges and partition into connected components
    std::map<uint32_t, std::vector<uint32_t>> adj;
    for (const EdgeKey& e : candidateEdges) {
        adj[e.a].push_back(e.b);
        adj[e.b].push_back(e.a);
    }
    for (const auto& kv : adj) {
        if (kv.second.size() > 2) return false; // non-manifold branch inside loop
    }

    // Build edge -> incident face map BEFORE removing selected faces so outward tangents are exact
    std::map<EdgeKey, std::vector<size_t>> allEdgeToFaces;
    for (size_t fi = 0; fi < faces.size(); ++fi) {
        const auto& idx = faces[fi].indices;
        const size_t fn = idx.size();
        if (fn < 3) continue;
        for (size_t i = 0; i < fn; ++i) {
            allEdgeToFaces[EdgeKey(idx[i], idx[(i + 1) % fn])].push_back(fi);
        }
    }

    struct LoopChain {
        std::vector<uint32_t> verts;
        std::vector<Vec3> tangents;
        Vec3 centroid{0.0f, 0.0f, 0.0f};
        bool closed = false;
    };

    std::unordered_set<uint32_t> visited;
    std::vector<LoopChain> loops;
    for (const auto& kv : adj) {
        uint32_t seed = kv.first;
        if (visited.count(seed)) continue;

        std::vector<uint32_t> comp;
        std::queue<uint32_t> q;
        q.push(seed);
        visited.insert(seed);
        while (!q.empty()) {
            uint32_t cur = q.front();
            q.pop();
            comp.push_back(cur);
            for (uint32_t nb : adj[cur]) {
                if (visited.insert(nb).second) q.push(nb);
            }
        }

        uint32_t start = comp[0];
        bool closed = true;
        for (uint32_t v : comp) {
            if (adj[v].size() == 1) {
                start = v;
                closed = false;
                break;
            }
        }

        LoopChain chain;
        chain.closed = closed;
        uint32_t prev = UINT32_MAX;
        uint32_t curr = start;
        for (size_t step = 0; step < comp.size(); ++step) {
            chain.verts.push_back(curr);
            uint32_t next = UINT32_MAX;
            for (uint32_t nb : adj[curr]) {
                if (nb != prev) { next = nb; break; }
            }
            if (next == UINT32_MAX) break;
            prev = curr;
            curr = next;
        }
        if (chain.verts.size() < 2) continue;

        // Compute loop centroid
        chain.centroid = {0.0f, 0.0f, 0.0f};
        for (uint32_t v : chain.verts) chain.centroid += vertices[v];
        chain.centroid /= static_cast<float>(chain.verts.size());

        // Compute outward per-vertex tangents before removing cap faces
        chain.tangents.assign(chain.verts.size(), {0.0f, 0.0f, 0.0f});
        const size_t ln = chain.verts.size();
        for (size_t i = 0; i < ln; ++i) {
            const uint32_t v = chain.verts[i];
            Vec3 tSum{0.0f, 0.0f, 0.0f};
            if (removeSelectedFaces) {
                for (size_t fi = 0; fi < faces.size(); ++fi) {
                    if (!removedFaceMask[fi]) continue;
                    const auto& idx = faces[fi].indices;
                    if (std::find(idx.begin(), idx.end(), v) != idx.end()) {
                        tSum += computeFaceNormal(fi);
                    }
                }
            } else {
                // Edge / Vertex mode: rim continuation vector from adjacent non-bridge faces
                const std::vector<uint32_t>& nbs = adj[v];
                for (uint32_t nb : nbs) {
                    auto itF = allEdgeToFaces.find(EdgeKey(v, nb));
                    if (itF == allEdgeToFaces.end()) continue;
                    const Vec3 edgeDir = normalize(vertices[nb] - vertices[v]);
                    for (size_t fi : itF->second) {
                        if (!hasColor) {
                            origColor = faces[fi].colorRGBA;
                            hasColor = true;
                        }
                        const Vec3 fn = computeFaceNormal(fi);
                        const Vec3 fc = computeFaceCentroid(fi);
                        Vec3 outDir = cross(edgeDir, fn);
                        if (lengthSq(outDir) > kEps * kEps) {
                            outDir = normalize(outDir);
                            if (dot(outDir, vertices[v] - fc) < 0.0f) {
                                outDir = -outDir;
                            }
                            tSum += outDir;
                        }
                    }
                }
            }
            if (lengthSq(tSum) > kEps * kEps) {
                chain.tangents[i] = normalize(tSum);
            }
        }

        // Fill zero-length tangents with loop Newell plane normal (oriented later if needed)
        Vec3 newell{0.0f, 0.0f, 0.0f};
        if (ln >= 3) {
            for (size_t i = 0; i < ln; ++i) {
                const Vec3& p0 = vertices[chain.verts[i]];
                const Vec3& p1 = vertices[chain.verts[(i + 1) % ln]];
                newell.x += (p0.y - p1.y) * (p0.z + p1.z);
                newell.y += (p0.z - p1.z) * (p0.x + p1.x);
                newell.z += (p0.x - p1.x) * (p0.y + p1.y);
            }
        }
        const bool hasNewell = lengthSq(newell) > kEps * kEps;
        const Vec3 nrm = hasNewell ? normalize(newell) : Vec3{0.0f, 0.0f, 0.0f};
        for (Vec3& t : chain.tangents) {
            if (lengthSq(t) <= kEps * kEps) t = nrm;
        }

        loops.push_back(std::move(chain));
    }

    if (loops.size() < 2) return false;

    // Order 3+ loops sequentially for Loft using Prim's MST -> leaf greedy walk
    if (loops.size() >= 3) {
        const size_t K = loops.size();
        std::vector<bool> inTree(K, false);
        std::vector<float> minDist(K, std::numeric_limits<float>::max());
        std::vector<int> parent(K, -1);
        std::vector<std::vector<size_t>> treeAdj(K);
        minDist[0] = 0.0f;

        for (size_t step = 0; step < K; ++step) {
            size_t u = K;
            float best = std::numeric_limits<float>::max();
            for (size_t i = 0; i < K; ++i) {
                if (!inTree[i] && minDist[i] < best) {
                    best = minDist[i];
                    u = i;
                }
            }
            if (u == K) break;
            inTree[u] = true;
            if (parent[u] >= 0) {
                treeAdj[u].push_back(static_cast<size_t>(parent[u]));
                treeAdj[static_cast<size_t>(parent[u])].push_back(u);
            }
            for (size_t v = 0; v < K; ++v) {
                if (inTree[v]) continue;
                const float d = lengthSq(loops[u].centroid - loops[v].centroid);
                if (d < minDist[v]) {
                    minDist[v] = d;
                    parent[v] = static_cast<int>(u);
                }
            }
        }

        size_t startIdx = 0;
        for (size_t i = 0; i < K; ++i) {
            if (treeAdj[i].size() == 1) {
                startIdx = i;
                break;
            }
        }

        std::vector<bool> used(K, false);
        std::vector<LoopChain> ordered;
        ordered.reserve(K);
        size_t cur = startIdx;
        for (size_t step = 0; step < K; ++step) {
            used[cur] = true;
            ordered.push_back(std::move(loops[cur]));
            size_t next = K;
            float best = std::numeric_limits<float>::max();
            for (size_t v = 0; v < K; ++v) {
                if (used[v]) continue;
                const float d = lengthSq(ordered.back().centroid - loops[v].centroid);
                if (d < best) {
                    best = d;
                    next = v;
                }
            }
            if (next == K) break;
            cur = next;
        }
        loops = std::move(ordered);
    }

    // Sequentially align loop[k] winding & start index to loop[k-1] using parallel-transport
    // frame alignment (prevents 180-degree bow-tie twist/pinch on mug handles and L-bends).
    for (size_t k = 1; k < loops.size(); ++k) {
        const auto& prevV = loops[k - 1].verts;
        auto& curV = loops[k].verts;
        auto& curT = loops[k].tangents;
        const size_t n = prevV.size();
        const size_t m = curV.size();
        if (n < 2 || m < 2) return false;

        // Compute average outward normals of loop[k-1] and loop[k]
        Vec3 nASum{0.0f, 0.0f, 0.0f};
        for (const Vec3& t : loops[k - 1].tangents) nASum += t;
        Vec3 nBSum{0.0f, 0.0f, 0.0f};
        for (const Vec3& t : loops[k].tangents) nBSum += t;
        const bool hasNA = (lengthSq(nASum) > kEps * kEps);
        const bool hasNB = (lengthSq(nBSum) > kEps * kEps);
        const bool useTransport = hasNA && hasNB && (loops.size() == 2 || removeSelectedFaces);
        const Vec3 tA = hasNA ? normalize(nASum) : Vec3{0.0f, 1.0f, 0.0f};
        const Vec3 tB = hasNB ? -normalize(nBSum) : Vec3{0.0f, 1.0f, 0.0f};
        const float cosAB = std::clamp(dot(tA, tB), -1.0f, 1.0f);

        Vec3 flipAxis{0.0f, 0.0f, 1.0f};
        if (cosAB < -0.9999f) {
            Vec3 chord = loops[k].centroid - loops[k - 1].centroid;
            Vec3 a = cross(tA, chord);
            if (lengthSq(a) <= kEps * kEps) {
                a = cross(tA, std::fabs(tA.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f});
            }
            flipAxis = normalize(a);
        }

        auto transport = [&](const Vec3& v) -> Vec3 {
            if (cosAB > 0.9999f) return v;
            if (cosAB < -0.9999f) {
                // 180-degree rotation around bend plane normal (keeps outer->outer, inner->inner)
                return flipAxis * (2.0f * dot(flipAxis, v)) - v;
            }
            Vec3 axis = cross(tA, tB);
            if (lengthSq(axis) <= kEps * kEps) return v;
            axis = normalize(axis);
            const float s = std::sqrt(std::max(0.0f, 1.0f - cosAB * cosAB));
            return v * cosAB + cross(axis, v) * s + axis * (dot(axis, v) * (1.0f - cosAB));
        };

        if (loops[k - 1].closed && loops[k].closed) {
            size_t bestShift = 0;
            bool bestRev = false;

            if (useTransport) {
                std::vector<Vec3> rAT(n);
                for (size_t i = 0; i < n; ++i) {
                    Vec3 d = vertices[prevV[i]] - loops[k - 1].centroid;
                    d = (lengthSq(d) > kEps * kEps) ? normalize(d) : Vec3{0.0f, 0.0f, 0.0f};
                    rAT[i] = transport(d);
                }
                std::vector<Vec3> rB(m);
                for (size_t j = 0; j < m; ++j) {
                    Vec3 d = vertices[curV[j]] - loops[k].centroid;
                    rB[j] = (lengthSq(d) > kEps * kEps) ? normalize(d) : Vec3{0.0f, 0.0f, 0.0f};
                }

                double bestScore = -std::numeric_limits<double>::max();
                for (int rev = 0; rev < 2; ++rev) {
                    for (size_t shift = 0; shift < m; ++shift) {
                        double sum = 0.0;
                        for (size_t i = 0; i < n; ++i) {
                            const size_t jBase = (n == m)
                                ? i
                                : (static_cast<size_t>(std::round(static_cast<double>(i) * m / n)) % m);
                            const size_t rawIdx = (jBase + shift) % m;
                            const size_t idx = (rev == 1) ? ((m - 1) - rawIdx) : rawIdx;
                            sum += static_cast<double>(dot(rAT[i], rB[idx]));
                        }
                        if (sum > bestScore) {
                            bestScore = sum;
                            bestShift = shift;
                            bestRev = (rev == 1);
                        }
                    }
                }
            } else {
                double bestScore = std::numeric_limits<double>::max();
                for (int rev = 0; rev < 2; ++rev) {
                    for (size_t shift = 0; shift < m; ++shift) {
                        double sum = 0.0;
                        for (size_t i = 0; i < n; ++i) {
                            const size_t jBase = (n == m)
                                ? i
                                : (static_cast<size_t>(std::round(static_cast<double>(i) * m / n)) % m);
                            const size_t rawIdx = (jBase + shift) % m;
                            const size_t idx = (rev == 1) ? ((m - 1) - rawIdx) : rawIdx;
                            sum += static_cast<double>(lengthSq(vertices[prevV[i]] - vertices[curV[idx]]));
                        }
                        if (sum < bestScore) {
                            bestScore = sum;
                            bestShift = shift;
                            bestRev = (rev == 1);
                        }
                    }
                }
            }

            std::vector<uint32_t> alignedV(m);
            std::vector<Vec3> alignedT(m);
            for (size_t i = 0; i < m; ++i) {
                const size_t rawIdx = (i + bestShift) % m;
                const size_t idx = bestRev ? ((m - 1) - rawIdx) : rawIdx;
                alignedV[i] = curV[idx];
                alignedT[i] = curT[idx];
            }

            if (twist != 0) {
                const int tMod = ((twist % static_cast<int>(m)) + static_cast<int>(m)) % static_cast<int>(m);
                std::vector<uint32_t> twistedV(m);
                std::vector<Vec3> twistedT(m);
                for (size_t i = 0; i < m; ++i) {
                    const size_t src = (i + static_cast<size_t>(tMod)) % m;
                    twistedV[i] = alignedV[src];
                    twistedT[i] = alignedT[src];
                }
                curV = std::move(twistedV);
                curT = std::move(twistedT);
            } else {
                curV = std::move(alignedV);
                curT = std::move(alignedT);
            }
        } else {
            bool flipOpen = false;
            if (useTransport) {
                Vec3 rAf = vertices[prevV.front()] - loops[k - 1].centroid;
                Vec3 rAb = vertices[prevV.back()] - loops[k - 1].centroid;
                Vec3 rBf = vertices[curV.front()] - loops[k].centroid;
                Vec3 rBb = vertices[curV.back()] - loops[k].centroid;
                if (lengthSq(rAf) > kEps * kEps) rAf = transport(normalize(rAf));
                if (lengthSq(rAb) > kEps * kEps) rAb = transport(normalize(rAb));
                if (lengthSq(rBf) > kEps * kEps) rBf = normalize(rBf);
                if (lengthSq(rBb) > kEps * kEps) rBb = normalize(rBb);
                const float sNorm = dot(rAf, rBf) + dot(rAb, rBb);
                const float sRev  = dot(rAf, rBb) + dot(rAb, rBf);
                flipOpen = (sRev > sNorm);
            } else {
                const float dNorm = lengthSq(vertices[prevV.front()] - vertices[curV.front()])
                                  + lengthSq(vertices[prevV.back()] - vertices[curV.back()]);
                const float dRev  = lengthSq(vertices[prevV.front()] - vertices[curV.back()])
                                  + lengthSq(vertices[prevV.back()] - vertices[curV.front()]);
                flipOpen = (dRev < dNorm);
            }
            if (flipOpen) {
                std::reverse(curV.begin(), curV.end());
                std::reverse(curT.begin(), curT.end());
            }
        }
    }

    // Remove selected cap faces if bridging from FACE / PAINT mode
    if (removeSelectedFaces) {
        std::vector<Face> kept;
        kept.reserve(faces.size());
        for (size_t fi = 0; fi < faces.size(); ++fi) {
            if (!removedFaceMask[fi]) kept.push_back(std::move(faces[fi]));
        }
        faces = std::move(kept);
    }

    // Determine consistent outward winding against remaining mesh faces
    bool foundAdjacentWinding = false;
    bool reverseWinding = false;
    for (size_t li = 0; li < loops.size() && !foundAdjacentWinding; ++li) {
        const auto& lv = loops[li].verts;
        if (lv.size() < 2) continue;
        for (const Face& f : faces) {
            const auto& idx = f.indices;
            const size_t fn = idx.size();
            for (size_t i = 0; i < fn; ++i) {
                if (idx[i] == lv[0] && idx[(i + 1) % fn] == lv[1]) {
                    reverseWinding = (li == 0) ? true : false;
                    foundAdjacentWinding = true;
                    break;
                }
                if (idx[i] == lv[1] && idx[(i + 1) % fn] == lv[0]) {
                    reverseWinding = (li == 0) ? false : true;
                    foundAdjacentWinding = true;
                    break;
                }
            }
            if (foundAdjacentWinding) break;
        }
    }

    cuts = std::clamp(cuts, 0, 12);
    strength = std::clamp(strength, 0.0f, 2.0f);
    const int ringsPerSeg = cuts + 1;
    const size_t K = loops.size();

    bool allSameCount = true;
    bool allClosed = true;
    const size_t n0 = loops[0].verts.size();
    for (const auto& lp : loops) {
        if (lp.verts.size() != n0) allSameCount = false;
        if (!lp.closed) allClosed = false;
    }

    auto evalHermite = [](const Vec3& P0, const Vec3& M0, const Vec3& P1, const Vec3& M1, float t) -> Vec3 {
        const float t2 = t * t;
        const float t3 = t2 * t;
        const float h00 = 2.0f * t3 - 3.0f * t2 + 1.0f;
        const float h10 = t3 - 2.0f * t2 + t;
        const float h01 = -2.0f * t3 + 3.0f * t2;
        const float h11 = t3 - t2;
        return P0 * h00 + M0 * h10 + P1 * h01 + M1 * h11;
    };

    std::set<EdgeKey> newEdges;

    if (allSameCount) {
        const size_t n = n0;
        std::vector<std::vector<uint32_t>> allRings;
        allRings.reserve((K - 1) * static_cast<size_t>(ringsPerSeg) + 1);

        // Precompute Catmull-Rom tangents for 3+ loop Loft when cubic is enabled
        std::vector<std::vector<Vec3>> loftTangents;
        if (cubic && K >= 3) {
            loftTangents.assign(K, std::vector<Vec3>(n, {0.0f, 0.0f, 0.0f}));
            for (size_t k = 0; k < K; ++k) {
                for (size_t i = 0; i < n; ++i) {
                    if (k == 0) {
                        loftTangents[k][i] = (vertices[loops[1].verts[i]] - vertices[loops[0].verts[i]]) * strength;
                    } else if (k == K - 1) {
                        loftTangents[k][i] = (vertices[loops[K - 1].verts[i]] - vertices[loops[K - 2].verts[i]]) * strength;
                    } else {
                        loftTangents[k][i] = (vertices[loops[k + 1].verts[i]] - vertices[loops[k - 1].verts[i]]) * (0.5f * strength);
                    }
                }
            }
        }

        allRings.push_back(loops[0].verts);
        for (size_t seg = 0; seg + 1 < K; ++seg) {
            const auto& rA = loops[seg].verts;
            const auto& rB = loops[seg + 1].verts;
            for (int r = 1; r < ringsPerSeg; ++r) {
                const float t = static_cast<float>(r) / static_cast<float>(ringsPerSeg);
                std::vector<uint32_t> mid(n);
                for (size_t i = 0; i < n; ++i) {
                    const Vec3& P0 = vertices[rA[i]];
                    const Vec3& P1 = vertices[rB[i]];
                    Vec3 pos{};
                    if (!cubic) {
                        pos = P0 * (1.0f - t) + P1 * t;
                    } else if (K == 2) {
                        const Vec3 chord = P1 - P0;
                        const float d = length(chord);
                        Vec3 T0 = loops[0].tangents[i];
                        Vec3 T1 = loops[1].tangents[i];
                        if (lengthSq(T0) <= kEps * kEps && d > kEps) T0 = chord / d;
                        if (lengthSq(T1) <= kEps * kEps && d > kEps) T1 = -(chord / d);
                        const float tangentScale = d * strength * 1.35f;
                        const Vec3 M0 = T0 * tangentScale;
                        const Vec3 M1 = (-T1) * tangentScale;
                        pos = evalHermite(P0, M0, P1, M1, t);
                    } else {
                        pos = evalHermite(P0, loftTangents[seg][i], P1, loftTangents[seg + 1][i], t);
                    }
                    const uint32_t nv = static_cast<uint32_t>(vertices.size());
                    vertices.push_back(pos);
                    selectedVertices.push_back(false);
                    mid[i] = nv;
                }
                allRings.push_back(std::move(mid));
            }
            allRings.push_back(rB);
        }

        const size_t segCount = allClosed ? n : (n - 1);

        // Free-floating loops fallback: orient winding outward from ring-pair centroid
        if (!foundAdjacentWinding && allRings.size() >= 2) {
            const auto& r0 = allRings[0];
            const auto& r1 = allRings[1];
            Vec3 midC{0.0f, 0.0f, 0.0f};
            for (size_t i = 0; i < n; ++i) midC += vertices[r0[i]] + vertices[r1[i]];
            midC /= static_cast<float>(2 * n);
            float outDot = 0.0f;
            for (size_t i = 0; i < segCount; ++i) {
                const size_t ni = (i + 1) % n;
                const std::vector<uint32_t> qIdx = {r0[i], r0[ni], r1[ni], r1[i]};
                const Vec3 qN = computeUnnormalizedFaceNormal(vertices, qIdx);
                const Vec3 qC = (vertices[r0[i]] + vertices[r0[ni]] + vertices[r1[ni]] + vertices[r1[i]]) * 0.25f;
                outDot += dot(qN, qC - midC);
            }
            reverseWinding = (outDot < 0.0f);
        }

        for (size_t r = 0; r + 1 < allRings.size(); ++r) {
            const auto& r0 = allRings[r];
            const auto& r1 = allRings[r + 1];
            for (size_t i = 0; i < segCount; ++i) {
                const size_t ni = (i + 1) % n;
                Face q;
                q.colorRGBA = origColor;
                q.selected = true;
                if (!reverseWinding) {
                    q.indices = {r0[i], r0[ni], r1[ni], r1[i]};
                } else {
                    q.indices = {r0[ni], r0[i], r1[i], r1[ni]};
                }
                newEdges.emplace(r0[i], r1[i]);
                newEdges.emplace(r0[ni], r1[ni]);
                if (r > 0) newEdges.emplace(r0[i], r0[ni]);
                faces.push_back(std::move(q));
            }
        }
    } else {
        // Unequal vertex counts: proportional quad/tri stitching per consecutive loop pair
        for (size_t seg = 0; seg + 1 < K; ++seg) {
            const auto& loopA = loops[seg].verts;
            const auto& loopB = loops[seg + 1].verts;
            const size_t n = loopA.size();
            const size_t m = loopB.size();
            const bool closed = loops[seg].closed && loops[seg + 1].closed;
            const size_t stepsA = closed ? n : (n - 1);
            size_t jPrev = 0;
            for (size_t i = 0; i < stepsA; ++i) {
                size_t iNext = (i + 1) % n;
                size_t jNext = closed
                    ? (static_cast<size_t>(std::round(static_cast<double>(i + 1) * m / n)) % m)
                    : std::min(m - 1, static_cast<size_t>(std::round(static_cast<double>(i + 1) * (m - 1) / (n - 1))));
                if (jNext == jPrev) {
                    Face tri;
                    tri.colorRGBA = origColor;
                    tri.selected = true;
                    if (!reverseWinding) tri.indices = {loopA[i], loopA[iNext], loopB[jPrev]};
                    else tri.indices = {loopA[iNext], loopA[i], loopB[jPrev]};
                    newEdges.emplace(loopA[i], loopB[jPrev]);
                    newEdges.emplace(loopA[iNext], loopB[jPrev]);
                    faces.push_back(std::move(tri));
                } else {
                    Face q;
                    q.colorRGBA = origColor;
                    q.selected = true;
                    if (!reverseWinding) q.indices = {loopA[i], loopA[iNext], loopB[jNext], loopB[jPrev]};
                    else q.indices = {loopA[iNext], loopA[i], loopB[jPrev], loopB[jNext]};
                    newEdges.emplace(loopA[i], loopB[jPrev]);
                    newEdges.emplace(loopA[iNext], loopB[jNext]);
                    faces.push_back(std::move(q));
                }
                jPrev = jNext;
            }
        }
    }

    selectedEdges = std::move(newEdges);
    ensureSelectionArrays();
    markDirty();
    return true;
}

bool EditableMesh::trisToQuads(float maxAngleDeg, SelectionMode mode) {
    ensureSelectionArrays();
    if (faces.size() < 2 || vertices.size() < 4) return false;

    bool anySelected = false;
    if (mode == SelectionMode::FACE) {
        for (const Face& f : faces) {
            if (f.selected) { anySelected = true; break; }
        }
    }

    auto isEligible = [&](size_t fi) -> bool {
        const Face& f = faces[fi];
        if (f.indices.size() != 3) return false;
        if (anySelected && mode == SelectionMode::FACE && !f.selected) return false;
        return f.indices[0] < vertices.size() &&
               f.indices[1] < vertices.size() &&
               f.indices[2] < vertices.size();
    };

    auto packHE = [](uint32_t a, uint32_t b) -> uint64_t {
        return (static_cast<uint64_t>(a) << 32) | static_cast<uint64_t>(b);
    };

    struct TriEdgeRef {
        size_t faceIdx = 0;
        uint32_t oppVert = 0;
    };

    std::unordered_map<uint64_t, TriEdgeRef> heMap;
    heMap.reserve(faces.size() * 3u);
    std::vector<Vec3> fNorms(faces.size(), {0.0f, 1.0f, 0.0f});

    for (size_t fi = 0; fi < faces.size(); ++fi) {
        if (!isEligible(fi)) continue;
        const Vec3 n = computeFaceNormal(fi);
        if (lengthSq(n) <= kEps * kEps) continue;
        fNorms[fi] = normalize(n);
        const auto& idx = faces[fi].indices;
        heMap[packHE(idx[0], idx[1])] = {fi, idx[2]};
        heMap[packHE(idx[1], idx[2])] = {fi, idx[0]};
        heMap[packHE(idx[2], idx[0])] = {fi, idx[1]};
    }

    const float cosLimit = std::cos(degToRad(std::clamp(maxAngleDeg, 1.0f, 89.0f)));

    struct Candidate {
        size_t f0 = 0;
        size_t f1 = 0;
        uint32_t q[4] = {0, 0, 0, 0};
        float score = 0.0f;
    };
    std::vector<Candidate> candidates;

    for (const auto& kv : heMap) {
        const uint32_t a = static_cast<uint32_t>(kv.first >> 32);
        const uint32_t b = static_cast<uint32_t>(kv.first & 0xFFFFFFFFu);
        auto itTwin = heMap.find(packHE(b, a));
        if (itTwin == heMap.end()) continue;

        const size_t f0 = kv.second.faceIdx;
        const size_t f1 = itTwin->second.faceIdx;
        if (f0 >= f1) continue;
        if (faces[f0].colorRGBA != faces[f1].colorRGBA) continue;

        const uint32_t c = kv.second.oppVert;
        const uint32_t d = itTwin->second.oppVert;
        if (c == d || c == a || c == b || d == a || d == b) continue;

        const float coplanarity = dot(fNorms[f0], fNorms[f1]);
        if (coplanarity < cosLimit) continue;

        const Vec3 nAvg = fNorms[f0] + fNorms[f1];
        if (lengthSq(nAvg) <= kEps * kEps) continue;
        const Vec3 nn = normalize(nAvg);

        // Resulting CCW quad preserving winding of both triangles: (a -> d -> b -> c)
        const uint32_t q[4] = {a, d, b, c};
        bool convex = true;
        for (int i = 0; i < 4; ++i) {
            const Vec3& pPrev = vertices[q[(i + 3) % 4]];
            const Vec3& pCurr = vertices[q[i]];
            const Vec3& pNext = vertices[q[(i + 1) % 4]];
            const Vec3 cr = cross(pNext - pCurr, pPrev - pCurr);
            if (dot(cr, nn) <= 1e-6f) {
                convex = false;
                break;
            }
        }
        if (!convex) continue;

        const float diagLen = length(vertices[b] - vertices[a]);
        const float outerAvg = 0.25f * (
            length(vertices[d] - vertices[a]) +
            length(vertices[b] - vertices[d]) +
            length(vertices[c] - vertices[b]) +
            length(vertices[a] - vertices[c])
        );
        const float diagRatio = (outerAvg > 1e-5f) ? (diagLen / outerAvg) : 0.0f;
        candidates.push_back({f0, f1, {q[0], q[1], q[2], q[3]}, coplanarity * 2.0f + diagRatio});
    }

    if (candidates.empty()) return false;
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& x, const Candidate& y) {
        return x.score > y.score;
    });

    std::vector<bool> used(faces.size(), false);
    std::vector<Face> outFaces;
    outFaces.reserve(faces.size());
    size_t mergedCount = 0;

    for (const Candidate& cand : candidates) {
        if (used[cand.f0] || used[cand.f1]) continue;
        // Preserve corner UVs when merging; skip merging across UV seams
        std::vector<Vec2> qUvs;
        const Face& fa = faces[cand.f0];
        const Face& fb = faces[cand.f1];
        if (fa.uvs.size() == 3 && fb.uvs.size() == 3) {
            auto findUv = [&](const Face& ff, uint32_t v, Vec2& outUv) -> bool {
                for (int k = 0; k < 3; ++k) {
                    if (ff.indices[k] == v) { outUv = ff.uvs[k]; return true; }
                }
                return false;
            };
            Vec2 ua0{}, ua1{}, ub0{}, ub1{}, uc{}, ud{};
            bool ok = findUv(fa, cand.q[0], ua0) && findUv(fb, cand.q[0], ua1) &&
                      findUv(fa, cand.q[2], ub0) && findUv(fb, cand.q[2], ub1) &&
                      findUv(fa, cand.q[3], uc) && findUv(fb, cand.q[1], ud);
            if (!ok || lengthSq(ua0 - ua1) > 1e-6f || lengthSq(ub0 - ub1) > 1e-6f) {
                continue;
            }
            qUvs = {ua0, ud, ub0, uc};
        }
        used[cand.f0] = true;
        used[cand.f1] = true;
        Face qf;
        qf.indices = {cand.q[0], cand.q[1], cand.q[2], cand.q[3]};
        qf.uvs = std::move(qUvs);
        qf.colorRGBA = faces[cand.f0].colorRGBA;
        qf.selected = faces[cand.f0].selected || faces[cand.f1].selected;
        outFaces.push_back(std::move(qf));
        ++mergedCount;
    }

    if (mergedCount == 0) return false;
    for (size_t fi = 0; fi < faces.size(); ++fi) {
        if (!used[fi]) outFaces.push_back(std::move(faces[fi]));
    }
    faces = std::move(outFaces);
    ensureSelectionArrays();
    markDirty();
    return true;
}

bool EditableMesh::triangulateSelected(SelectionMode mode) {
    ensureSelectionArrays();
    if (faces.empty()) return false;

    bool anySelected = false;
    if (mode != SelectionMode::OBJECT) {
        for (const Face& f : faces) {
            if (f.selected) { anySelected = true; break; }
        }
    }

    bool changed = false;
    std::vector<Face> newFaces;
    newFaces.reserve(faces.size() * 2);
    for (size_t fi = 0; fi < faces.size(); ++fi) {
        const Face& f = faces[fi];
        bool shouldTri = (!anySelected || mode == SelectionMode::OBJECT || f.selected) && f.indices.size() > 3;
        if (!shouldTri) {
            newFaces.push_back(f);
            continue;
        }
        auto tris = triangulateFace(fi);
        if (tris.empty()) {
            newFaces.push_back(f);
            continue;
        }
        changed = true;
        for (const auto& t : tris) {
            Face nf;
            nf.indices = {t[0], t[1], t[2]};
            nf.colorRGBA = f.colorRGBA;
            nf.selected = f.selected;
            newFaces.push_back(std::move(nf));
        }
    }
    if (!changed) return false;
    faces = std::move(newFaces);
    ensureSelectionArrays();
    markDirty();
    return true;
}

bool EditableMesh::flipNormals(SelectionMode mode) {
    ensureSelectionArrays();
    if (faces.empty()) return false;

    bool anySelected = false;
    if (mode != SelectionMode::OBJECT) {
        for (const Face& f : faces) {
            if (f.selected) { anySelected = true; break; }
        }
    }

    bool changed = false;
    for (Face& f : faces) {
        if ((!anySelected || mode == SelectionMode::OBJECT || f.selected) && f.indices.size() >= 3) {
            std::reverse(f.indices.begin(), f.indices.end());
            changed = true;
        }
    }
    if (!changed) return false;
    markDirty();
    return true;
}

bool EditableMesh::connectSelectedVertices(SelectionMode mode) {
    ensureSelectionArrays();
    const size_t vCount = vertices.size();
    if (vCount < 3 || faces.empty()) return false;

    std::vector<uint32_t> sel;
    if (mode == SelectionMode::VERTEX || mode == SelectionMode::EDGE || mode == SelectionMode::FACE) {
        const size_t lim = std::min(selectedVertices.size(), vCount);
        for (size_t i = 0; i < lim; ++i) {
            if (selectedVertices[i]) sel.push_back(static_cast<uint32_t>(i));
        }
    }
    if (sel.size() < 2) return false;

    auto edgeExists = [](const std::vector<Face>& faceList, uint32_t a, uint32_t b) -> bool {
        const EdgeKey target(a, b);
        for (const Face& f : faceList) {
            const size_t n = f.indices.size();
            for (size_t i = 0; i < n; ++i) {
                if (EdgeKey(f.indices[i], f.indices[(i + 1) % n]) == target) return true;
            }
        }
        return false;
    };

    auto splitFaceAlong = [](std::vector<Face>& faceList, size_t fi, uint32_t vA, uint32_t vB, size_t* outNewFi) -> bool {
        const auto& idx = faceList[fi].indices;
        const size_t n = idx.size();
        if (n < 4) return false;
        int iA = -1, iB = -1;
        for (size_t i = 0; i < n; ++i) {
            if (idx[i] == vA) iA = static_cast<int>(i);
            if (idx[i] == vB) iB = static_cast<int>(i);
        }
        if (iA < 0 || iB < 0 || iA == iB) return false;
        if ((iA + 1) % static_cast<int>(n) == iB || (iB + 1) % static_cast<int>(n) == iA) return false;

        Face f1;
        f1.colorRGBA = faceList[fi].colorRGBA;
        f1.selected = faceList[fi].selected;
        for (int i = iA; ; i = (i + 1) % static_cast<int>(n)) {
            f1.indices.push_back(idx[static_cast<size_t>(i)]);
            if (i == iB) break;
        }

        Face f2;
        f2.colorRGBA = faceList[fi].colorRGBA;
        f2.selected = faceList[fi].selected;
        for (int i = iB; ; i = (i + 1) % static_cast<int>(n)) {
            f2.indices.push_back(idx[static_cast<size_t>(i)]);
            if (i == iA) break;
        }

        if (f1.indices.size() < 3 || f2.indices.size() < 3) return false;
        faceList[fi] = std::move(f1);
        const size_t newIdx = faceList.size();
        faceList.push_back(std::move(f2));
        if (outNewFi) *outNewFi = newIdx;
        return true;
    };

    auto insertVertOnEdgeAllFaces = [](std::vector<Face>& faceList, uint32_t e0, uint32_t e1, uint32_t newV) {
        const EdgeKey ek(e0, e1);
        for (Face& f : faceList) {
            const size_t n = f.indices.size();
            if (n < 3) continue;
            for (size_t i = 0; i < n; ++i) {
                const uint32_t a = f.indices[i];
                const uint32_t b = f.indices[(i + 1) % n];
                if (EdgeKey(a, b) == ek) {
                    f.indices.insert(f.indices.begin() + static_cast<ptrdiff_t>(i + 1), newV);
                    break;
                }
            }
        }
    };

    auto faceContainsVert = [](const Face& f, uint32_t v) -> bool {
        for (uint32_t x : f.indices) {
            if (x == v) return true;
        }
        return false;
    };

    auto distPointToSegment = [](const Vec3& p, const Vec3& a, const Vec3& b) -> float {
        const Vec3 ab = b - a;
        const float lenSq = lengthSq(ab);
        if (lenSq <= kEps * kEps) return length(p - a);
        const float t = std::clamp(dot(p - a, ab) / lenSq, 0.0f, 1.0f);
        return length(p - (a + ab * t));
    };

    const std::vector<Vec3> baseNormals = computeVertexNormals();

    auto connectPair = [&](uint32_t vStart, uint32_t vEnd, std::set<EdgeKey>& outCutEdges, std::vector<uint32_t>& outNewVerts) -> bool {
        if (vStart >= vertices.size() || vEnd >= vertices.size() || vStart == vEnd) return false;
        if (edgeExists(faces, vStart, vEnd)) return false;

        // Case 1: Shared face diagonal split
        bool splitAnyDirect = false;
        const size_t origFaceCount = faces.size();
        for (size_t fi = 0; fi < origFaceCount; ++fi) {
            if (faceContainsVert(faces[fi], vStart) && faceContainsVert(faces[fi], vEnd)) {
                size_t newFi = 0;
                if (splitFaceAlong(faces, fi, vStart, vEnd, &newFi)) {
                    splitAnyDirect = true;
                }
            }
        }
        if (splitAnyDirect) {
            outCutEdges.emplace(vStart, vEnd);
            return true;
        }

        // Case 2: Multi-face cut across adjacent faces along the connecting plane (Blender J)
        std::vector<Vec3> workVerts = vertices;
        std::vector<Face> workFaces = faces;
        std::unordered_set<size_t> visitedFaces;
        std::set<EdgeKey> localCutEdges;
        std::vector<uint32_t> localNewVerts;

        const Vec3 pStart = workVerts[vStart];
        const Vec3 pEnd = workVerts[vEnd];
        const Vec3 segVec = pEnd - pStart;
        const float segLen = length(segVec);
        if (segLen <= kEps) return false;
        const Vec3 dir = segVec / segLen;

        Vec3 avgN{0.0f, 0.0f, 0.0f};
        if (vStart < baseNormals.size()) avgN += baseNormals[vStart];
        if (vEnd < baseNormals.size()) avgN += baseNormals[vEnd];
        Vec3 planeN = cross(dir, avgN);
        if (lengthSq(planeN) <= 1e-6f) {
            Vec3 ref = (std::fabs(dir.y) < 0.9f) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
            planeN = cross(dir, ref);
        }
        if (lengthSq(planeN) <= 1e-6f) return false;
        planeN = normalize(planeN);

        uint32_t curV = vStart;
        bool reached = false;

        for (int step = 0; step < 64; ++step) {
            // 1. Check if curV and vEnd now share an unvisited face
            bool finishedDirect = false;
            for (size_t fi = 0; fi < workFaces.size(); ++fi) {
                if (visitedFaces.count(fi) > 0) continue;
                if (faceContainsVert(workFaces[fi], curV) && faceContainsVert(workFaces[fi], vEnd)) {
                    size_t newFi = 0;
                    if (splitFaceAlong(workFaces, fi, curV, vEnd, &newFi)) {
                        visitedFaces.insert(fi);
                        visitedFaces.insert(newFi);
                        localCutEdges.emplace(curV, vEnd);
                        finishedDirect = true;
                        break;
                    }
                }
            }
            if (finishedDirect) {
                reached = true;
                break;
            }

            // 2. Find best intersecting edge in any unvisited face containing curV
            const Vec3 pCur = workVerts[curV];
            const Vec3 toEnd = pEnd - pCur;
            bool found = false;
            size_t bestFi = 0;
            uint32_t bestE0 = 0, bestE1 = 0;
            float bestT = 0.5f;
            Vec3 bestHit{};
            float bestScore = std::numeric_limits<float>::max();

            for (size_t fi = 0; fi < workFaces.size(); ++fi) {
                if (visitedFaces.count(fi) > 0) continue;
                const Face& f = workFaces[fi];
                if (!faceContainsVert(f, curV)) continue;
                const size_t n = f.indices.size();
                if (n < 3) continue;

                for (size_t i = 0; i < n; ++i) {
                    const uint32_t e0 = f.indices[i];
                    const uint32_t e1 = f.indices[(i + 1) % n];
                    if (e0 == curV || e1 == curV) continue;

                    const Vec3& a = workVerts[e0];
                    const Vec3& b = workVerts[e1];
                    const float s0 = dot(a - pStart, planeN);
                    const float s1 = dot(b - pStart, planeN);
                    if (s0 * s1 > 1e-6f) continue;

                    const float denom = s0 - s1;
                    const float t = (std::fabs(denom) > 1e-6f) ? std::clamp(s0 / denom, 0.0f, 1.0f) : 0.5f;
                    const Vec3 hitPos = a * (1.0f - t) + b * t;

                    // Require strict forward progress toward vEnd
                    if (dot(hitPos - pCur, toEnd) <= 1e-5f) continue;
                    const float proj = dot(hitPos - pStart, dir);
                    if (proj < -1e-3f || proj > segLen + 1e-3f) continue;

                    const float score = distPointToSegment(hitPos, pStart, pEnd);
                    if (score < bestScore) {
                        bestScore = score;
                        bestFi = fi;
                        bestE0 = e0;
                        bestE1 = e1;
                        bestT = t;
                        bestHit = hitPos;
                        found = true;
                    }
                }
            }

            if (!found) break;

            uint32_t nextV = 0;
            if (bestT <= 0.03f || bestT >= 0.97f) {
                nextV = (bestT <= 0.03f) ? bestE0 : bestE1;
                if (nextV == curV) break;
                size_t newFi = 0;
                if (!splitFaceAlong(workFaces, bestFi, curV, nextV, &newFi)) {
                    // Edge already existed between curV and nextV: just advance along it
                    if (edgeExists(workFaces, curV, nextV)) {
                        visitedFaces.insert(bestFi);
                        localCutEdges.emplace(curV, nextV);
                        curV = nextV;
                        if (curV == vEnd) { reached = true; break; }
                        continue;
                    }
                    break;
                }
                visitedFaces.insert(bestFi);
                visitedFaces.insert(newFi);
                localCutEdges.emplace(curV, nextV);
                curV = nextV;
                if (curV == vEnd) { reached = true; break; }
            } else {
                nextV = static_cast<uint32_t>(workVerts.size());
                workVerts.push_back(bestHit);
                insertVertOnEdgeAllFaces(workFaces, bestE0, bestE1, nextV);
                size_t newFi = 0;
                if (!splitFaceAlong(workFaces, bestFi, curV, nextV, &newFi)) break;
                visitedFaces.insert(bestFi);
                visitedFaces.insert(newFi);
                localCutEdges.emplace(curV, nextV);
                localNewVerts.push_back(nextV);
                curV = nextV;
            }
        }

        if (!reached) return false;

        vertices = std::move(workVerts);
        faces = std::move(workFaces);
        for (const EdgeKey& ek : localCutEdges) outCutEdges.insert(ek);
        for (uint32_t vi : localNewVerts) outNewVerts.push_back(vi);
        return true;
    };

    std::set<EdgeKey> allCutEdges;
    std::vector<uint32_t> allNewVerts;
    bool anyConnected = false;

    if (sel.size() == 2) {
        anyConnected = connectPair(sel[0], sel[1], allCutEdges, allNewVerts);
    } else {
        // Order selected vertices by nearest-neighbor chain starting from sel[0]
        std::vector<uint32_t> ordered;
        std::vector<bool> used(sel.size(), false);
        ordered.reserve(sel.size());
        ordered.push_back(sel[0]);
        used[0] = true;
        for (size_t step = 1; step < sel.size(); ++step) {
            const Vec3& lastPos = vertices[ordered.back()];
            float bestD = std::numeric_limits<float>::max();
            size_t bestIdx = 0;
            for (size_t i = 0; i < sel.size(); ++i) {
                if (used[i]) continue;
                float d = lengthSq(vertices[sel[i]] - lastPos);
                if (d < bestD) { bestD = d; bestIdx = i; }
            }
            used[bestIdx] = true;
            ordered.push_back(sel[bestIdx]);
        }
        for (size_t i = 0; i + 1 < ordered.size(); ++i) {
            if (connectPair(ordered[i], ordered[i + 1], allCutEdges, allNewVerts)) {
                anyConnected = true;
            }
        }
    }

    if (!anyConnected) return false;

    ensureSelectionArrays();
    for (const EdgeKey& ek : allCutEdges) {
        selectedEdges.insert(ek);
    }
    for (uint32_t vi : allNewVerts) {
        if (vi < selectedVertices.size()) {
            selectedVertices[vi] = true;
        }
    }
    markDirty();
    return true;
}

bool EditableMesh::dissolveSelected(SelectionMode mode) {
    ensureSelectionArrays();
    const size_t fCount = faces.size();
    const size_t vCount = vertices.size();
    if (fCount < 2 || vCount < 3) return false;

    auto mergeFaceCluster = [](const std::vector<size_t>& clusterFaces, const std::vector<Face>& allFaces, Face& outFace) -> bool {
        if (clusterFaces.size() < 2) return false;
        std::map<std::pair<uint32_t, uint32_t>, int> halfEdges;
        for (size_t fi : clusterFaces) {
            const auto& idx = allFaces[fi].indices;
            const size_t n = idx.size();
            if (n < 3) return false;
            for (size_t i = 0; i < n; ++i) {
                uint32_t a = idx[i];
                uint32_t b = idx[(i + 1) % n];
                if (a == b) continue;
                auto rev = std::make_pair(b, a);
                auto itRev = halfEdges.find(rev);
                if (itRev != halfEdges.end()) {
                    itRev->second -= 1;
                    if (itRev->second == 0) halfEdges.erase(itRev);
                } else {
                    halfEdges[{a, b}] += 1;
                }
            }
        }
        if (halfEdges.size() < 3) return false;

        std::map<uint32_t, uint32_t> nextMap;
        for (const auto& kv : halfEdges) {
            if (kv.second != 1) return false;
            if (nextMap.find(kv.first.first) != nextMap.end()) return false; // non-simple / bowtie
            nextMap[kv.first.first] = kv.first.second;
        }
        if (nextMap.size() < 3) return false;

        const uint32_t start = nextMap.begin()->first;
        uint32_t curr = start;
        outFace = Face{};
        outFace.colorRGBA = allFaces[clusterFaces[0]].colorRGBA;
        outFace.selected = true;
        outFace.indices.reserve(nextMap.size());

        for (size_t step = 0; step < nextMap.size(); ++step) {
            outFace.indices.push_back(curr);
            auto it = nextMap.find(curr);
            if (it == nextMap.end()) return false;
            curr = it->second;
            if (curr == start) break;
        }
        if (curr != start || outFace.indices.size() != nextMap.size() || outFace.indices.size() < 3) {
            return false; // disconnected boundary loop / hole
        }
        return true;
    };

    std::vector<bool> removed(fCount, false);
    std::vector<Face> added;
    bool changed = false;

    if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        std::map<EdgeKey, std::vector<size_t>> selEdgeToFaces;
        std::vector<size_t> selFaces;
        for (size_t fi = 0; fi < fCount; ++fi) {
            if (!faces[fi].selected || faces[fi].indices.size() < 3) continue;
            selFaces.push_back(fi);
            const auto& idx = faces[fi].indices;
            for (size_t i = 0; i < idx.size(); ++i) {
                selEdgeToFaces[EdgeKey(idx[i], idx[(i + 1) % idx.size()])].push_back(fi);
            }
        }
        if (selFaces.size() < 2) return false;

        std::unordered_set<size_t> visited;
        for (size_t seed : selFaces) {
            if (visited.count(seed)) continue;
            std::vector<size_t> comp;
            std::queue<size_t> q;
            q.push(seed);
            visited.insert(seed);
            while (!q.empty()) {
                size_t cur = q.front();
                q.pop();
                comp.push_back(cur);
                const auto& idx = faces[cur].indices;
                for (size_t i = 0; i < idx.size(); ++i) {
                    EdgeKey ek(idx[i], idx[(i + 1) % idx.size()]);
                    auto it = selEdgeToFaces.find(ek);
                    if (it == selEdgeToFaces.end()) continue;
                    for (size_t nb : it->second) {
                        if (visited.insert(nb).second) q.push(nb);
                    }
                }
            }
            if (comp.size() >= 2) {
                Face merged;
                if (mergeFaceCluster(comp, faces, merged)) {
                    for (size_t fi : comp) removed[fi] = true;
                    added.push_back(std::move(merged));
                    changed = true;
                }
            }
        }
    } else if (mode == SelectionMode::EDGE) {
        if (selectedEdges.empty()) return false;
        std::vector<size_t> parent(fCount);
        for (size_t i = 0; i < fCount; ++i) parent[i] = i;
        auto findRoot = [&](size_t x) {
            while (parent[x] != x) { parent[x] = parent[parent[x]]; x = parent[x]; }
            return x;
        };
        auto unite = [&](size_t a, size_t b) {
            size_t ra = findRoot(a), rb = findRoot(b);
            if (ra != rb) parent[rb] = ra;
        };

        std::map<EdgeKey, std::vector<size_t>> edgeToFaces;
        for (size_t fi = 0; fi < fCount; ++fi) {
            const auto& idx = faces[fi].indices;
            for (size_t i = 0; i < idx.size(); ++i) {
                EdgeKey ek(idx[i], idx[(i + 1) % idx.size()]);
                if (selectedEdges.count(ek) > 0) {
                    edgeToFaces[ek].push_back(fi);
                }
            }
        }
        for (const auto& kv : edgeToFaces) {
            if (kv.second.size() == 2) {
                unite(kv.second[0], kv.second[1]);
            }
        }

        std::map<size_t, std::vector<size_t>> groups;
        for (size_t fi = 0; fi < fCount; ++fi) {
            groups[findRoot(fi)].push_back(fi);
        }
        for (const auto& kv : groups) {
            if (kv.second.size() >= 2) {
                Face merged;
                if (mergeFaceCluster(kv.second, faces, merged)) {
                    for (size_t fi : kv.second) removed[fi] = true;
                    added.push_back(std::move(merged));
                    changed = true;
                }
            }
        }
    } else if (mode == SelectionMode::VERTEX) {
        std::vector<bool> isSel(vCount, false);
        bool anySel = false;
        for (size_t i = 0; i < std::min(selectedVertices.size(), vCount); ++i) {
            if (selectedVertices[i]) { isSel[i] = true; anySel = true; }
        }
        if (!anySel) return false;

        std::vector<std::vector<size_t>> vertFaces(vCount);
        for (size_t fi = 0; fi < fCount; ++fi) {
            for (uint32_t v : faces[fi].indices) {
                if (v < vCount) vertFaces[v].push_back(fi);
            }
        }

        std::vector<bool> vertVisited(vCount, false);
        for (size_t vi = 0; vi < vCount; ++vi) {
            if (!isSel[vi] || vertVisited[vi]) continue;
            // Cluster selected vertices that share a face
            std::vector<uint32_t> vComp;
            std::unordered_set<size_t> fSet;
            std::queue<uint32_t> q;
            q.push(static_cast<uint32_t>(vi));
            vertVisited[vi] = true;
            while (!q.empty()) {
                uint32_t curV = q.front();
                q.pop();
                vComp.push_back(curV);
                for (size_t fi : vertFaces[curV]) {
                    fSet.insert(fi);
                    for (uint32_t fv : faces[fi].indices) {
                        if (fv < vCount && isSel[fv] && !vertVisited[fv]) {
                            vertVisited[fv] = true;
                            q.push(fv);
                        }
                    }
                }
            }

            std::vector<size_t> incidentFaces;
            for (size_t fi : fSet) {
                if (!removed[fi]) incidentFaces.push_back(fi);
            }

            if (incidentFaces.size() >= 2) {
                Face merged;
                if (mergeFaceCluster(incidentFaces, faces, merged)) {
                    // Strip any dissolved vertex that still sits on the boundary with degree 2 (clean straight edge)
                    std::vector<uint32_t> cleaned;
                    cleaned.reserve(merged.indices.size());
                    for (uint32_t mv : merged.indices) {
                        if (mv < vCount && isSel[mv]) continue;
                        cleaned.push_back(mv);
                    }
                    if (cleaned.size() >= 3) {
                        merged.indices = std::move(cleaned);
                    }
                    for (size_t fi : incidentFaces) removed[fi] = true;
                    added.push_back(std::move(merged));
                    changed = true;
                }
            } else if (incidentFaces.size() == 1) {
                size_t fi = incidentFaces[0];
                std::vector<uint32_t> cleaned;
                for (uint32_t fv : faces[fi].indices) {
                    if (fv < vCount && isSel[fv]) continue;
                    cleaned.push_back(fv);
                }
                if (cleaned.size() >= 3 && cleaned.size() < faces[fi].indices.size()) {
                    faces[fi].indices = std::move(cleaned);
                    changed = true;
                }
            }
        }
    } else {
        return false;
    }

    if (!changed) return false;

    std::vector<Face> nextFaces;
    nextFaces.reserve(fCount + added.size());
    for (size_t fi = 0; fi < fCount; ++fi) {
        if (!removed[fi]) nextFaces.push_back(std::move(faces[fi]));
    }
    for (Face& af : added) nextFaces.push_back(std::move(af));
    faces = std::move(nextFaces);

    clearSelection();
    compactUnusedVertices();
    ensureSelectionArrays();
    markDirty();
    return true;
}

bool EditableMesh::knifeCutByPlane(
    const Vec3& localPlanePt,
    const Vec3& localPlaneNormal,
    const std::vector<bool>& faceMask
) {
    ensureSelectionArrays();
    const size_t vCount = vertices.size();
    const size_t fCount = faces.size();
    if (vCount < 3 || fCount == 0 || faceMask.size() != fCount) return false;
    if (lengthSq(localPlaneNormal) <= kEps * kEps) return false;
    const Vec3 n = normalize(localPlaneNormal);

    std::vector<float> sd(vCount, 0.0f);
    for (size_t i = 0; i < vCount; ++i) {
        sd[i] = dot(vertices[i] - localPlanePt, n);
    }

    // Create shared split vertices on edges of masked faces crossed strictly by the plane
    std::map<EdgeKey, uint32_t> edgeSplitVert;
    std::vector<uint32_t> newVerts;
    for (size_t fi = 0; fi < fCount; ++fi) {
        if (!faceMask[fi]) continue;
        const auto& idx = faces[fi].indices;
        const size_t fn = idx.size();
        if (fn < 3) continue;
        for (size_t i = 0; i < fn; ++i) {
            uint32_t a = idx[i];
            uint32_t b = idx[(i + 1) % fn];
            if (a >= vCount || b >= vCount || a == b) continue;
            if (sd[a] * sd[b] < -1e-8f) {
                EdgeKey ek(a, b);
                if (edgeSplitVert.find(ek) == edgeSplitVert.end()) {
                    float denom = sd[a] - sd[b];
                    float t = (std::fabs(denom) > 1e-8f) ? std::clamp(sd[a] / denom, 0.0f, 1.0f) : 0.5f;
                    Vec3 pos = vertices[a] * (1.0f - t) + vertices[b] * t;
                    uint32_t nv = static_cast<uint32_t>(vertices.size());
                    vertices.push_back(pos);
                    edgeSplitVert[ek] = nv;
                    newVerts.push_back(nv);
                }
            }
        }
    }

    std::vector<Face> newFaces;
    newFaces.reserve(fCount + edgeSplitVert.size());
    std::set<EdgeKey> newCutEdges;
    bool splitAny = false;

    for (size_t fi = 0; fi < fCount; ++fi) {
        const Face& orig = faces[fi];
        const auto& idx = orig.indices;
        const size_t fn = idx.size();
        if (fn < 3) {
            newFaces.push_back(orig);
            continue;
        }

        // Build augmented ring with any split vertices on shared edges
        std::vector<uint32_t> aug;
        std::vector<size_t> cutPositions;
        aug.reserve(fn + 4);
        for (size_t i = 0; i < fn; ++i) {
            uint32_t a = idx[i];
            uint32_t b = idx[(i + 1) % fn];
            if (faceMask[fi] && a < vCount && std::fabs(sd[a]) <= 1e-4f) {
                cutPositions.push_back(aug.size());
            }
            aug.push_back(a);
            auto it = edgeSplitVert.find(EdgeKey(a, b));
            if (it != edgeSplitVert.end()) {
                if (faceMask[fi]) {
                    cutPositions.push_back(aug.size());
                }
                aug.push_back(it->second);
            }
        }

        if (faceMask[fi] && cutPositions.size() >= 2) {
            // Choose the two cut points farthest apart in 3D
            size_t p0 = cutPositions[0], p1 = cutPositions[1];
            float bestDistSq = -1.0f;
            for (size_t i = 0; i < cutPositions.size(); ++i) {
                for (size_t j = i + 1; j < cutPositions.size(); ++j) {
                    uint32_t va = aug[cutPositions[i]];
                    uint32_t vb = aug[cutPositions[j]];
                    if (va == vb) continue;
                    float dSq = lengthSq(vertices[va] - vertices[vb]);
                    if (dSq > bestDistSq) {
                        bestDistSq = dSq;
                        p0 = cutPositions[i];
                        p1 = cutPositions[j];
                    }
                }
            }

            const size_t an = aug.size();
            const bool nonAdjacent = (p0 != p1) && ((p0 + 1) % an != p1) && ((p1 + 1) % an != p0);
            if (nonAdjacent) {
                Face fA;
                fA.colorRGBA = orig.colorRGBA;
                fA.selected = false;
                for (size_t k = p0; ; k = (k + 1) % an) {
                    fA.indices.push_back(aug[k]);
                    if (k == p1) break;
                }
                Face fB;
                fB.colorRGBA = orig.colorRGBA;
                fB.selected = false;
                for (size_t k = p1; ; k = (k + 1) % an) {
                    fB.indices.push_back(aug[k]);
                    if (k == p0) break;
                }
                if (fA.indices.size() >= 3 && fB.indices.size() >= 3) {
                    newCutEdges.emplace(aug[p0], aug[p1]);
                    newFaces.push_back(std::move(fA));
                    newFaces.push_back(std::move(fB));
                    splitAny = true;
                    continue;
                }
            }
        }

        // Unmasked adjacent face (or masked face with < 2 cut points): preserve inserted edge vertices (zero T-junctions)
        Face kept;
        kept.indices = std::move(aug);
        kept.colorRGBA = orig.colorRGBA;
        kept.selected = orig.selected;
        newFaces.push_back(std::move(kept));
    }

    if (!splitAny) {
        vertices.resize(vCount);
        return false;
    }

    faces = std::move(newFaces);
    ensureSelectionArrays();
    clearSelection();
    selectedEdges = std::move(newCutEdges);
    for (uint32_t nv : newVerts) {
        if (nv < selectedVertices.size()) {
            selectedVertices[nv] = true;
        }
    }
    markDirty();
    return true;
}

bool EditableMesh::mergeSelectedVertices(SelectionMode mode) {
    ensureSelectionArrays();
    std::vector<uint32_t> sel = getSelectedVertexIndices(mode);
    if (sel.size() < 2) return false;

    Vec3 centroid{0.0f, 0.0f, 0.0f};
    for (uint32_t v : sel) {
        centroid += vertices[v];
    }
    centroid /= static_cast<float>(sel.size());

    uint32_t target = sel[0];
    vertices[target] = centroid;

    std::unordered_set<uint32_t> selSet(sel.begin(), sel.end());

    // Remap faces and drop degenerate ones
    std::vector<Face> remaining;
    remaining.reserve(faces.size());
    for (Face& f : faces) {
        for (uint32_t& v : f.indices) {
            if (selSet.count(v)) v = target;
        }
        f.indices = sanitizeFaceIndices(f.indices, vertices.size());
        if (f.indices.size() >= 3 && countUnique(f.indices) >= 3) {
            remaining.push_back(std::move(f));
        }
    }
    faces = std::move(remaining);

    // Remap selected edges
    std::set<EdgeKey> newEdges;
    for (const EdgeKey& e : selectedEdges) {
        uint32_t na = selSet.count(e.a) ? target : e.a;
        uint32_t nb = selSet.count(e.b) ? target : e.b;
        if (na != nb) newEdges.emplace(na, nb);
    }
    selectedEdges = std::move(newEdges);

    std::fill(selectedVertices.begin(), selectedVertices.end(), false);
    if (target < selectedVertices.size()) {
        selectedVertices[target] = true;
    }

    compactUnusedVertices();
    ensureSelectionArrays();
    markDirty();
    return true;
}

int32_t EditableMesh::mergeByDistance(float threshold, SelectionMode mode) {
    ensureSelectionArrays();
    const size_t n = vertices.size();
    if (n <= 1) return 0;

    threshold = std::clamp(threshold, 1e-5f, 10.0f);
    const float threshSq = threshold * threshold;
    const float cellSize = std::max(threshold, 1e-4f);

    std::vector<uint32_t> candidates;
    if (mode != SelectionMode::OBJECT) {
        std::vector<uint32_t> sel = getSelectedVertexIndices(mode);
        if (sel.size() >= 2) {
            candidates = std::move(sel);
        }
    }
    if (candidates.empty()) {
        candidates.reserve(n);
        for (uint32_t i = 0; i < static_cast<uint32_t>(n); ++i) {
            candidates.push_back(i);
        }
    }
    if (candidates.size() < 2) return 0;

    // Disjoint-Set Union (Union-Find) over all vertex indices
    std::vector<uint32_t> parent(n);
    std::vector<uint8_t> rank(n, 0);
    for (size_t i = 0; i < n; ++i) parent[i] = static_cast<uint32_t>(i);

    auto findRoot = [&parent](uint32_t x) {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    };
    auto unite = [&parent, &rank, &findRoot](uint32_t a, uint32_t b) {
        uint32_t ra = findRoot(a);
        uint32_t rb = findRoot(b);
        if (ra == rb) return;
        if (rank[ra] < rank[rb]) std::swap(ra, rb);
        parent[rb] = ra;
        if (rank[ra] == rank[rb]) ++rank[ra];
    };

    struct CellKey {
        int64_t x, y, z;
        bool operator==(const CellKey& o) const { return x == o.x && y == o.y && z == o.z; }
    };
    struct CellKeyHash {
        size_t operator()(const CellKey& k) const {
            size_t h1 = std::hash<int64_t>{}(k.x);
            size_t h2 = std::hash<int64_t>{}(k.y);
            size_t h3 = std::hash<int64_t>{}(k.z);
            return h1 ^ (h2 * 0x9e3779b97f4a7c15ULL + 0x9e3779b9 + (h1 << 6) + (h1 >> 2))
                      ^ (h3 * 0x517cc1b727220a95ULL);
        }
    };
    auto cellCoord = [cellSize](float v) -> int64_t {
        return static_cast<int64_t>(std::floor(v / cellSize));
    };

    std::unordered_map<CellKey, std::vector<uint32_t>, CellKeyHash> grid;
    for (uint32_t vi : candidates) {
        const Vec3& p = vertices[vi];
        const int64_t cx = cellCoord(p.x);
        const int64_t cy = cellCoord(p.y);
        const int64_t cz = cellCoord(p.z);
        for (int64_t dx = -1; dx <= 1; ++dx) {
            for (int64_t dy = -1; dy <= 1; ++dy) {
                for (int64_t dz = -1; dz <= 1; ++dz) {
                    auto it = grid.find({cx + dx, cy + dy, cz + dz});
                    if (it == grid.end()) continue;
                    for (uint32_t other : it->second) {
                        if (lengthSq(vertices[other] - p) <= threshSq) {
                            unite(vi, other);
                        }
                    }
                }
            }
        }
        grid[{cx, cy, cz}].push_back(vi);
    }

    // Aggregate cluster centroids & selection state
    std::unordered_map<uint32_t, Vec3> sumPos;
    std::unordered_map<uint32_t, uint32_t> countPos;
    std::unordered_map<uint32_t, bool> anySelected;
    bool mergedAny = false;

    for (uint32_t vi : candidates) {
        uint32_t root = findRoot(vi);
        if (root != vi) mergedAny = true;
        sumPos[root] += vertices[vi];
        countPos[root] += 1;
        if (vi < selectedVertices.size() && selectedVertices[vi]) {
            anySelected[root] = true;
        }
    }

    if (!mergedAny) return 0;

    for (const auto& kv : countPos) {
        uint32_t root = kv.first;
        uint32_t cnt = kv.second;
        if (cnt >= 2) {
            vertices[root] = sumPos[root] / static_cast<float>(cnt);
            if (root < selectedVertices.size() && anySelected[root]) {
                selectedVertices[root] = true;
            }
        }
    }

    const size_t oldVertCount = vertices.size();

    // Remap faces and drop degenerate faces
    std::vector<Face> remaining;
    remaining.reserve(faces.size());
    for (Face& f : faces) {
        for (uint32_t& v : f.indices) {
            if (v < n) v = findRoot(v);
        }
        f.indices = sanitizeFaceIndices(f.indices, vertices.size());
        if (f.indices.size() >= 3 && countUnique(f.indices) >= 3) {
            remaining.push_back(std::move(f));
        }
    }
    faces = std::move(remaining);

    // Remap selected edges
    std::set<EdgeKey> newEdges;
    for (const EdgeKey& e : selectedEdges) {
        if (e.a < n && e.b < n) {
            uint32_t na = findRoot(e.a);
            uint32_t nb = findRoot(e.b);
            if (na != nb) newEdges.emplace(na, nb);
        }
    }
    selectedEdges = std::move(newEdges);

    compactUnusedVertices();
    ensureSelectionArrays();
    markDirty();

    return static_cast<int32_t>(oldVertCount >= vertices.size() ? (oldVertCount - vertices.size()) : 0);
}

bool EditableMesh::deleteSelected(SelectionMode mode) {
    ensureSelectionArrays();
    size_t oldCount = faces.size();

    if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        faces.erase(
            std::remove_if(faces.begin(), faces.end(), [](const Face& f) { return f.selected; }),
            faces.end()
        );
    } else if (mode == SelectionMode::VERTEX) {
        faces.erase(
            std::remove_if(faces.begin(), faces.end(), [this](const Face& f) {
                for (uint32_t v : f.indices) {
                    if (v < selectedVertices.size() && selectedVertices[v]) return true;
                }
                return false;
            }),
            faces.end()
        );
    } else if (mode == SelectionMode::EDGE) {
        if (selectedEdges.empty()) return false;
        faces.erase(
            std::remove_if(faces.begin(), faces.end(), [this](const Face& f) {
                const size_t n = f.indices.size();
                for (size_t i = 0; i < n; ++i) {
                    EdgeKey ek(f.indices[i], f.indices[(i + 1) % n]);
                    if (selectedEdges.count(ek)) return true;
                }
                return false;
            }),
            faces.end()
        );
    } else {
        return false;
    }

    if (faces.size() == oldCount) return false;

    clearSelection();
    compactUnusedVertices();
    ensureSelectionArrays();
    markDirty();
    return true;
}

bool EditableMesh::loopCutEdgeRing(const EdgeKey& seedEdge, float slideT) {
    ensureSelectionArrays();
    const size_t vCount = vertices.size();
    if (vCount == 0 || faces.empty()) return false;
    if (seedEdge.a >= vCount || seedEdge.b >= vCount || seedEdge.a == seedEdge.b) return false;

    std::map<EdgeKey, std::vector<size_t>> edgeToFaces;
    for (size_t fi = 0; fi < faces.size(); ++fi) {
        const auto& idx = faces[fi].indices;
        const size_t n = idx.size();
        if (n < 3) continue;
        for (size_t i = 0; i < n; ++i) {
            uint32_t a = idx[i];
            uint32_t b = idx[(i + 1) % n];
            if (a < vCount && b < vCount && a != b) {
                edgeToFaces[EdgeKey(a, b)].push_back(fi);
            }
        }
    }

    if (edgeToFaces.find(seedEdge) == edgeToFaces.end()) return false;

    // Oriented BFS across quad edge ring so slideT moves uniformly along every ring edge
    std::map<EdgeKey, std::pair<uint32_t, uint32_t>> oriented;
    std::unordered_set<size_t> ringQuads;
    std::queue<EdgeKey> q;

    oriented[seedEdge] = {seedEdge.a, seedEdge.b};
    q.push(seedEdge);

    while (!q.empty()) {
        const EdgeKey cur = q.front();
        q.pop();
        const auto orient = oriented[cur];
        auto itF = edgeToFaces.find(cur);
        if (itF == edgeToFaces.end()) continue;

        for (size_t fi : itF->second) {
            const auto& fidx = faces[fi].indices;
            if (fidx.size() != 4) continue;

            int ei = -1;
            for (int i = 0; i < 4; ++i) {
                if (EdgeKey(fidx[i], fidx[(i + 1) % 4]) == cur) {
                    ei = i;
                    break;
                }
            }
            if (ei < 0) continue;

            ringQuads.insert(fi);
            const uint32_t a0 = fidx[ei];
            const uint32_t a2 = fidx[(ei + 2) % 4];
            const uint32_t a3 = fidx[(ei + 3) % 4];

            const EdgeKey oppKey(a2, a3);
            if (oriented.find(oppKey) == oriented.end()) {
                // Parallel oriented edge along quad: if a0 == u, then a3 -> a2 matches u -> v
                if (a0 == orient.first) {
                    oriented[oppKey] = {a3, a2};
                } else {
                    oriented[oppKey] = {a2, a3};
                }
                q.push(oppKey);
            }
        }
    }

    if (ringQuads.empty()) return false;

    const float t = std::clamp(slideT, 0.01f, 0.99f);
    std::map<EdgeKey, uint32_t> edgeMidVert;
    std::vector<uint32_t> newVerts;
    newVerts.reserve(oriented.size());

    for (const auto& kv : oriented) {
        const EdgeKey& ek = kv.first;
        const uint32_t u = kv.second.first;
        const uint32_t v = kv.second.second;
        const Vec3 pos = vertices[u] * (1.0f - t) + vertices[v] * t;
        const uint32_t newIdx = static_cast<uint32_t>(vertices.size());
        vertices.push_back(pos);
        edgeMidVert[ek] = newIdx;
        newVerts.push_back(newIdx);
    }

    std::vector<Face> newFaces;
    newFaces.reserve(faces.size() + ringQuads.size());
    std::set<EdgeKey> newCutEdges;

    for (size_t fi = 0; fi < faces.size(); ++fi) {
        const Face& orig = faces[fi];
        const auto& idx = orig.indices;
        const size_t n = idx.size();

        if (n == 4 && ringQuads.count(fi) > 0) {
            int splitEi = -1;
            for (int i = 0; i < 4; ++i) {
                EdgeKey e0(idx[i], idx[(i + 1) % 4]);
                EdgeKey e2(idx[(i + 2) % 4], idx[(i + 3) % 4]);
                if (edgeMidVert.count(e0) > 0 && edgeMidVert.count(e2) > 0) {
                    splitEi = i;
                    break;
                }
            }
            if (splitEi >= 0) {
                const uint32_t a0 = idx[splitEi];
                const uint32_t a1 = idx[(splitEi + 1) % 4];
                const uint32_t a2 = idx[(splitEi + 2) % 4];
                const uint32_t a3 = idx[(splitEi + 3) % 4];
                const uint32_t m01 = edgeMidVert[EdgeKey(a0, a1)];
                const uint32_t m23 = edgeMidVert[EdgeKey(a2, a3)];

                Face f0;
                f0.indices = {a0, m01, m23, a3};
                f0.colorRGBA = orig.colorRGBA;
                f0.selected = false;

                Face f1;
                f1.indices = {m01, a1, a2, m23};
                f1.colorRGBA = orig.colorRGBA;
                f1.selected = false;

                newFaces.push_back(std::move(f0));
                newFaces.push_back(std::move(f1));
                newCutEdges.emplace(m01, m23);
                continue;
            }
        }

        // Non-ring face: insert midpoints on any cut boundary edge to prevent T-junctions
        Face updated;
        updated.colorRGBA = orig.colorRGBA;
        updated.selected = false;
        updated.indices.reserve(n + 2);
        for (size_t i = 0; i < n; ++i) {
            uint32_t va = idx[i];
            uint32_t vb = idx[(i + 1) % n];
            updated.indices.push_back(va);
            auto itM = edgeMidVert.find(EdgeKey(va, vb));
            if (itM != edgeMidVert.end()) {
                updated.indices.push_back(itM->second);
            }
        }
        newFaces.push_back(std::move(updated));
    }

    faces = std::move(newFaces);
    ensureSelectionArrays();
    clearSelection();
    selectedEdges = std::move(newCutEdges);
    for (uint32_t vi : newVerts) {
        if (vi < selectedVertices.size()) {
            selectedVertices[vi] = true;
        }
    }
    markDirty();
    return true;
}

bool EditableMesh::loopCutWithSpread(
    const EdgeKey& seedEdge,
    float slideT,
    float spreadWidth,
    int spreadSegments,
    bool clampOverlap
) {
    if (!loopCutEdgeRing(seedEdge, slideT)) {
        return false;
    }
    if (spreadWidth > 1e-4f) {
        bevelSelected(spreadWidth, SelectionMode::EDGE, std::clamp(spreadSegments, 1, 8), clampOverlap, 0.5f);
    }
    return true;
}

bool EditableMesh::setSelectedEdgeCrease(float crease, SelectionMode mode) {
    ensureSelectionArrays();
    std::set<EdgeKey> target;
    if (mode == SelectionMode::EDGE) {
        for (const EdgeKey& e : selectedEdges) {
            if (e.a < vertices.size() && e.b < vertices.size() && e.a != e.b) {
                target.insert(e);
            }
        }
    } else if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        using DirectedEdge = std::pair<uint32_t, uint32_t>;
        std::set<DirectedEdge> selDirected;
        for (const Face& f : faces) {
            if (!f.selected || f.indices.size() < 3) continue;
            const size_t n = f.indices.size();
            for (size_t i = 0; i < n; ++i) {
                selDirected.emplace(f.indices[i], f.indices[(i + 1) % n]);
            }
        }
        for (const DirectedEdge& de : selDirected) {
            if (selDirected.count({de.second, de.first}) == 0) {
                target.emplace(de.first, de.second);
            }
        }
        if (target.empty()) {
            for (const DirectedEdge& de : selDirected) {
                target.emplace(de.first, de.second);
            }
        }
    } else if (mode == SelectionMode::VERTEX) {
        for (const EdgeKey& e : getUniqueEdges()) {
            if (e.a < selectedVertices.size() && selectedVertices[e.a] &&
                e.b < selectedVertices.size() && selectedVertices[e.b]) {
                target.insert(e);
            }
        }
    } else {
        return false;
    }

    if (target.empty()) return false;
    const float clamped = std::clamp(crease, 0.0f, 1.0f);
    for (const EdgeKey& e : target) {
        if (clamped <= 1e-4f) {
            edgeCreases.erase(e);
        } else {
            edgeCreases[e] = clamped;
        }
    }
    markDirty();
    return true;
}

float EditableMesh::getAverageSelectedEdgeCrease(SelectionMode mode) const {
    std::set<EdgeKey> target;
    if (mode == SelectionMode::EDGE) {
        for (const EdgeKey& e : selectedEdges) {
            if (e.a < vertices.size() && e.b < vertices.size() && e.a != e.b) {
                target.insert(e);
            }
        }
    } else if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        using DirectedEdge = std::pair<uint32_t, uint32_t>;
        std::set<DirectedEdge> selDirected;
        for (const Face& f : faces) {
            if (!f.selected || f.indices.size() < 3) continue;
            const size_t n = f.indices.size();
            for (size_t i = 0; i < n; ++i) {
                selDirected.emplace(f.indices[i], f.indices[(i + 1) % n]);
            }
        }
        for (const DirectedEdge& de : selDirected) {
            if (selDirected.count({de.second, de.first}) == 0) {
                target.emplace(de.first, de.second);
            }
        }
        if (target.empty()) {
            for (const DirectedEdge& de : selDirected) {
                target.emplace(de.first, de.second);
            }
        }
    } else if (mode == SelectionMode::VERTEX) {
        for (const EdgeKey& e : getUniqueEdges()) {
            if (e.a < selectedVertices.size() && selectedVertices[e.a] &&
                e.b < selectedVertices.size() && selectedVertices[e.b]) {
                target.insert(e);
            }
        }
    } else {
        return 0.0f;
    }
    if (target.empty()) return 0.0f;
    float sum = 0.0f;
    for (const EdgeKey& e : target) {
        auto it = edgeCreases.find(e);
        if (it != edgeCreases.end()) sum += std::clamp(it->second, 0.0f, 1.0f);
    }
    return sum / static_cast<float>(target.size());
}

EditableMesh EditableMesh::buildSubdividedCopy(int levels, bool simpleMode) const {
    levels = std::clamp(levels, 0, 4);
    if (levels <= 0 || vertices.empty() || faces.empty()) {
        return *this;
    }

    EditableMesh cur = *this;
    constexpr size_t kMaxSubsurfQuads = 120000;

    for (int lv = 0; lv < levels; ++lv) {
        size_t predictedQuads = 0;
        for (const Face& f : cur.faces) {
            if (f.indices.size() >= 3) predictedQuads += f.indices.size();
        }
        if (predictedQuads == 0 || predictedQuads > kMaxSubsurfQuads) {
            break;
        }

        const size_t vCount = cur.vertices.size();
        const size_t fCount = cur.faces.size();

        std::map<EdgeKey, std::vector<size_t>> edgeToFaces;
        std::vector<std::vector<size_t>> vertToFaces(vCount);
        std::vector<std::vector<EdgeKey>> vertToEdges(vCount);

        for (size_t fi = 0; fi < fCount; ++fi) {
            const auto& idx = cur.faces[fi].indices;
            const size_t k = idx.size();
            if (k < 3) continue;
            for (size_t j = 0; j < k; ++j) {
                const uint32_t va = idx[j];
                const uint32_t vb = idx[(j + 1) % k];
                if (va >= vCount || vb >= vCount || va == vb) continue;
                vertToFaces[va].push_back(fi);
                edgeToFaces[EdgeKey(va, vb)].push_back(fi);
            }
        }
        for (const auto& kv : edgeToFaces) {
            vertToEdges[kv.first.a].push_back(kv.first);
            vertToEdges[kv.first.b].push_back(kv.first);
        }

        // 1. Face Points (F)
        std::vector<Vec3> facePoints(fCount, {0.0f, 0.0f, 0.0f});
        for (size_t fi = 0; fi < fCount; ++fi) {
            const auto& idx = cur.faces[fi].indices;
            if (idx.empty()) continue;
            Vec3 sum{0.0f, 0.0f, 0.0f};
            size_t cnt = 0;
            for (uint32_t vi : idx) {
                if (vi < vCount) { sum += cur.vertices[vi]; ++cnt; }
            }
            if (cnt > 0) facePoints[fi] = sum / static_cast<float>(cnt);
        }

        // 2. Edge Points (E) with boundary & crease handling
        std::map<EdgeKey, Vec3> edgePoints;
        for (const auto& kv : edgeToFaces) {
            const EdgeKey& ek = kv.first;
            const Vec3 mid = (cur.vertices[ek.a] + cur.vertices[ek.b]) * 0.5f;
            if (simpleMode || kv.second.size() != 2) {
                edgePoints[ek] = mid;
            } else {
                const Vec3 fAvg = (facePoints[kv.second[0]] + facePoints[kv.second[1]]) * 0.5f;
                const Vec3 eSmooth = (mid + fAvg) * 0.5f;
                auto itC = cur.edgeCreases.find(ek);
                const float c = (itC != cur.edgeCreases.end()) ? std::clamp(itC->second, 0.0f, 1.0f) : 0.0f;
                edgePoints[ek] = eSmooth * (1.0f - c) + mid * c;
            }
        }

        // 3. Updated Original Vertex Positions (V')
        EditableMesh next;
        next.vertices.resize(vCount);
        next.selectedVertices.assign(vCount, false);
        for (size_t vi = 0; vi < vCount; ++vi) {
            if (vi < cur.selectedVertices.size()) {
                next.selectedVertices[vi] = cur.selectedVertices[vi];
            }
            const Vec3 P = cur.vertices[vi];
            if (simpleMode) {
                next.vertices[vi] = P;
                continue;
            }

            std::vector<uint32_t> boundaryNbs;
            for (const EdgeKey& e : vertToEdges[vi]) {
                auto itEF = edgeToFaces.find(e);
                if (itEF != edgeToFaces.end() && itEF->second.size() == 1) {
                    boundaryNbs.push_back((e.a == vi) ? e.b : e.a);
                }
            }

            if (!boundaryNbs.empty()) {
                if (boundaryNbs.size() == 2 && vertToFaces[vi].size() >= 2) {
                    next.vertices[vi] = P * 0.75f + (cur.vertices[boundaryNbs[0]] + cur.vertices[boundaryNbs[1]]) * 0.125f;
                } else {
                    // Keep Corners on open boundaries (prevents plane/rim shrinkage)
                    next.vertices[vi] = P;
                }
                continue;
            }

            const size_t n = vertToFaces[vi].size();
            const size_t m = vertToEdges[vi].size();
            Vec3 vSmooth = P;
            if (n >= 3 && m >= 3) {
                Vec3 fSum{0.0f, 0.0f, 0.0f};
                for (size_t fi : vertToFaces[vi]) fSum += facePoints[fi];
                const Vec3 fAvg = fSum / static_cast<float>(n);

                Vec3 rSum{0.0f, 0.0f, 0.0f};
                for (const EdgeKey& e : vertToEdges[vi]) {
                    rSum += (cur.vertices[e.a] + cur.vertices[e.b]) * 0.5f;
                }
                const Vec3 rAvg = rSum / static_cast<float>(m);

                vSmooth = (fAvg + rAvg * 2.0f + P * static_cast<float>(static_cast<int>(n) - 3)) / static_cast<float>(n);
            }

            // Blend with Edge Crease rules on interior vertices
            std::vector<std::pair<uint32_t, float>> creasedNbs;
            for (const EdgeKey& e : vertToEdges[vi]) {
                auto itC = cur.edgeCreases.find(e);
                if (itC != cur.edgeCreases.end() && itC->second > 1e-4f) {
                    creasedNbs.emplace_back((e.a == vi) ? e.b : e.a, std::clamp(itC->second, 0.0f, 1.0f));
                }
            }
            if (creasedNbs.size() <= 1) {
                next.vertices[vi] = vSmooth;
            } else if (creasedNbs.size() == 2) {
                const float cAvg = 0.5f * (creasedNbs[0].second + creasedNbs[1].second);
                const Vec3 vCrease = P * 0.75f + (cur.vertices[creasedNbs[0].first] + cur.vertices[creasedNbs[1].first]) * 0.125f;
                next.vertices[vi] = vSmooth * (1.0f - cAvg) + vCrease * cAvg;
            } else {
                float cSum = 0.0f;
                for (const auto& cn : creasedNbs) cSum += cn.second;
                const float cAvg = cSum / static_cast<float>(creasedNbs.size());
                next.vertices[vi] = vSmooth * (1.0f - cAvg) + P * cAvg;
            }
        }

        // 4. Append Face Points & Edge Points and stitch quads [V', E_next, F, E_prev] (CCW outward)
        std::vector<uint32_t> faceVertIdx(fCount, 0);
        for (size_t fi = 0; fi < fCount; ++fi) {
            if (cur.faces[fi].indices.size() < 3) continue;
            faceVertIdx[fi] = static_cast<uint32_t>(next.vertices.size());
            next.vertices.push_back(facePoints[fi]);
            next.selectedVertices.push_back(false);
        }

        std::map<EdgeKey, uint32_t> edgeVertIdx;
        for (const auto& kv : edgePoints) {
            const uint32_t eIdx = static_cast<uint32_t>(next.vertices.size());
            next.vertices.push_back(kv.second);
            next.selectedVertices.push_back(false);
            edgeVertIdx[kv.first] = eIdx;
        }

        next.faces.reserve(predictedQuads);
        for (size_t fi = 0; fi < fCount; ++fi) {
            const Face& f = cur.faces[fi];
            const size_t k = f.indices.size();
            if (k < 3) continue;
            const uint32_t fIdx = faceVertIdx[fi];
            for (size_t j = 0; j < k; ++j) {
                const uint32_t vCur  = f.indices[j];
                const uint32_t vPrev = f.indices[(j + k - 1) % k];
                const uint32_t vNext = f.indices[(j + 1) % k];
                auto itPrev = edgeVertIdx.find(EdgeKey(vPrev, vCur));
                auto itNext = edgeVertIdx.find(EdgeKey(vCur, vNext));
                if (itPrev == edgeVertIdx.end() || itNext == edgeVertIdx.end()) continue;

                Face q;
                q.indices = {vCur, itNext->second, fIdx, itPrev->second};
                q.colorRGBA = f.colorRGBA;
                q.selected = f.selected;
                next.faces.push_back(std::move(q));
            }
        }

        // Propagate edge creases to both split sub-edges
        for (const auto& kv : cur.edgeCreases) {
            if (kv.second <= 1e-4f) continue;
            auto itE = edgeVertIdx.find(kv.first);
            if (itE == edgeVertIdx.end()) continue;
            next.edgeCreases[EdgeKey(kv.first.a, itE->second)] = kv.second;
            next.edgeCreases[EdgeKey(itE->second, kv.first.b)] = kv.second;
        }

        cur = std::move(next);
    }

    cur.ensureSelectionArrays();
    cur.markDirty();
    return cur;
}

EditableMesh EditableMesh::buildMirroredCopy(bool mirrorX) const {
    if (!mirrorX) return *this;

    EditableMesh out = *this;
    const size_t origVertCount = vertices.size();
    const size_t origFaceCount = faces.size();

    std::vector<uint32_t> mirrorVertMap(origVertCount, 0);
    for (size_t i = 0; i < origVertCount; ++i) {
        const Vec3& v = vertices[i];
        if (std::fabs(v.x) <= 1e-4f) {
            mirrorVertMap[i] = static_cast<uint32_t>(i);
        } else {
            uint32_t mi = static_cast<uint32_t>(out.vertices.size());
            out.vertices.push_back({-v.x, v.y, v.z});
            out.selectedVertices.push_back(false);
            mirrorVertMap[i] = mi;
        }
    }

    out.faces.reserve(origFaceCount * 2);
    for (size_t fi = 0; fi < origFaceCount; ++fi) {
        const Face& f = faces[fi];
        if (f.indices.size() < 3) continue;
        Face mf;
        mf.colorRGBA = f.colorRGBA;
        mf.selected = false;
        mf.indices.reserve(f.indices.size());
        // Reverse winding so outward normals remain CCW after X reflection
        for (size_t i = f.indices.size(); i > 0; --i) {
            uint32_t v = f.indices[i - 1];
            if (v < mirrorVertMap.size()) {
                mf.indices.push_back(mirrorVertMap[v]);
            }
        }
        if (mf.indices.size() >= 3) {
            out.faces.push_back(std::move(mf));
        }
    }

    out.edgeCreases.clear();
    for (const auto& kv : edgeCreases) {
        const EdgeKey& e = kv.first;
        if (e.a < mirrorVertMap.size() && e.b < mirrorVertMap.size() && kv.second > 1e-4f) {
            out.edgeCreases[EdgeKey(mirrorVertMap[e.a], mirrorVertMap[e.b])] = kv.second;
        }
    }

    out.ensureSelectionArrays();
    out.markDirty();
    return out;
}

bool EditableMesh::circleSelected(
    SelectionMode mode,
    float influence,
    float radiusScale,
    bool flatten,
    bool regular
) {
    ensureSelectionArrays();
    influence = std::clamp(influence, 0.0f, 1.0f);
    radiusScale = std::clamp(radiusScale, 0.25f, 2.0f);
    const size_t vCount = vertices.size();
    if (vCount < 3 || faces.empty()) return false;

    const std::vector<Vec3> origPos = vertices;

    struct CirclePatch {
        std::vector<uint32_t> loopVerts;
        std::vector<uint32_t> interiorVerts;
        std::map<uint32_t, std::vector<uint32_t>> islandAdj;
        Vec3 planeN{0.0f, 1.0f, 0.0f};
        bool closed = true;
    };

    auto computeNewell = [&](const std::vector<uint32_t>& loop) -> Vec3 {
        Vec3 n{0.0f, 0.0f, 0.0f};
        const size_t ln = loop.size();
        if (ln < 3) return n;
        for (size_t i = 0; i < ln; ++i) {
            const Vec3& p0 = origPos[loop[i]];
            const Vec3& p1 = origPos[loop[(i + 1) % ln]];
            n.x += (p0.y - p1.y) * (p0.z + p1.z);
            n.y += (p0.z - p1.z) * (p0.x + p1.x);
            n.z += (p0.x - p1.x) * (p0.y + p1.y);
        }
        return n;
    };

    std::vector<CirclePatch> patches;

    if (mode == SelectionMode::FACE || mode == SelectionMode::PAINT) {
        std::vector<size_t> selFaces;
        std::unordered_set<size_t> selFaceSet;
        for (size_t fi = 0; fi < faces.size(); ++fi) {
            if (faces[fi].selected && faces[fi].indices.size() >= 3) {
                selFaces.push_back(fi);
                selFaceSet.insert(fi);
            }
        }
        if (selFaces.empty()) return false;

        // Build edge -> selected faces adjacency to partition into connected face patches
        std::map<EdgeKey, std::vector<size_t>> edgeToSelFaces;
        for (size_t fi : selFaces) {
            const auto& idx = faces[fi].indices;
            const size_t fn = idx.size();
            for (size_t i = 0; i < fn; ++i) {
                edgeToSelFaces[EdgeKey(idx[i], idx[(i + 1) % fn])].push_back(fi);
            }
        }

        std::unordered_set<size_t> visitedFaces;
        for (size_t seed : selFaces) {
            if (visitedFaces.count(seed)) continue;

            std::vector<size_t> island;
            std::queue<size_t> q;
            q.push(seed);
            visitedFaces.insert(seed);
            while (!q.empty()) {
                size_t cur = q.front();
                q.pop();
                island.push_back(cur);
                const auto& idx = faces[cur].indices;
                const size_t fn = idx.size();
                for (size_t i = 0; i < fn; ++i) {
                    auto it = edgeToSelFaces.find(EdgeKey(idx[i], idx[(i + 1) % fn]));
                    if (it == edgeToSelFaces.end()) continue;
                    for (size_t nb : it->second) {
                        if (visitedFaces.insert(nb).second) {
                            q.push(nb);
                        }
                    }
                }
            }

            // Count edges inside this island to extract outer boundary loop
            std::map<EdgeKey, int> islandEdgeCount;
            std::unordered_set<uint32_t> islandVerts;
            std::map<uint32_t, std::unordered_set<uint32_t>> islandAdjSet;
            Vec3 nSum{0.0f, 0.0f, 0.0f};
            for (size_t fi : island) {
                nSum += computeFaceNormal(fi);
                const auto& idx = faces[fi].indices;
                const size_t fn = idx.size();
                for (size_t i = 0; i < fn; ++i) {
                    uint32_t a = idx[i];
                    uint32_t b = idx[(i + 1) % fn];
                    if (a >= vCount || b >= vCount) continue;
                    islandEdgeCount[EdgeKey(a, b)]++;
                    islandVerts.insert(a);
                    islandVerts.insert(b);
                    islandAdjSet[a].insert(b);
                    islandAdjSet[b].insert(a);
                }
            }

            std::map<uint32_t, std::vector<uint32_t>> bAdj;
            size_t bEdgeCount = 0;
            for (const auto& kv : islandEdgeCount) {
                if (kv.second == 1) {
                    bAdj[kv.first.a].push_back(kv.first.b);
                    bAdj[kv.first.b].push_back(kv.first.a);
                    bEdgeCount++;
                }
            }
            if (bEdgeCount < 3) continue;

            bool manifoldBoundary = true;
            uint32_t start = 0;
            bool hasStart = false;
            bool closed = true;
            for (const auto& kv : bAdj) {
                if (kv.second.size() > 2) {
                    manifoldBoundary = false;
                    break;
                }
                if (!hasStart) {
                    start = kv.first;
                    hasStart = true;
                }
                if (kv.second.size() == 1 && closed) {
                    start = kv.first;
                    closed = false;
                }
            }
            if (!manifoldBoundary || !hasStart) continue;

            CirclePatch patch;
            patch.closed = closed;
            uint32_t prev = UINT32_MAX;
            uint32_t curr = start;
            std::unordered_set<uint32_t> loopSet;
            for (size_t step = 0; step < bAdj.size(); ++step) {
                patch.loopVerts.push_back(curr);
                loopSet.insert(curr);
                uint32_t next = UINT32_MAX;
                for (uint32_t nb : bAdj[curr]) {
                    if (nb != prev) { next = nb; break; }
                }
                if (next == UINT32_MAX || next == start) break;
                prev = curr;
                curr = next;
            }
            if (patch.loopVerts.size() < 3) continue;

            for (uint32_t v : islandVerts) {
                if (loopSet.count(v) == 0) {
                    patch.interiorVerts.push_back(v);
                }
            }
            for (const auto& kv : islandAdjSet) {
                patch.islandAdj[kv.first].assign(kv.second.begin(), kv.second.end());
            }

            if (lengthSq(nSum) > kEps * kEps) {
                patch.planeN = normalize(nSum);
            } else {
                Vec3 newell = computeNewell(patch.loopVerts);
                if (lengthSq(newell) > kEps * kEps) patch.planeN = normalize(newell);
            }
            patches.push_back(std::move(patch));
        }
    } else if (mode == SelectionMode::EDGE || mode == SelectionMode::VERTEX) {
        std::set<EdgeKey> candEdges;
        if (mode == SelectionMode::EDGE) {
            candEdges = selectedEdges;
        } else {
            for (const EdgeKey& e : getUniqueEdges()) {
                if (e.a < selectedVertices.size() && selectedVertices[e.a] &&
                    e.b < selectedVertices.size() && selectedVertices[e.b]) {
                    candEdges.insert(e);
                }
            }
        }
        if (candEdges.size() < 2) return false;

        std::map<uint32_t, std::vector<uint32_t>> adj;
        for (const EdgeKey& e : candEdges) {
            if (e.a >= vCount || e.b >= vCount) continue;
            adj[e.a].push_back(e.b);
            adj[e.b].push_back(e.a);
        }

        // Precompute edge -> face map for normal fallback
        std::map<EdgeKey, std::vector<size_t>> edgeToFaces;
        for (size_t fi = 0; fi < faces.size(); ++fi) {
            const auto& idx = faces[fi].indices;
            for (size_t i = 0; i < idx.size(); ++i) {
                edgeToFaces[EdgeKey(idx[i], idx[(i + 1) % idx.size()])].push_back(fi);
            }
        }

        std::unordered_set<uint32_t> visited;
        for (const auto& kv : adj) {
            uint32_t seed = kv.first;
            if (visited.count(seed)) continue;

            std::vector<uint32_t> comp;
            std::queue<uint32_t> q;
            q.push(seed);
            visited.insert(seed);
            bool valid = true;
            while (!q.empty()) {
                uint32_t cur = q.front();
                q.pop();
                if (adj[cur].size() > 2) valid = false;
                comp.push_back(cur);
                for (uint32_t nb : adj[cur]) {
                    if (visited.insert(nb).second) q.push(nb);
                }
            }
            if (!valid || comp.size() < 3) continue;

            uint32_t start = comp[0];
            bool closed = true;
            for (uint32_t v : comp) {
                if (adj[v].size() == 1) {
                    start = v;
                    closed = false;
                    break;
                }
            }

            CirclePatch patch;
            patch.closed = closed;
            uint32_t prev = UINT32_MAX;
            uint32_t curr = start;
            for (size_t step = 0; step < comp.size(); ++step) {
                patch.loopVerts.push_back(curr);
                uint32_t next = UINT32_MAX;
                for (uint32_t nb : adj[curr]) {
                    if (nb != prev) { next = nb; break; }
                }
                if (next == UINT32_MAX || next == start) break;
                prev = curr;
                curr = next;
            }
            if (patch.loopVerts.size() < 3) continue;

            Vec3 newell = computeNewell(patch.loopVerts);
            if (lengthSq(newell) > kEps * kEps) {
                patch.planeN = normalize(newell);
            } else {
                Vec3 nSum{0.0f, 0.0f, 0.0f};
                const size_t ln = patch.loopVerts.size();
                for (size_t i = 0; i < (closed ? ln : ln - 1); ++i) {
                    auto itF = edgeToFaces.find(EdgeKey(patch.loopVerts[i], patch.loopVerts[(i + 1) % ln]));
                    if (itF == edgeToFaces.end()) continue;
                    for (size_t fi : itF->second) nSum += computeFaceNormal(fi);
                }
                if (lengthSq(nSum) > kEps * kEps) patch.planeN = normalize(nSum);
                else continue;
            }
            patches.push_back(std::move(patch));
        }
    } else {
        return false;
    }

    if (patches.empty()) return false;

    bool anyModified = false;
    for (const CirclePatch& patch : patches) {
        const size_t ln = patch.loopVerts.size();
        if (ln < 3 || lengthSq(patch.planeN) <= kEps * kEps) continue;
        const Vec3 n = normalize(patch.planeN);

        Vec3 center{0.0f, 0.0f, 0.0f};
        for (uint32_t v : patch.loopVerts) center += origPos[v];
        center /= static_cast<float>(ln);

        // Build orthonormal plane basis (uAxis, vAxis)
        const Vec3 ref = (std::fabs(n.y) < 0.9f) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
        const Vec3 uAxis = normalize(cross(ref, n));
        const Vec3 vAxis = normalize(cross(n, uAxis));

        std::vector<float> px(ln), py(ln), ph(ln), ang(ln);
        float avgR = 0.0f;
        for (size_t i = 0; i < ln; ++i) {
            const Vec3 rel = origPos[patch.loopVerts[i]] - center;
            px[i] = dot(rel, uAxis);
            py[i] = dot(rel, vAxis);
            ph[i] = dot(rel, n);
            const float r = std::hypot(px[i], py[i]);
            avgR += r;
            ang[i] = std::atan2(py[i], px[i]);
        }
        avgR /= static_cast<float>(ln);
        const float targetR = avgR * radiusScale;
        if (targetR <= kEps) continue;

        // Determine loop angular orientation via shoelace signed area
        float area2 = 0.0f;
        for (size_t i = 0; i < ln; ++i) {
            const size_t ni = (i + 1) % ln;
            area2 += px[i] * py[ni] - px[ni] * py[i];
        }
        const float dirSign = (area2 >= 0.0f) ? 1.0f : -1.0f;

        std::vector<float> targetAng(ln);
        if (regular) {
            if (patch.closed) {
                const float step = (2.0f * kPi) / static_cast<float>(ln);
                float sumCos = 0.0f;
                float sumSin = 0.0f;
                for (size_t i = 0; i < ln; ++i) {
                    const float base = ang[i] - dirSign * static_cast<float>(i) * step;
                    sumCos += std::cos(base);
                    sumSin += std::sin(base);
                }
                const float theta0 = std::atan2(sumSin, sumCos);
                for (size_t i = 0; i < ln; ++i) {
                    targetAng[i] = theta0 + dirSign * static_cast<float>(i) * step;
                }
            } else {
                // Open arc: preserve start/end angles and space evenly between them
                float aStart = ang.front();
                float aEnd = ang.back();
                float span = aEnd - aStart;
                while (span > kPi) span -= 2.0f * kPi;
                while (span < -kPi) span += 2.0f * kPi;
                for (size_t i = 0; i < ln; ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(ln - 1);
                    targetAng[i] = aStart + span * t;
                }
            }
        } else {
            targetAng = ang;
        }

        std::unordered_map<uint32_t, Vec3> workPos;
        for (size_t i = 0; i < ln; ++i) {
            const uint32_t v = patch.loopVerts[i];
            Vec3 tgt = center + (uAxis * std::cos(targetAng[i]) + vAxis * std::sin(targetAng[i])) * targetR;
            if (!flatten) {
                tgt += n * ph[i];
            }
            workPos[v] = tgt;
            vertices[v] = lerp(origPos[v], tgt, influence);
        }

        // Harmonic smoothing for interior vertices (e.g. 2x2 = 4 faces, 3x3 = 9 faces, NxN patches)
        if (!patch.interiorVerts.empty()) {
            for (uint32_t iv : patch.interiorVerts) {
                workPos[iv] = origPos[iv];
            }
            for (int iter = 0; iter < 16; ++iter) {
                std::vector<Vec3> nextPos(patch.interiorVerts.size());
                for (size_t idx = 0; idx < patch.interiorVerts.size(); ++idx) {
                    const uint32_t iv = patch.interiorVerts[idx];
                    auto itAdj = patch.islandAdj.find(iv);
                    if (itAdj == patch.islandAdj.end() || itAdj->second.empty()) {
                        nextPos[idx] = workPos[iv];
                        continue;
                    }
                    Vec3 avg{0.0f, 0.0f, 0.0f};
                    int cnt = 0;
                    for (uint32_t nb : itAdj->second) {
                        auto itW = workPos.find(nb);
                        if (itW != workPos.end()) {
                            avg += itW->second;
                            cnt++;
                        }
                    }
                    Vec3 p = (cnt > 0) ? (avg / static_cast<float>(cnt)) : workPos[iv];
                    if (flatten) {
                        p -= n * dot(p - center, n);
                    }
                    nextPos[idx] = p;
                }
                for (size_t idx = 0; idx < patch.interiorVerts.size(); ++idx) {
                    workPos[patch.interiorVerts[idx]] = nextPos[idx];
                }
            }
            for (uint32_t iv : patch.interiorVerts) {
                vertices[iv] = lerp(origPos[iv], workPos[iv], influence);
            }
        }
        anyModified = true;
    }

    if (!anyModified) return false;
    markDirty();
    return true;
}

bool EditableMesh::applySculptDab(
    SculptBrush brush,
    const Vec3& localCenter,
    const Vec3& localNormal,
    float radius,
    float strength,
    bool invert
) {
    if (vertices.empty() || faces.empty()) return false;
    if (radius <= 1e-4f || strength <= 1e-4f) return false;
    if (brush == SculptBrush::GRAB) return false;

    const float r = std::max(radius, 0.01f);
    const float rSq = r * r;
    const float s = std::clamp(strength, 0.0f, 1.0f);
    const float sign = invert ? -1.0f : 1.0f;
    const Vec3 refN = (lengthSq(localNormal) > kEps * kEps) ? normalize(localNormal) : Vec3{0.0f, 1.0f, 0.0f};

    std::vector<std::pair<uint32_t, float>> affected;
    for (uint32_t i = 0; i < static_cast<uint32_t>(vertices.size()); ++i) {
        const float dSq = lengthSq(vertices[i] - localCenter);
        if (dSq >= rSq) continue;
        const float t = dSq / rSq;
        float w = (1.0f - t) * (1.0f - t);
        if (brush != SculptBrush::MASK && i < sculptMask.size()) {
            const float m = std::clamp(sculptMask[i], 0.0f, 1.0f);
            if (m >= 0.99f) continue;
            w *= (1.0f - m);
        }
        if (w > 1e-5f) affected.emplace_back(i, w);
    }
    if (affected.empty()) return false;

    if (brush == SculptBrush::MASK) {
        ensureSelectionArrays();
        const float target = invert ? 0.0f : 1.0f;
        for (const auto& [vi, w] : affected) {
            const float blend = std::clamp(s * w * 0.85f, 0.0f, 1.0f);
            sculptMask[vi] = sculptMask[vi] + (target - sculptMask[vi]) * blend;
        }
        markDirty();
        return true;
    }

    if (brush == SculptBrush::DRAW) {
        const std::vector<Vec3> vNorm = computeVertexNormals();
        Vec3 avgN{0.0f, 0.0f, 0.0f};
        for (const auto& [vi, w] : affected) {
            if (vi < vNorm.size()) avgN += vNorm[vi] * w;
        }
        const Vec3 dir = (lengthSq(avgN) > kEps * kEps) ? normalize(avgN) : refN;
        const float step = sign * s * r * 0.22f;
        for (const auto& [vi, w] : affected) {
            vertices[vi] += dir * (step * w);
        }
    } else if (brush == SculptBrush::INFLATE) {
        // Balloon/bulbous swell: per-vertex normal expansion + slight radial outward push
        const std::vector<Vec3> vNorm = computeVertexNormals();
        const float step = sign * s * r * 0.26f;
        const float radStep = sign * s * 0.12f;
        for (const auto& [vi, w] : affected) {
            const Vec3 n = (vi < vNorm.size() && lengthSq(vNorm[vi]) > kEps * kEps) ? normalize(vNorm[vi]) : refN;
            const Vec3 away = vertices[vi] - localCenter;
            const Vec3 tangOut = away - refN * dot(away, refN);
            vertices[vi] += n * (step * w) + tangOut * (radStep * w);
        }
    } else if (brush == SculptBrush::SMOOTH) {
        // Two-pass Laplacian relaxation for unmistakable smoothing
        std::vector<std::vector<uint32_t>> nbrs(vertices.size());
        for (const Face& f : faces) {
            const size_t n = f.indices.size();
            for (size_t i = 0; i < n; ++i) {
                uint32_t a = f.indices[i];
                uint32_t b = f.indices[(i + 1) % n];
                if (a < vertices.size() && b < vertices.size()) {
                    nbrs[a].push_back(b);
                    nbrs[b].push_back(a);
                }
            }
        }
        std::vector<Vec3> nextPos;
        nextPos.reserve(affected.size());
        for (int pass = 0; pass < 2; ++pass) {
            nextPos.clear();
            for (const auto& [vi, w] : affected) {
                const auto& ns = nbrs[vi];
                if (ns.empty()) {
                    nextPos.push_back(vertices[vi]);
                    continue;
                }
                Vec3 avg{0.0f, 0.0f, 0.0f};
                for (uint32_t nb : ns) avg += vertices[nb];
                avg = avg * (1.0f / static_cast<float>(ns.size()));
                const float f = std::clamp(s * w * 0.72f, 0.0f, 0.90f);
                nextPos.push_back(vertices[vi] + (avg - vertices[vi]) * f);
            }
            for (size_t k = 0; k < affected.size(); ++k) {
                vertices[affected[k].first] = nextPos[k];
            }
        }
    } else if (brush == SculptBrush::FLATTEN) {
        // Project strongly onto the weighted average plane of the brush footprint
        const std::vector<Vec3> vNorm = computeVertexNormals();
        Vec3 avgPos{0.0f, 0.0f, 0.0f};
        Vec3 avgN{0.0f, 0.0f, 0.0f};
        float wSum = 0.0f;
        for (const auto& [vi, w] : affected) {
            avgPos += vertices[vi] * w;
            if (vi < vNorm.size()) avgN += vNorm[vi] * w;
            wSum += w;
        }
        const Vec3 planePos = (wSum > kEps) ? (avgPos * (1.0f / wSum)) : localCenter;
        const Vec3 planeN = (lengthSq(avgN) > kEps * kEps) ? normalize(avgN) : refN;
        for (const auto& [vi, w] : affected) {
            const float dist = dot(vertices[vi] - planePos, planeN);
            const float f = std::clamp(s * w * 0.75f, 0.0f, 0.92f);
            vertices[vi] -= planeN * (dist * f);
        }
    } else if (brush == SculptBrush::CREASE) {
        // Narrow sharp groove + strong inward pinch
        const float pinchFactor = std::clamp(s * 0.50f, 0.0f, 0.70f);
        const float depthStep = -sign * s * r * 0.32f;
        for (const auto& [vi, w] : affected) {
            const float wSharp = w * w;
            const Vec3 toC = localCenter - vertices[vi];
            const Vec3 tang = toC - refN * dot(toC, refN);
            vertices[vi] += tang * (pinchFactor * w) + refN * (depthStep * wSharp);
        }
    } else if (brush == SculptBrush::CLAY_STRIPS) {
        // Flat-top ribbon plateau relative to the weighted average plane
        Vec3 avgPos{0.0f, 0.0f, 0.0f};
        float wSum = 0.0f;
        for (const auto& [vi, w] : affected) {
            avgPos += vertices[vi] * w;
            wSum += w;
        }
        const Vec3 basePos = (wSum > kEps) ? (avgPos * (1.0f / wSum)) : localCenter;
        const Vec3 targetPlanePt = basePos + refN * (sign * s * r * 0.20f);
        for (const auto& [vi, w] : affected) {
            const float dNorm = std::sqrt(std::clamp(lengthSq(vertices[vi] - localCenter) / rSq, 0.0f, 1.0f));
            const float plateau = std::clamp((1.0f - dNorm) * 2.2f, 0.0f, 1.0f);
            const float dist = dot(vertices[vi] - targetPlanePt, refN);
            const float f = std::clamp(s * plateau * 0.70f, 0.0f, 0.90f);
            vertices[vi] -= refN * (dist * f);
        }
    } else if (brush == SculptBrush::PINCH) {
        // Pure strong tangential gather toward brush center (or spread when Subtract)
        const float pinchFactor = sign * std::clamp(s * 0.60f, 0.0f, 0.78f);
        for (const auto& [vi, w] : affected) {
            const Vec3 toC = localCenter - vertices[vi];
            const Vec3 tang = toC - refN * dot(toC, refN);
            vertices[vi] += tang * (pinchFactor * w);
        }
    }

    markDirty();
    return true;
}

void EditableMesh::clearSculptMask() {
    sculptMask.assign(vertices.size(), 0.0f);
    markDirty();
}

bool EditableMesh::remeshUniform(float targetEdgeLen) {
    if (vertices.empty() || faces.empty()) return false;
    const AABB box = computeAABB();
    if (!box.isValid()) return false;
    const float diag = length(box.size());
    if (diag <= 1e-5f) return false;

    // Measure actual max edge length so stretched sculpt meshes always refine cleanly
    float maxEdgeLen = 0.0f;
    for (const Face& f : faces) {
        const size_t n = f.indices.size();
        for (size_t i = 0; i < n; ++i) {
            const uint32_t a = f.indices[i];
            const uint32_t b = f.indices[(i + 1) % n];
            if (a < vertices.size() && b < vertices.size()) {
                const float el = length(vertices[b] - vertices[a]);
                if (el > maxEdgeLen) maxEdgeLen = el;
            }
        }
    }
    if (maxEdgeLen <= 1e-5f) return false;

    constexpr size_t kMaxRemeshFaces = 60000u;
    if (faces.size() >= kMaxRemeshFaces) return false;

    const float target = (targetEdgeLen > 1e-4f)
        ? std::clamp(targetEdgeLen, diag * 0.02f, diag * 0.45f)
        : std::clamp(maxEdgeLen * 0.65f, diag * 0.03f, diag * 0.25f);
    const float splitThreshSq = target * target;

    // Pass 1: Globally mark every edge longer than target ONCE (prevents all T-junction cracks)
    ensureSelectionArrays();
    std::map<EdgeKey, uint32_t> midMap;
    for (const Face& f : faces) {
        const size_t n = f.indices.size();
        for (size_t i = 0; i < n; ++i) {
            const uint32_t a = f.indices[i];
            const uint32_t b = f.indices[(i + 1) % n];
            if (a >= vertices.size() || b >= vertices.size() || a == b) continue;
            if (lengthSq(vertices[b] - vertices[a]) <= splitThreshSq) continue;
            EdgeKey ek(a, b);
            if (midMap.find(ek) != midMap.end()) continue;
            const uint32_t mid = static_cast<uint32_t>(vertices.size());
            vertices.push_back((vertices[a] + vertices[b]) * 0.5f);
            const float mVal = (sculptMask[a] + sculptMask[b]) * 0.5f;
            sculptMask.push_back(mVal);
            selectedVertices.push_back(false);
            midMap[ek] = mid;
        }
    }
    if (midMap.empty()) return false;

    // Pass 2: Conformal subdivision — every neighbor shares the EXACT same edge midpoint vertex
    std::vector<Face> nextFaces;
    nextFaces.reserve(faces.size() * 2u);

    for (const Face& f : faces) {
        const size_t n = f.indices.size();
        if (n < 3) continue;

        int splitCount = 0;
        std::vector<uint32_t> ring;
        ring.reserve(n * 2u);
        for (size_t i = 0; i < n; ++i) {
            const uint32_t a = f.indices[i];
            const uint32_t b = f.indices[(i + 1) % n];
            ring.push_back(a);
            auto it = midMap.find(EdgeKey(a, b));
            if (it != midMap.end()) {
                ring.push_back(it->second);
                ++splitCount;
            }
        }

        if (splitCount == 0) {
            nextFaces.push_back(f);
            continue;
        }

        if (n == 4 && splitCount == 4) {
            // Full quad split -> 4 clean quads
            const uint32_t i0 = ring[0], m01 = ring[1], i1 = ring[2], m12 = ring[3];
            const uint32_t i2 = ring[4], m23 = ring[5], i3 = ring[6], m30 = ring[7];
            const uint32_t c = static_cast<uint32_t>(vertices.size());
            vertices.push_back((vertices[i0] + vertices[i1] + vertices[i2] + vertices[i3]) * 0.25f);
            sculptMask.push_back((sculptMask[i0] + sculptMask[i1] + sculptMask[i2] + sculptMask[i3]) * 0.25f);
            selectedVertices.push_back(false);
            nextFaces.push_back({{i0, m01, c, m30}, f.colorRGBA, false});
            nextFaces.push_back({{m01, i1, m12, c}, f.colorRGBA, false});
            nextFaces.push_back({{c, m12, i2, m23}, f.colorRGBA, false});
            nextFaces.push_back({{m30, c, m23, i3}, f.colorRGBA, false});
        } else if (n == 3 && splitCount == 3) {
            // Full triangle split -> 4 clean triangles
            const uint32_t i0 = ring[0], m01 = ring[1], i1 = ring[2], m12 = ring[3], i2 = ring[4], m20 = ring[5];
            nextFaces.push_back({{i0, m01, m20}, f.colorRGBA, false});
            nextFaces.push_back({{m01, i1, m12}, f.colorRGBA, false});
            nextFaces.push_back({{m20, m12, i2}, f.colorRGBA, false});
            nextFaces.push_back({{m01, m12, m20}, f.colorRGBA, false});
        } else if (ring.size() == 4) {
            // Single split on a triangle -> 2 clean triangles sharing the exact midpoint
            nextFaces.push_back({{ring[0], ring[1], ring[2]}, f.colorRGBA, false});
            nextFaces.push_back({{ring[0], ring[2], ring[3]}, f.colorRGBA, false});
        } else {
            // Partial split on any quad/n-gon -> watertight fan from centroid (ZERO T-junctions)
            Vec3 ctr{0.0f, 0.0f, 0.0f};
            float cm = 0.0f;
            for (uint32_t vi : ring) {
                ctr += vertices[vi];
                cm += sculptMask[vi];
            }
            const float invR = 1.0f / static_cast<float>(ring.size());
            const uint32_t c = static_cast<uint32_t>(vertices.size());
            vertices.push_back(ctr * invR);
            sculptMask.push_back(cm * invR);
            selectedVertices.push_back(false);
            for (size_t i = 0; i < ring.size(); ++i) {
                nextFaces.push_back({{ring[i], ring[(i + 1) % ring.size()], c}, f.colorRGBA, false});
            }
        }
    }

    faces = std::move(nextFaces);
    // Light smoothing pass to relax newly split vertices
    smoothSelected(0.15f, 1, SelectionMode::OBJECT);
    ensureSelectionArrays();
    markDirty();
    return true;
}

EditableMesh EditableMesh::buildArrayCopy(int count, const Vec3& offset) const {
    const int n = std::clamp(count, 1, 20);
    if (n <= 1 || vertices.empty() || faces.empty()) {
        return *this;
    }
    constexpr size_t kMaxArrayVerts = 250000u;
    constexpr size_t kMaxArrayFaces = 250000u;

    EditableMesh out;
    out.vertices.reserve(std::min(vertices.size() * static_cast<size_t>(n), kMaxArrayVerts));
    out.faces.reserve(std::min(faces.size() * static_cast<size_t>(n), kMaxArrayFaces));
    out.selectedVertices.reserve(out.vertices.capacity());
    out.sculptMask.reserve(out.vertices.capacity());

    for (int copy = 0; copy < n; ++copy) {
        if (copy > 0 && (out.vertices.size() + vertices.size() > kMaxArrayVerts ||
                         out.faces.size() + faces.size() > kMaxArrayFaces)) {
            break;
        }
        const uint32_t baseV = static_cast<uint32_t>(out.vertices.size());
        const Vec3 shift = offset * static_cast<float>(copy);
        for (size_t i = 0; i < vertices.size(); ++i) {
            out.vertices.push_back(vertices[i] + shift);
            out.selectedVertices.push_back((copy == 0 && i < selectedVertices.size()) ? selectedVertices[i] : false);
            out.sculptMask.push_back((i < sculptMask.size()) ? sculptMask[i] : 0.0f);
        }
        for (const Face& f : faces) {
            Face nf;
            nf.indices.reserve(f.indices.size());
            for (uint32_t vi : f.indices) {
                nf.indices.push_back(baseV + vi);
            }
            nf.colorRGBA = f.colorRGBA;
            nf.selected = (copy == 0) && f.selected;
            out.faces.push_back(std::move(nf));
        }
    }
    out.ensureSelectionArrays();
    out.markDirty();
    return out;
}

EditableMesh EditableMesh::buildSolidifiedCopy(float thickness, float offset) const {
    EditableMesh out;
    if (vertices.empty() || faces.empty()) return out;

    const float t = std::clamp(thickness, 0.002f, 2.0f);
    const size_t origV = vertices.size();
    const float outerShift = t * (offset + 1.0f) * 0.5f;
    const float innerShift = t * (offset - 1.0f) * 0.5f;

    // Blender-style Even Thickness: solve A * d = rhs per vertex where A = sum(n_f * n_f^T) + lambda*I
    std::vector<std::vector<Vec3>> vertFaceNormals(origV);
    for (size_t fi = 0; fi < faces.size(); ++fi) {
        const Face& f = faces[fi];
        if (f.indices.size() < 3) continue;
        const Vec3 fn = computeFaceNormal(fi);
        if (lengthSq(fn) <= kEps * kEps) continue;
        const Vec3 nn = normalize(fn);
        for (uint32_t vi : f.indices) {
            if (vi < origV) vertFaceNormals[vi].push_back(nn);
        }
    }

    auto solve3x3 = [](const float m[3][3], const Vec3& b, Vec3& outD) -> bool {
        const float c00 = m[1][1] * m[2][2] - m[1][2] * m[2][1];
        const float c01 = -(m[1][0] * m[2][2] - m[1][2] * m[2][0]);
        const float c02 = m[1][0] * m[2][1] - m[1][1] * m[2][0];
        const float det = m[0][0] * c00 + m[0][1] * c01 + m[0][2] * c02;
        if (std::fabs(det) < 1e-8f) return false;
        const float c10 = -(m[0][1] * m[2][2] - m[0][2] * m[2][1]);
        const float c11 = m[0][0] * m[2][2] - m[0][2] * m[2][0];
        const float c12 = -(m[0][0] * m[2][1] - m[0][1] * m[2][0]);
        const float c20 = m[0][1] * m[1][2] - m[0][2] * m[1][1];
        const float c21 = -(m[0][0] * m[1][2] - m[0][2] * m[1][0]);
        const float c22 = m[0][0] * m[1][1] - m[0][1] * m[1][0];
        const float invDet = 1.0f / det;
        outD.x = (c00 * b.x + c10 * b.y + c20 * b.z) * invDet;
        outD.y = (c01 * b.x + c11 * b.y + c21 * b.z) * invDet;
        outD.z = (c02 * b.x + c12 * b.y + c22 * b.z) * invDet;
        return std::isfinite(outD.x) && std::isfinite(outD.y) && std::isfinite(outD.z);
    };

    // Track directed half-edges (a -> b) early so we can detect planar open boundary rims
    std::unordered_map<uint64_t, uint32_t> halfEdgeColor;
    halfEdgeColor.reserve(faces.size() * 4);
    auto packHE = [](uint32_t a, uint32_t b) -> uint64_t {
        return (static_cast<uint64_t>(a) << 32) | static_cast<uint64_t>(b);
    };
    for (const Face& f : faces) {
        const size_t n = f.indices.size();
        if (n < 3) continue;
        for (size_t i = 0; i < n; ++i) {
            halfEdgeColor[packHE(f.indices[i], f.indices[(i + 1) % n])] = f.colorRGBA;
        }
    }

    // Trace open boundary loops and store plane normal for planar loops (keeps vase/cup rims flat)
    std::unordered_map<uint32_t, uint32_t> nextBoundary;
    for (const auto& kv : halfEdgeColor) {
        const uint32_t a = static_cast<uint32_t>(kv.first >> 32);
        const uint32_t b = static_cast<uint32_t>(kv.first & 0xFFFFFFFFu);
        if (halfEdgeColor.find(packHE(b, a)) == halfEdgeColor.end()) {
            nextBoundary[a] = b;
        }
    }

    std::vector<Vec3> boundaryPlaneNormal(origV, {0.0f, 0.0f, 0.0f});
    std::vector<bool> hasBoundaryPlane(origV, false);
    std::unordered_map<uint32_t, bool> visitedBoundary;
    for (const auto& kv : nextBoundary) {
        const uint32_t start = kv.first;
        if (visitedBoundary.count(start)) continue;
        std::vector<uint32_t> loop;
        uint32_t cur = start;
        bool closed = false;
        while (loop.size() <= nextBoundary.size() + 1) {
            if (visitedBoundary.count(cur)) {
                closed = (cur == start);
                break;
            }
            visitedBoundary[cur] = true;
            loop.push_back(cur);
            auto itNext = nextBoundary.find(cur);
            if (itNext == nextBoundary.end()) break;
            cur = itNext->second;
            if (cur == start) {
                closed = true;
                break;
            }
        }
        if (!closed || loop.size() < 3) continue;

        Vec3 centroid{0.0f, 0.0f, 0.0f};
        Vec3 loopN{0.0f, 0.0f, 0.0f};
        const size_t ln = loop.size();
        for (size_t i = 0; i < ln; ++i) {
            const Vec3& a = vertices[loop[i]];
            const Vec3& b = vertices[loop[(i + 1) % ln]];
            centroid += a;
            loopN.x += (a.y - b.y) * (a.z + b.z);
            loopN.y += (a.z - b.z) * (a.x + b.x);
            loopN.z += (a.x - b.x) * (a.y + b.y);
        }
        if (lengthSq(loopN) <= kEps * kEps) continue;
        loopN = normalize(loopN);
        centroid = centroid * (1.0f / static_cast<float>(ln));

        float maxRadius = 0.0f;
        float maxPlaneDist = 0.0f;
        for (uint32_t vi : loop) {
            const Vec3 rel = vertices[vi] - centroid;
            const float r = length(rel);
            const float pd = std::fabs(dot(rel, loopN));
            if (r > maxRadius) maxRadius = r;
            if (pd > maxPlaneDist) maxPlaneDist = pd;
        }
        if (maxRadius > 1e-4f && maxPlaneDist < 0.05f * maxRadius) {
            for (uint32_t vi : loop) {
                if (vi < origV) {
                    boundaryPlaneNormal[vi] = loopN;
                    hasBoundaryPlane[vi] = true;
                }
            }
        }
    }

    out.vertices.resize(origV * 2);
    for (size_t i = 0; i < origV; ++i) {
        Vec3 nSum{0.0f, 0.0f, 0.0f};
        for (const Vec3& fn : vertFaceNormals[i]) nSum += fn;
        const Vec3 nAvg = (lengthSq(nSum) > kEps * kEps) ? normalize(nSum) : Vec3{0.0f, 1.0f, 0.0f};

        constexpr float kLambda = 1e-3f;
        float A[3][3] = {
            {kLambda, 0.0f, 0.0f},
            {0.0f, kLambda, 0.0f},
            {0.0f, 0.0f, kLambda}
        };
        for (const Vec3& fn : vertFaceNormals[i]) {
            A[0][0] += fn.x * fn.x; A[0][1] += fn.x * fn.y; A[0][2] += fn.x * fn.z;
            A[1][0] += fn.y * fn.x; A[1][1] += fn.y * fn.y; A[1][2] += fn.y * fn.z;
            A[2][0] += fn.z * fn.x; A[2][1] += fn.z * fn.y; A[2][2] += fn.z * fn.z;
        }
        const Vec3 rhs = nSum + nAvg * kLambda;

        Vec3 d = nAvg;
        if (!solve3x3(A, rhs, d)) {
            d = nAvg;
        }

        // Keep vertices on planar open rims sliding strictly inside the rim's plane
        if (hasBoundaryPlane[i]) {
            const Vec3& loopN = boundaryPlaneNormal[i];
            const Vec3 dProj = d - loopN * dot(d, loopN);
            const float projLen = length(dProj);
            const float denom = dot(dProj, nAvg);
            if (projLen > 0.25f && denom > 0.25f) {
                d = dProj * (dot(d, nAvg) / denom);
            }
        }

        const float dLen = length(d);
        if (dLen > 2.5f) {
            d = d * (2.5f / dLen);
        }

        out.vertices[i] = vertices[i] + d * outerShift;
        out.vertices[origV + i] = vertices[i] + d * innerShift;
    }

    out.faces.reserve(faces.size() * 2 + 16);
    for (const Face& f : faces) {
        if (f.indices.size() < 3) continue;
        // Outer face
        Face fOut;
        fOut.indices = f.indices;
        fOut.colorRGBA = f.colorRGBA;
        fOut.selected = false;
        out.faces.push_back(std::move(fOut));

        // Inner face (reversed winding)
        Face fIn;
        fIn.indices.reserve(f.indices.size());
        for (auto it = f.indices.rbegin(); it != f.indices.rend(); ++it) {
            fIn.indices.push_back(*it + static_cast<uint32_t>(origV));
        }
        fIn.colorRGBA = f.colorRGBA;
        fIn.selected = false;
        out.faces.push_back(std::move(fIn));
    }

    // Stitch open boundary edges with watertight rim quads
    for (const auto& kv : halfEdgeColor) {
        const uint32_t a = static_cast<uint32_t>(kv.first >> 32);
        const uint32_t b = static_cast<uint32_t>(kv.first & 0xFFFFFFFFu);
        if (halfEdgeColor.find(packHE(b, a)) != halfEdgeColor.end()) continue;
        Face rim;
        rim.indices = {b, a, a + static_cast<uint32_t>(origV), b + static_cast<uint32_t>(origV)};
        rim.colorRGBA = kv.second;
        rim.selected = false;
        out.faces.push_back(std::move(rim));
    }

    out.ensureSelectionArrays();
    out.markDirty();
    return out;
}

void EditableMesh::buildRenderData(
    bool mirrorX,
    bool smoothShading,
    bool isObjectSelected,
    SelectionMode mode,
    RenderMeshData& out,
    bool subsurfEnabled,
    int subsurfLevels,
    bool subsurfSimple,
    bool darkTheme,
    bool solidifyEnabled,
    float solidifyThickness,
    float autoSmoothAngleDeg,
    bool arrayEnabled,
    int arrayCount,
    const Vec3& arrayOffset
) const {
    out.triangles.clear();
    out.wireEdges.clear();
    out.vertices.clear();

    EditableMesh mirrored;
    const EditableMesh& baseMesh = mirrorX ? (mirrored = buildMirroredCopy(true)) : *this;

    const bool useSolidify = solidifyEnabled && solidifyThickness > 1e-4f;
    EditableMesh solidified;
    const EditableMesh& solidMesh = useSolidify
        ? (solidified = baseMesh.buildSolidifiedCopy(solidifyThickness, -1.0f))
        : baseMesh;

    const bool useSubsurf = subsurfEnabled && subsurfLevels > 0;
    EditableMesh subdivided;
    const EditableMesh& subMesh = useSubsurf
        ? (subdivided = solidMesh.buildSubdividedCopy(subsurfLevels, subsurfSimple))
        : solidMesh;

    const bool useArray = arrayEnabled && arrayCount > 1;
    EditableMesh arrayed;
    const EditableMesh& surfaceMesh = useArray
        ? (arrayed = subMesh.buildArrayCopy(arrayCount, arrayOffset))
        : subMesh;

    const bool useAutoSmooth = smoothShading && autoSmoothAngleDeg < 179.0f;
    std::vector<Vec3> vertNormals;
    std::vector<Vec3> faceNormals;
    std::vector<std::vector<size_t>> vertToFaces;
    const float cosThresh = std::cos(degToRad(std::clamp(autoSmoothAngleDeg, 0.0f, 180.0f))) - 1e-5f;

    if (useAutoSmooth) {
        faceNormals.resize(surfaceMesh.faces.size());
        vertToFaces.resize(surfaceMesh.vertices.size());
        for (size_t fi = 0; fi < surfaceMesh.faces.size(); ++fi) {
            faceNormals[fi] = surfaceMesh.computeFaceNormal(fi);
            for (uint32_t vi : surfaceMesh.faces[fi].indices) {
                if (vi < vertToFaces.size()) {
                    vertToFaces[vi].push_back(fi);
                }
            }
        }
    } else if (smoothShading) {
        vertNormals = surfaceMesh.computeVertexNormals();
    }

    // Build shaded triangles from the evaluated surface mesh
    for (size_t fi = 0; fi < surfaceMesh.faces.size(); ++fi) {
        const Face& f = surfaceMesh.faces[fi];
        ColorRGBA col = ColorRGBA::fromU32(f.colorRGBA);
        Vec3 flatN = useAutoSmooth
            ? faceNormals[fi]
            : (smoothShading ? Vec3{0.0f, 1.0f, 0.0f} : surfaceMesh.computeFaceNormal(fi));

        float selFlag = 0.0f;
        if ((mode == SelectionMode::FACE || mode == SelectionMode::PAINT) && f.selected) {
            selFlag = 1.0f;
        } else if (mode == SelectionMode::OBJECT && isObjectSelected) {
            selFlag = 0.35f;
        }

        const bool hasUVs = (f.uvs.size() == f.indices.size());
        const size_t fn = f.indices.size();
        const size_t vc = surfaceMesh.vertices.size();
        if (fn < 3 || f.indices[0] >= vc) continue;
        for (size_t ti = 1; ti + 1 < fn; ++ti) {
            const uint32_t triIdx[3] = {f.indices[0], f.indices[ti], f.indices[ti + 1]};
            const size_t triCorner[3] = {0, ti, ti + 1};
            if (triIdx[1] >= vc || triIdx[2] >= vc) continue;
            for (int k = 0; k < 3; ++k) {
                uint32_t vi = triIdx[k];
                const Vec3& p = surfaceMesh.vertices[vi];
                Vec3 n = flatN;
                if (useAutoSmooth && vi < vertToFaces.size()) {
                    Vec3 sum{0.0f, 0.0f, 0.0f};
                    for (size_t fj : vertToFaces[vi]) {
                        if (dot(faceNormals[fi], faceNormals[fj]) >= cosThresh) {
                            sum += faceNormals[fj];
                        }
                    }
                    if (lengthSq(sum) > kEps * kEps) n = normalize(sum);
                } else if (smoothShading && vi < vertNormals.size()) {
                    n = vertNormals[vi];
                }
                float cr = col.r, cg = col.g, cb = col.b;
                if (mode == SelectionMode::SCULPT && vi < surfaceMesh.sculptMask.size()) {
                    const float mv = std::clamp(surfaceMesh.sculptMask[vi], 0.0f, 1.0f);
                    if (mv > 0.01f) {
                        const float mk = mv * 0.72f;
                        cr = cr * (1.0f - mk) + 0.14f * mk;
                        cg = cg * (1.0f - mk) + 0.14f * mk;
                        cb = cb * (1.0f - mk) + 0.16f * mk;
                    }
                }
                const float uvU = hasUVs ? f.uvs[triCorner[k]].x : 0.0f;
                const float uvV = hasUVs ? f.uvs[triCorner[k]].y : 0.0f;
                out.triangles.push_back({
                    p.x, p.y, p.z,
                    n.x, n.y, n.z,
                    cr, cg, cb, col.a,
                    selFlag,
                    uvU, uvV
                });
            }
        }
    }

    // In Edit mode with Subsurf or Solidify active, draw the low-poly base cage wireframe & vertices
    const bool showBaseCage = (useSubsurf || useSolidify) && isObjectSelected &&
        (mode == SelectionMode::VERTEX || mode == SelectionMode::EDGE || mode == SelectionMode::FACE);
    const EditableMesh& wireMesh = showBaseCage ? baseMesh : surfaceMesh;

    // Build wireframe edges with face-count tracking so open boundary edges pop cleanly
    std::map<EdgeKey, int> edgeFaceCount;
    for (const Face& f : wireMesh.faces) {
        const size_t fn = f.indices.size();
        for (size_t i = 0; i < fn; ++i) {
            edgeFaceCount[EdgeKey(f.indices[i], f.indices[(i + 1) % fn])]++;
        }
    }

    auto edges = wireMesh.getUniqueEdges();
    out.wireEdges.reserve(edges.size() * 2);
    for (const EdgeKey& e : edges) {
        if (e.a >= wireMesh.vertices.size() || e.b >= wireMesh.vertices.size()) continue;
        const Vec3& a = wireMesh.vertices[e.a];
        const Vec3& b = wireMesh.vertices[e.b];

        const bool edgeSelected = (mode == SelectionMode::EDGE && isObjectSelected && wireMesh.selectedEdges.count(e) > 0);
        auto itCrease = wireMesh.edgeCreases.find(e);
        const bool edgeCreased = (itCrease != wireMesh.edgeCreases.end() && itCrease->second > 0.01f);
        auto itCount = edgeFaceCount.find(e);
        const bool isBoundary = (itCount != edgeFaceCount.end() && itCount->second == 1);

        float r, g, bl, al;
        if (edgeSelected) {
            r = 1.0f; g = 0.58f; bl = 0.12f; al = 1.0f;
        } else if (edgeCreased) {
            r = 0.90f; g = 0.32f; bl = 0.96f; al = 0.98f;
        } else if (mode == SelectionMode::OBJECT && isObjectSelected) {
            r = 0.98f; g = 0.56f; bl = 0.16f; al = 0.90f;
        } else if (showBaseCage) {
            // Subdivision Surface base cage: crisp luminous wireframe against dark/light themes
            if (darkTheme) {
                r = 0.78f; g = 0.86f; bl = 0.96f; al = 0.96f;
            } else {
                r = 0.16f; g = 0.24f; bl = 0.40f; al = 0.92f;
            }
        } else if (isBoundary) {
            if (darkTheme) {
                r = 0.74f; g = 0.82f; bl = 0.92f; al = 0.95f;
            } else {
                r = 0.10f; g = 0.13f; bl = 0.18f; al = 0.92f;
            }
        } else {
            if (darkTheme) {
                r = 0.05f; g = 0.07f; bl = 0.10f; al = 0.92f;
            } else {
                r = 0.12f; g = 0.14f; bl = 0.18f; al = 0.86f;
            }
        }

        out.wireEdges.push_back({a.x, a.y, a.z, r, g, bl, al});
        out.wireEdges.push_back({b.x, b.y, b.z, r, g, bl, al});
    }

    // Build vertex points when in VERTEX mode on the active object
    if (mode == SelectionMode::VERTEX && isObjectSelected) {
        out.vertices.reserve(wireMesh.vertices.size());
        for (size_t i = 0; i < wireMesh.vertices.size(); ++i) {
            const Vec3& p = wireMesh.vertices[i];
            bool isSel = (i < wireMesh.selectedVertices.size()) && wireMesh.selectedVertices[i];
            if (isSel) {
                out.vertices.push_back({p.x, p.y, p.z, 1.0f, 0.65f, 0.08f, 1.0f, 11.0f});
            } else if (darkTheme) {
                out.vertices.push_back({p.x, p.y, p.z, 0.86f, 0.91f, 0.98f, 1.0f, 8.5f});
            } else {
                out.vertices.push_back({p.x, p.y, p.z, 0.14f, 0.18f, 0.24f, 1.0f, 8.0f});
            }
        }
    }
}

} // namespace mb
