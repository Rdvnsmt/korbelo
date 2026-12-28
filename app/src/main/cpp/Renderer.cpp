#include "Renderer.h"

#include <android/log.h>
#include <cmath>
#include <cstddef>
#include <unordered_set>
#include <vector>

#define MB_LOG_TAG "KorbeloRenderer"
#define MB_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, MB_LOG_TAG, __VA_ARGS__)

namespace mb {

namespace {

constexpr const char* kBgVertexSrc = R"(#version 300 es
out vec2 vUv;
void main() {
    vec2 pos[3] = vec2[3](
        vec2(-1.0, -1.0),
        vec2( 3.0, -1.0),
        vec2(-1.0,  3.0)
    );
    gl_Position = vec4(pos[gl_VertexID], 0.9999, 1.0);
    vUv = pos[gl_VertexID] * 0.5 + 0.5;
}
)";

constexpr const char* kBgFragmentSrc = R"(#version 300 es
precision mediump float;
in vec2 vUv;
uniform vec3 uBgColor;
out vec4 fragColor;
void main() {
    fragColor = vec4(uBgColor, 1.0);
}
)";

constexpr const char* kMeshVertexSrc = R"(#version 300 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColor;
layout(location = 3) in float aSelected;
layout(location = 4) in vec2 aUv;

uniform mat4 uMVP;
uniform mat4 uModel;
uniform mat4 uNormalMat;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out vec4 vColor;
out float vSelected;
out vec2 vUv;

void main() {
    vec4 worldPos = uModel * vec4(aPos, 1.0);
    vWorldPos = worldPos.xyz;
    vWorldNormal = mat3(uNormalMat) * aNormal;
    vColor = aColor;
    vSelected = aSelected;
    vUv = aUv;
    gl_Position = uMVP * vec4(aPos, 1.0);
}
)";

constexpr const char* kMeshFragmentSrc = R"(#version 300 es
precision mediump float;

in vec3 vWorldPos;
in vec3 vWorldNormal;
in vec4 vColor;
in float vSelected;
in vec2 vUv;

uniform vec3 uCameraPos;
uniform mat4 uView;
uniform float uAlpha;
uniform float uDarkTheme;
uniform int uShadingMode;
uniform int uHasBaseTex;
uniform sampler2D uBaseColorTex;

out vec4 fragColor;

void main() {
    vec3 n = normalize(vWorldNormal);
    vec3 rawN = n;
    if (!gl_FrontFacing) {
        n = -n;
    }
    vec3 viewDir = normalize(uCameraPos - vWorldPos);

    // Sample embedded baseColorTexture when present
    vec3 albedo = (uHasBaseTex != 0) ? (texture(uBaseColorTex, vUv).rgb * vColor.rgb) : vColor.rgb;
    // Base color blended toward Blender selection orange (#FF9429) when selected
    vec3 selOrange = vec3(1.0, 0.5804, 0.1608);
    vec3 baseCol = mix(albedo, selOrange, vSelected > 0.5 ? 0.35 : 0.0);

    if (uShadingMode == 3) {
        // Face Orientation: crisp blue (front) / red (back)
        vec3 foCol = gl_FrontFacing ? vec3(0.18, 0.48, 0.96) : vec3(0.91, 0.25, 0.25);
        float ndl = 0.45 + 0.55 * max(dot(n, normalize(vec3(0.45, 0.78, 0.42))), 0.0);
        fragColor = vec4(foCol * ndl, vColor.a * uAlpha);
        return;
    }

    if (uShadingMode == 1 || uShadingMode == 2) {
        // Procedural MatCap in view space
        vec3 vn = normalize(mat3(uView) * rawN);
        if (!gl_FrontFacing) vn = -vn;
        float lx = vn.x * 0.5 + 0.5;
        float ly = vn.y * 0.5 + 0.5;
        float dome = clamp(vn.z * 0.5 + 0.5, 0.0, 1.0);
        float specSpot = pow(max(dot(vn, normalize(vec3(0.35, 0.55, 0.75))), 0.0), uShadingMode == 1 ? 36.0 : 14.0);
        float rim = pow(clamp(1.0 - max(vn.z, 0.0), 0.0, 1.0), 2.5);
        vec3 mcCol;
        if (uShadingMode == 1) {
            // Silver / Chrome MatCap
            vec3 env = mix(vec3(0.22, 0.25, 0.30), vec3(0.84, 0.88, 0.94), smoothstep(0.18, 0.92, ly * 0.7 + dome * 0.3));
            mcCol = env * (0.65 + 0.35 * lx) + vec3(0.95, 0.97, 1.0) * specSpot * 0.65 + vec3(0.70, 0.78, 0.90) * rim * 0.32;
        } else {
            // Warm Ceramic / Sculpt Clay MatCap
            vec3 env = mix(vec3(0.34, 0.22, 0.17), vec3(0.86, 0.72, 0.62), smoothstep(0.15, 0.90, dome * 0.6 + ly * 0.4));
            mcCol = env + vec3(1.0, 0.94, 0.88) * specSpot * 0.28 + vec3(0.95, 0.84, 0.74) * rim * 0.22;
        }
        vec3 tinted = mix(mcCol, selOrange, vSelected > 0.5 ? 0.30 : 0.0);
        fragColor = vec4(tinted, vColor.a * uAlpha);
        return;
    }

    // Hemisphere ambient light
    float hemi = n.y * 0.5 + 0.5;
    vec3 skyCol = vec3(0.30, 0.34, 0.42);
    vec3 groundCol = vec3(0.14, 0.13, 0.12);
    vec3 ambient = mix(groundCol, skyCol, hemi);

    // Warm key directional light
    vec3 keyDir = normalize(vec3(0.55, 0.80, 0.45));
    float keyDiff = max(dot(n, keyDir), 0.0);
    vec3 keyLight = vec3(1.0, 0.96, 0.90) * keyDiff * 0.78;

    // Cool fill directional light
    vec3 fillDir = normalize(vec3(-0.65, 0.35, -0.40));
    float fillDiff = max(dot(n, fillDir), 0.0);
    vec3 fillLight = vec3(0.55, 0.65, 0.82) * fillDiff * 0.40;

    // Rim light for crisp silhouette readability (stronger on dark themes)
    float rimFactor = pow(clamp(1.0 - max(dot(n, viewDir), 0.0), 0.0, 1.0), 2.3);
    float rimStrength = mix(0.18, 0.48, uDarkTheme);
    vec3 rimLight = vec3(0.80, 0.88, 1.0) * rimFactor * rimStrength;

    // Subtle Blinn-Phong clay specular sheen
    vec3 halfVec = normalize(keyDir + viewDir);
    float spec = pow(max(dot(n, halfVec), 0.0), 28.0) * 0.16;

    vec3 color = baseCol * (ambient + keyLight + fillLight) + rimLight + vec3(spec);
    fragColor = vec4(color, vColor.a * uAlpha);
}
)";

constexpr const char* kLineVertexSrc = R"(#version 300 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColor;

uniform mat4 uMVP;

out vec4 vColor;

void main() {
    vColor = aColor;
    gl_Position = uMVP * vec4(aPos, 1.0);
}
)";

constexpr const char* kLineFragmentSrc = R"(#version 300 es
precision mediump float;
in vec4 vColor;
out vec4 fragColor;
void main() {
    fragColor = vColor;
}
)";

constexpr const char* kPointVertexSrc = R"(#version 300 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColor;
layout(location = 2) in float aSize;

uniform mat4 uMVP;

out vec4 vColor;

void main() {
    vColor = aColor;
    gl_PointSize = aSize;
    gl_Position = uMVP * vec4(aPos, 1.0);
}
)";

constexpr const char* kPointFragmentSrc = R"(#version 300 es
precision mediump float;
in vec4 vColor;
out vec4 fragColor;
void main() {
    float dist = length(gl_PointCoord - vec2(0.5));
    if (dist > 0.5) {
        discard;
    }
    float alpha = vColor.a * smoothstep(0.5, 0.35, dist);
    fragColor = vec4(vColor.rgb, alpha);
}
)";

void pushLine(std::vector<LineVertex>& out, const Vec3& a, const Vec3& b, float r, float g, float bl, float al) {
    out.push_back({a.x, a.y, a.z, r, g, bl, al});
    out.push_back({b.x, b.y, b.z, r, g, bl, al});
}

void pushCircleLines(
    std::vector<LineVertex>& out,
    const Vec3& center,
    const Vec3& u,
    const Vec3& v,
    float radius,
    int segments,
    float r, float g, float b, float a
) {
    for (int i = 0; i < segments; ++i) {
        const float a0 = kTwoPi * static_cast<float>(i) / static_cast<float>(segments);
        const float a1 = kTwoPi * static_cast<float>(i + 1) / static_cast<float>(segments);
        const Vec3 p0 = center + (u * std::cos(a0) + v * std::sin(a0)) * radius;
        const Vec3 p1 = center + (u * std::cos(a1) + v * std::sin(a1)) * radius;
        pushLine(out, p0, p1, r, g, b, a);
    }
}

void pushShadedTri(
    std::vector<LineVertex>& out,
    const Vec3& a,
    const Vec3& b,
    const Vec3& c,
    float r, float g, float bl, float alpha,
    const Vec3& lightDir
) {
    Vec3 n = cross(b - a, c - a);
    const float nLenSq = lengthSq(n);
    float shade = 0.88f;
    if (nLenSq > 1e-10f) {
        n = n / std::sqrt(nLenSq);
        shade = 0.72f + 0.28f * std::clamp(dot(n, lightDir), -1.0f, 1.0f);
    }
    const float sr = std::clamp(r * shade, 0.0f, 1.0f);
    const float sg = std::clamp(g * shade, 0.0f, 1.0f);
    const float sb = std::clamp(bl * shade, 0.0f, 1.0f);
    out.push_back({a.x, a.y, a.z, sr, sg, sb, alpha});
    out.push_back({b.x, b.y, b.z, sr, sg, sb, alpha});
    out.push_back({c.x, c.y, c.z, sr, sg, sb, alpha});
}

void pushFlatQuad(
    std::vector<LineVertex>& out,
    const Vec3& p00,
    const Vec3& p10,
    const Vec3& p11,
    const Vec3& p01,
    float r, float g, float b, float a
) {
    out.push_back({p00.x, p00.y, p00.z, r, g, b, a});
    out.push_back({p10.x, p10.y, p10.z, r, g, b, a});
    out.push_back({p11.x, p11.y, p11.z, r, g, b, a});
    out.push_back({p00.x, p00.y, p00.z, r, g, b, a});
    out.push_back({p11.x, p11.y, p11.z, r, g, b, a});
    out.push_back({p01.x, p01.y, p01.z, r, g, b, a});
}

void pushCylinder(
    std::vector<LineVertex>& out,
    const Vec3& origin,
    const Vec3& axis,
    const Vec3& ortho1,
    const Vec3& ortho2,
    float startT,
    float endT,
    float radius,
    int segs,
    float r, float g, float b, float a,
    const Vec3& lightDir
) {
    const Vec3 pStart = origin + axis * startT;
    const Vec3 pEnd = origin + axis * endT;
    for (int i = 0; i < segs; ++i) {
        const float a0 = kTwoPi * static_cast<float>(i) / static_cast<float>(segs);
        const float a1 = kTwoPi * static_cast<float>(i + 1) / static_cast<float>(segs);
        const Vec3 rad0 = (ortho1 * std::cos(a0) + ortho2 * std::sin(a0)) * radius;
        const Vec3 rad1 = (ortho1 * std::cos(a1) + ortho2 * std::sin(a1)) * radius;
        const Vec3 s0 = pStart + rad0;
        const Vec3 s1 = pStart + rad1;
        const Vec3 e0 = pEnd + rad0;
        const Vec3 e1 = pEnd + rad1;
        pushShadedTri(out, s0, s1, e1, r, g, b, a, lightDir);
        pushShadedTri(out, s0, e1, e0, r, g, b, a, lightDir);
    }
}

void pushCone(
    std::vector<LineVertex>& out,
    const Vec3& origin,
    const Vec3& axis,
    const Vec3& ortho1,
    const Vec3& ortho2,
    float baseT,
    float tipT,
    float baseRadius,
    int segs,
    float r, float g, float b, float a,
    const Vec3& lightDir
) {
    const Vec3 baseCenter = origin + axis * baseT;
    const Vec3 tip = origin + axis * tipT;
    for (int i = 0; i < segs; ++i) {
        const float a0 = kTwoPi * static_cast<float>(i) / static_cast<float>(segs);
        const float a1 = kTwoPi * static_cast<float>(i + 1) / static_cast<float>(segs);
        const Vec3 p0 = baseCenter + (ortho1 * std::cos(a0) + ortho2 * std::sin(a0)) * baseRadius;
        const Vec3 p1 = baseCenter + (ortho1 * std::cos(a1) + ortho2 * std::sin(a1)) * baseRadius;
        pushShadedTri(out, p0, p1, tip, r, g, b, a, lightDir);
        pushShadedTri(out, baseCenter, p1, p0, r, g, b, a, lightDir);
    }
}

void pushSolidCube(
    std::vector<LineVertex>& out,
    const Vec3& center,
    float halfSize,
    float r, float g, float b, float a,
    const Vec3& lightDir
) {
    const float h = halfSize;
    const Vec3 p000{center.x - h, center.y - h, center.z - h};
    const Vec3 p100{center.x + h, center.y - h, center.z - h};
    const Vec3 p110{center.x + h, center.y + h, center.z - h};
    const Vec3 p010{center.x - h, center.y + h, center.z - h};
    const Vec3 p001{center.x - h, center.y - h, center.z + h};
    const Vec3 p101{center.x + h, center.y - h, center.z + h};
    const Vec3 p111{center.x + h, center.y + h, center.z + h};
    const Vec3 p011{center.x - h, center.y + h, center.z + h};
    auto quad = [&](const Vec3& q0, const Vec3& q1, const Vec3& q2, const Vec3& q3) {
        pushShadedTri(out, q0, q1, q2, r, g, b, a, lightDir);
        pushShadedTri(out, q0, q2, q3, r, g, b, a, lightDir);
    };
    quad(p001, p101, p111, p011); // +Z
    quad(p100, p000, p010, p110); // -Z
    quad(p101, p100, p110, p111); // +X
    quad(p000, p001, p011, p010); // -X
    quad(p011, p111, p110, p010); // +Y
    quad(p000, p100, p101, p001); // -Y
}

void pushRingBand(
    std::vector<LineVertex>& out,
    const Vec3& center,
    const Vec3& u,
    const Vec3& v,
    float innerR,
    float outerR,
    int segs,
    float r, float g, float b, float a
) {
    for (int i = 0; i < segs; ++i) {
        const float a0 = kTwoPi * static_cast<float>(i) / static_cast<float>(segs);
        const float a1 = kTwoPi * static_cast<float>(i + 1) / static_cast<float>(segs);
        const Vec3 dir0 = u * std::cos(a0) + v * std::sin(a0);
        const Vec3 dir1 = u * std::cos(a1) + v * std::sin(a1);
        pushFlatQuad(out, center + dir0 * innerR, center + dir1 * innerR, center + dir1 * outerR, center + dir0 * outerR, r, g, b, a);
    }
}

void pushFilledDisc(
    std::vector<LineVertex>& out,
    const Vec3& center,
    const Vec3& u,
    const Vec3& v,
    float radius,
    int segs,
    float r, float g, float b, float a
) {
    for (int i = 0; i < segs; ++i) {
        const float a0 = kTwoPi * static_cast<float>(i) / static_cast<float>(segs);
        const float a1 = kTwoPi * static_cast<float>(i + 1) / static_cast<float>(segs);
        const Vec3 p0 = center + (u * std::cos(a0) + v * std::sin(a0)) * radius;
        const Vec3 p1 = center + (u * std::cos(a1) + v * std::sin(a1)) * radius;
        out.push_back({center.x, center.y, center.z, r, g, b, a});
        out.push_back({p0.x, p0.y, p0.z, r, g, b, a});
        out.push_back({p1.x, p1.y, p1.z, r, g, b, a});
    }
}

void pushPlanarHandle(
    std::vector<LineVertex>& trisOut,
    std::vector<LineVertex>& linesOut,
    const Vec3& origin,
    const Vec3& u,
    const Vec3& v,
    float r0,
    float r1,
    float r, float g, float b,
    float fillAlpha,
    float borderAlpha
) {
    const Vec3 p00 = origin + u * r0 + v * r0;
    const Vec3 p10 = origin + u * r1 + v * r0;
    const Vec3 p11 = origin + u * r1 + v * r1;
    const Vec3 p01 = origin + u * r0 + v * r1;
    pushFlatQuad(trisOut, p00, p10, p11, p01, r, g, b, fillAlpha);
    pushLine(linesOut, p00, p10, r, g, b, borderAlpha);
    pushLine(linesOut, p10, p11, r, g, b, borderAlpha);
    pushLine(linesOut, p11, p01, r, g, b, borderAlpha);
    pushLine(linesOut, p01, p00, r, g, b, borderAlpha);
}

} // namespace

Renderer::~Renderer() {
    resetHandlesNoDelete();
}

void Renderer::resetHandlesNoDelete() {
    bgProgram_ = 0;
    meshProgram_ = 0;
    lineProgram_ = 0;
    pointProgram_ = 0;
    refImgProgram_ = 0;

    meshLocMVP_ = -1;
    meshLocModel_ = -1;
    meshLocNormalMat_ = -1;
    meshLocView_ = -1;
    meshLocCameraPos_ = -1;
    meshLocAlpha_ = -1;
    meshLocDarkTheme_ = -1;
    meshLocShadingMode_ = -1;
    meshLocHasBaseTex_ = -1;
    meshLocBaseTex_ = -1;
    lineLocMVP_ = -1;
    pointLocMVP_ = -1;
    refImgLocMVP_ = -1;
    refImgLocOpacity_ = -1;
    refImgLocTex_ = -1;
    refImgVao_ = 0;
    refImgVbo_ = 0;
    refImgTex_ = 0;
    refImgUploadedVersion_ = 0;

    bgVao_ = 0;
    gridVao_ = 0;
    gridVbo_ = 0;
    gridVertexCount_ = 0;

    gizmoLineVao_ = 0;
    gizmoLineVbo_ = 0;
    gizmoTriVao_ = 0;
    gizmoTriVbo_ = 0;
    gizmoPtVao_ = 0;
    gizmoPtVbo_ = 0;

    meshCache_.clear();
    ready_ = false;
}

GLuint Renderer::compileShader(GLenum type, const char* src) {
    GLuint shader = glCreateShader(type);
    if (!shader) return 0;
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (!compiled) {
        char log[1024]{};
        glGetShaderInfoLog(shader, sizeof(log) - 1, nullptr, log);
        MB_LOGE("Shader compile failed: %s", log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint Renderer::linkProgram(const char* vsSrc, const char* fsSrc) {
    GLuint vs = compileShader(GL_VERTEX_SHADER, vsSrc);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, fsSrc);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return 0;
    }
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[1024]{};
        glGetProgramInfoLog(prog, sizeof(log) - 1, nullptr, log);
        MB_LOGE("Program link failed: %s", log);
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

void Renderer::initShaders() {
    bgProgram_ = linkProgram(kBgVertexSrc, kBgFragmentSrc);
    meshProgram_ = linkProgram(kMeshVertexSrc, kMeshFragmentSrc);
    lineProgram_ = linkProgram(kLineVertexSrc, kLineFragmentSrc);
    pointProgram_ = linkProgram(kPointVertexSrc, kPointFragmentSrc);

    if (meshProgram_) {
        meshLocMVP_ = glGetUniformLocation(meshProgram_, "uMVP");
        meshLocModel_ = glGetUniformLocation(meshProgram_, "uModel");
        meshLocNormalMat_ = glGetUniformLocation(meshProgram_, "uNormalMat");
        meshLocView_ = glGetUniformLocation(meshProgram_, "uView");
        meshLocCameraPos_ = glGetUniformLocation(meshProgram_, "uCameraPos");
        meshLocAlpha_ = glGetUniformLocation(meshProgram_, "uAlpha");
        meshLocDarkTheme_ = glGetUniformLocation(meshProgram_, "uDarkTheme");
        meshLocShadingMode_ = glGetUniformLocation(meshProgram_, "uShadingMode");
        meshLocHasBaseTex_ = glGetUniformLocation(meshProgram_, "uHasBaseTex");
        meshLocBaseTex_ = glGetUniformLocation(meshProgram_, "uBaseColorTex");
    }
    static const char* kRefImgVert = R"(#version 300 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aUv;
uniform mat4 uMVP;
out vec2 vUv;
void main() {
    vUv = aUv;
    gl_Position = uMVP * vec4(aPos, 1.0);
}
)";
    static const char* kRefImgFrag = R"(#version 300 es
precision mediump float;
in vec2 vUv;
uniform sampler2D uTex;
uniform float uOpacity;
out vec4 fragColor;
void main() {
    vec4 c = texture(uTex, vUv);
    fragColor = vec4(c.rgb, c.a * uOpacity);
}
)";
    refImgProgram_ = linkProgram(kRefImgVert, kRefImgFrag);
    if (refImgProgram_) {
        refImgLocMVP_ = glGetUniformLocation(refImgProgram_, "uMVP");
        refImgLocOpacity_ = glGetUniformLocation(refImgProgram_, "uOpacity");
        refImgLocTex_ = glGetUniformLocation(refImgProgram_, "uTex");
    }
    glGenVertexArrays(1, &refImgVao_);
    glGenBuffers(1, &refImgVbo_);
    glBindVertexArray(refImgVao_);
    glBindBuffer(GL_ARRAY_BUFFER, refImgVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(float) * 5, reinterpret_cast<const void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 5, reinterpret_cast<const void*>(sizeof(float) * 3));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    if (lineProgram_) {
        lineLocMVP_ = glGetUniformLocation(lineProgram_, "uMVP");
    }
    if (bgProgram_) {
        bgLocColor_ = glGetUniformLocation(bgProgram_, "uBgColor");
    }
    if (pointProgram_) {
        pointLocMVP_ = glGetUniformLocation(pointProgram_, "uMVP");
    }
}

void Renderer::setViewportBgColor(float r, float g, float b) {
    bgR_ = r;
    bgG_ = g;
    bgB_ = b;
    const float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    const bool wantLightGrid = (lum > 0.5f);
    if (wantLightGrid != lightThemeGrid_) {
        lightThemeGrid_ = wantLightGrid;
        gridDirty_ = true;
    }
}

void Renderer::initGrid() {
    if (gridVbo_) { glDeleteBuffers(1, &gridVbo_); gridVbo_ = 0; }
    if (gridVao_) { glDeleteVertexArrays(1, &gridVao_); gridVao_ = 0; }

    std::vector<LineVertex> verts;
    const int halfExtent = 10;
    const float ext = static_cast<float>(halfExtent);

    for (int i = -halfExtent; i <= halfExtent; ++i) {
        const float f = static_cast<float>(i);
        if (i == 0) {
            // Skip center lines here; draw X (red) and Z (blue) axes distinctly below.
            continue;
        }
        const bool major = (i % 5 == 0);
        const float r = lightThemeGrid_ ? (major ? 0.55f : 0.72f) : (major ? 0.25f : 0.18f);
        const float g = lightThemeGrid_ ? (major ? 0.58f : 0.74f) : (major ? 0.28f : 0.20f);
        const float b = lightThemeGrid_ ? (major ? 0.64f : 0.78f) : (major ? 0.34f : 0.24f);
        const float a = lightThemeGrid_ ? (major ? 0.70f : 0.48f) : (major ? 0.65f : 0.42f);

        pushLine(verts, {f, 0.0f, -ext}, {f, 0.0f, ext}, r, g, b, a);
        pushLine(verts, {-ext, 0.0f, f}, {ext, 0.0f, f}, r, g, b, a);
    }

    // Center X axis (red) and Z axis (blue)
    pushLine(verts, {-ext, 0.0f, 0.0f}, {ext, 0.0f, 0.0f}, 0.88f, 0.32f, 0.32f, 0.85f);
    pushLine(verts, {0.0f, 0.0f, -ext}, {0.0f, 0.0f, ext}, 0.29f, 0.56f, 0.91f, 0.85f);

    gridVertexCount_ = static_cast<GLsizei>(verts.size());

    glGenVertexArrays(1, &gridVao_);
    glGenBuffers(1, &gridVbo_);
    glBindVertexArray(gridVao_);
    glBindBuffer(GL_ARRAY_BUFFER, gridVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(LineVertex)), verts.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LineVertex), reinterpret_cast<const void*>(offsetof(LineVertex, px)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(LineVertex), reinterpret_cast<const void*>(offsetof(LineVertex, r)));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Renderer::initGizmoBuffers() {
    glGenVertexArrays(1, &gizmoLineVao_);
    glGenBuffers(1, &gizmoLineVbo_);
    glBindVertexArray(gizmoLineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, gizmoLineVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LineVertex), reinterpret_cast<const void*>(offsetof(LineVertex, px)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(LineVertex), reinterpret_cast<const void*>(offsetof(LineVertex, r)));
    glBindVertexArray(0);

    glGenVertexArrays(1, &gizmoTriVao_);
    glGenBuffers(1, &gizmoTriVbo_);
    glBindVertexArray(gizmoTriVao_);
    glBindBuffer(GL_ARRAY_BUFFER, gizmoTriVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LineVertex), reinterpret_cast<const void*>(offsetof(LineVertex, px)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(LineVertex), reinterpret_cast<const void*>(offsetof(LineVertex, r)));
    glBindVertexArray(0);

    glGenVertexArrays(1, &gizmoPtVao_);
    glGenBuffers(1, &gizmoPtVbo_);
    glBindVertexArray(gizmoPtVao_);
    glBindBuffer(GL_ARRAY_BUFFER, gizmoPtVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(PointVertex), reinterpret_cast<const void*>(offsetof(PointVertex, px)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(PointVertex), reinterpret_cast<const void*>(offsetof(PointVertex, r)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(PointVertex), reinterpret_cast<const void*>(offsetof(PointVertex, size)));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Renderer::onSurfaceCreated() {
    // Context may have been lost; never delete old handles here.
    resetHandlesNoDelete();

    initShaders();
    glGenVertexArrays(1, &bgVao_);
    initGrid();
    initGizmoBuffers();

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);

    ready_ = (bgProgram_ != 0 && meshProgram_ != 0 && lineProgram_ != 0 && pointProgram_ != 0);
}

void Renderer::onSurfaceChanged(int width, int height) {
    width_ = (width > 1) ? width : 1;
    height_ = (height > 1) ? height : 1;
    glViewport(0, 0, width_, height_);
}

void Renderer::deleteCacheEntry(CachedObjectBuffers& entry) {
    if (entry.triVbo) glDeleteBuffers(1, &entry.triVbo);
    if (entry.triVao) glDeleteVertexArrays(1, &entry.triVao);
    if (entry.lineVbo) glDeleteBuffers(1, &entry.lineVbo);
    if (entry.lineVao) glDeleteVertexArrays(1, &entry.lineVao);
    if (entry.ptVbo) glDeleteBuffers(1, &entry.ptVbo);
    if (entry.ptVao) glDeleteVertexArrays(1, &entry.ptVao);
    if (entry.baseTex) glDeleteTextures(1, &entry.baseTex);
    entry = CachedObjectBuffers{};
}

void Renderer::uploadObjectCache(
    CachedObjectBuffers& cache,
    const SceneObject& obj,
    bool isSelected,
    SelectionMode mode
) {
    RenderMeshData data;
    obj.mesh.buildRenderData(
        obj.mirrorX,
        obj.smoothShading,
        isSelected,
        mode,
        data,
        obj.subsurfEnabled,
        obj.subsurfLevels,
        obj.subsurfSimple,
        !lightThemeGrid_,
        obj.solidifyEnabled,
        obj.solidifyThickness,
        obj.autoSmoothAngleDeg,
        obj.arrayEnabled,
        obj.arrayCount,
        obj.arrayOffset
    );

    if (!cache.initialized) {
        glGenVertexArrays(1, &cache.triVao);
        glGenBuffers(1, &cache.triVbo);
        glBindVertexArray(cache.triVao);
        glBindBuffer(GL_ARRAY_BUFFER, cache.triVbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(RenderVertex), reinterpret_cast<const void*>(offsetof(RenderVertex, px)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(RenderVertex), reinterpret_cast<const void*>(offsetof(RenderVertex, nx)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(RenderVertex), reinterpret_cast<const void*>(offsetof(RenderVertex, r)));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(RenderVertex), reinterpret_cast<const void*>(offsetof(RenderVertex, selected)));
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, sizeof(RenderVertex), reinterpret_cast<const void*>(offsetof(RenderVertex, u)));

        glGenVertexArrays(1, &cache.lineVao);
        glGenBuffers(1, &cache.lineVbo);
        glBindVertexArray(cache.lineVao);
        glBindBuffer(GL_ARRAY_BUFFER, cache.lineVbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LineVertex), reinterpret_cast<const void*>(offsetof(LineVertex, px)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(LineVertex), reinterpret_cast<const void*>(offsetof(LineVertex, r)));

        glGenVertexArrays(1, &cache.ptVao);
        glGenBuffers(1, &cache.ptVbo);
        glBindVertexArray(cache.ptVao);
        glBindBuffer(GL_ARRAY_BUFFER, cache.ptVbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(PointVertex), reinterpret_cast<const void*>(offsetof(PointVertex, px)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(PointVertex), reinterpret_cast<const void*>(offsetof(PointVertex, r)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(PointVertex), reinterpret_cast<const void*>(offsetof(PointVertex, size)));

        glBindVertexArray(0);
        cache.initialized = true;
    }

    auto uploadBuffer = [](GLuint vbo, const void* ptr, size_t bytes, size_t& capacityBytes) {
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        if (bytes == 0) {
            return;
        }
        if (bytes <= capacityBytes && capacityBytes <= bytes * 4u) {
            glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(bytes), ptr);
        } else {
            // Allocate with slight headroom when growing so sculpt/edit drags avoid frequent reallocations
            const size_t allocBytes = (bytes > capacityBytes) ? (bytes + bytes / 4u) : bytes;
            glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(allocBytes), nullptr, GL_DYNAMIC_DRAW);
            glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(bytes), ptr);
            capacityBytes = allocBytes;
        }
    };

    cache.triCount = static_cast<GLsizei>(data.triangles.size());
    uploadBuffer(
        cache.triVbo,
        data.triangles.empty() ? nullptr : data.triangles.data(),
        data.triangles.size() * sizeof(RenderVertex),
        cache.triCapacityBytes
    );

    cache.lineCount = static_cast<GLsizei>(data.wireEdges.size());
    uploadBuffer(
        cache.lineVbo,
        data.wireEdges.empty() ? nullptr : data.wireEdges.data(),
        data.wireEdges.size() * sizeof(LineVertex),
        cache.lineCapacityBytes
    );

    cache.ptCount = static_cast<GLsizei>(data.vertices.size());
    uploadBuffer(
        cache.ptVbo,
        data.vertices.empty() ? nullptr : data.vertices.data(),
        data.vertices.size() * sizeof(PointVertex),
        cache.ptCapacityBytes
    );
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    cache.dirtyVersion = obj.mesh.dirtyVersion;
    cache.mirrorX = obj.mirrorX;
    cache.smoothShading = obj.smoothShading;
    cache.autoSmoothAngleDeg = obj.autoSmoothAngleDeg;
    cache.solidifyEnabled = obj.solidifyEnabled;
    cache.solidifyThickness = obj.solidifyThickness;
    cache.subsurfEnabled = obj.subsurfEnabled;
    cache.subsurfLevels = obj.subsurfLevels;
    cache.subsurfSimple = obj.subsurfSimple;
    cache.arrayEnabled = obj.arrayEnabled;
    cache.arrayCount = obj.arrayCount;
    cache.arrayOffset = obj.arrayOffset;
    cache.darkTheme = !lightThemeGrid_;
    cache.isSelected = isSelected;
    cache.selectionMode = mode;
}

void Renderer::drawBackground() {
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glUseProgram(bgProgram_);
    if (bgLocColor_ >= 0) {
        glUniform3f(bgLocColor_, bgR_, bgG_, bgB_);
    }
    glBindVertexArray(bgVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

void Renderer::drawGrid(const Mat4& vp) {
    if (gridVertexCount_ <= 0 || !lineProgram_) return;
    glUseProgram(lineProgram_);
    glUniformMatrix4fv(lineLocMVP_, 1, GL_FALSE, vp.data());
    glBindVertexArray(gridVao_);
    glLineWidth(1.0f);
    glDrawArrays(GL_LINES, 0, gridVertexCount_);
    glBindVertexArray(0);
}

void Renderer::drawReferenceImage(const Mat4& vp, const RefImageState& refImage) {
    if (!refImage.enabled || refImage.rgba.empty() || refImage.width <= 0 || refImage.height <= 0 || !refImgProgram_) {
        return;
    }
    if (refImgTex_ == 0) {
        glGenTextures(1, &refImgTex_);
        glBindTexture(GL_TEXTURE_2D, refImgTex_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        refImgUploadedVersion_ = 0;
    } else {
        glBindTexture(GL_TEXTURE_2D, refImgTex_);
    }
    if (refImgUploadedVersion_ != refImage.version) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, refImage.width, refImage.height, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, refImage.rgba.data());
        refImgUploadedVersion_ = refImage.version;
    }

    const float aspect = static_cast<float>(refImage.width) / static_cast<float>(std::max(1, refImage.height));
    const float halfH = std::clamp(refImage.scale, 0.5f, 20.0f) * 0.5f;
    const float halfW = halfH * aspect;

    // 6 vertices (x, y, z, u, v)
    float verts[30];
    auto setV = [&](int i, float x, float y, float z, float u, float v) {
        verts[i * 5 + 0] = x;
        verts[i * 5 + 1] = y;
        verts[i * 5 + 2] = z;
        verts[i * 5 + 3] = u;
        verts[i * 5 + 4] = v;
    };
    if (refImage.axis == 1) {
        // Right plane (YZ at x = 0)
        setV(0, 0.0f, -halfH, -halfW, 0.0f, 1.0f);
        setV(1, 0.0f, -halfH,  halfW, 1.0f, 1.0f);
        setV(2, 0.0f,  halfH,  halfW, 1.0f, 0.0f);
        setV(3, 0.0f, -halfH, -halfW, 0.0f, 1.0f);
        setV(4, 0.0f,  halfH,  halfW, 1.0f, 0.0f);
        setV(5, 0.0f,  halfH, -halfW, 0.0f, 0.0f);
    } else if (refImage.axis == 2) {
        // Top plane (XZ at y = 0.01)
        setV(0, -halfW, 0.01f,  halfH, 0.0f, 1.0f);
        setV(1,  halfW, 0.01f,  halfH, 1.0f, 1.0f);
        setV(2,  halfW, 0.01f, -halfH, 1.0f, 0.0f);
        setV(3, -halfW, 0.01f,  halfH, 0.0f, 1.0f);
        setV(4,  halfW, 0.01f, -halfH, 1.0f, 0.0f);
        setV(5, -halfW, 0.01f, -halfH, 0.0f, 0.0f);
    } else {
        // Front plane (XY at z = 0)
        setV(0, -halfW, -halfH, 0.0f, 0.0f, 1.0f);
        setV(1,  halfW, -halfH, 0.0f, 1.0f, 1.0f);
        setV(2,  halfW,  halfH, 0.0f, 1.0f, 0.0f);
        setV(3, -halfW, -halfH, 0.0f, 0.0f, 1.0f);
        setV(4,  halfW,  halfH, 0.0f, 1.0f, 0.0f);
        setV(5, -halfW,  halfH, 0.0f, 0.0f, 0.0f);
    }

    glUseProgram(refImgProgram_);
    glUniformMatrix4fv(refImgLocMVP_, 1, GL_FALSE, vp.data());
    glUniform1f(refImgLocOpacity_, std::clamp(refImage.opacity, 0.05f, 1.0f));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, refImgTex_);
    if (refImgLocTex_ >= 0) glUniform1i(refImgLocTex_, 0);

    glDepthMask(GL_FALSE);
    glBindVertexArray(refImgVao_);
    glBindBuffer(GL_ARRAY_BUFFER, refImgVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDepthMask(GL_TRUE);
}

void Renderer::drawGizmo(const Mat4& vp, const GizmoRenderState& gizmo) {
    if (!gizmo.visible || gizmo.tool == ToolType::SELECT) return;

    const float len = std::max(gizmo.scale, 0.2f);
    const Vec3 o = gizmo.origin;
    const Vec3 lightDir = normalize(gizmo.camRight * 0.35f + gizmo.camUp * 0.72f + cross(gizmo.camRight, gizmo.camUp) * 0.60f);

    auto axisColor = [&](GizmoAxis axis, float r, float g, float b, float& outR, float& outG, float& outB) {
        if (gizmo.activeAxis == axis) {
            outR = 1.00f;
            outG = 0.85f;
            outB = 0.30f;
        } else {
            outR = r;
            outG = g;
            outB = b;
        }
    };

    // Refined Blender 4.x axis palette
    float xr, xg, xb, yr, yg, yb, zr, zg, zb;
    axisColor(GizmoAxis::X, 0.95f, 0.29f, 0.34f, xr, xg, xb);
    axisColor(GizmoAxis::Y, 0.32f, 0.77f, 0.29f, yr, yg, yb);
    axisColor(GizmoAxis::Z, 0.24f, 0.55f, 0.99f, zr, zg, zb);

    const float nr = lightThemeGrid_ ? 0.20f : 0.92f;
    const float ng = lightThemeGrid_ ? 0.23f : 0.94f;
    const float nb = lightThemeGrid_ ? 0.28f : 0.98f;

    std::vector<LineVertex> opaqueTris;
    std::vector<LineVertex> transTris;
    std::vector<LineVertex> lines;

    const Vec3 ax{1.0f, 0.0f, 0.0f};
    const Vec3 ay{0.0f, 1.0f, 0.0f};
    const Vec3 az{0.0f, 0.0f, 1.0f};

    if (gizmo.tool == ToolType::MOVE) {
        const float shaftStart = len * 0.09f;
        const float shaftEnd = len * 0.76f;
        const float shaftR = len * 0.017f;
        const float coneBase = len * 0.75f;
        const float coneR = len * 0.066f;

        pushCylinder(opaqueTris, o, ax, ay, az, shaftStart, shaftEnd, shaftR, 10, xr, xg, xb, 1.0f, lightDir);
        pushCone(opaqueTris, o, ax, ay, az, coneBase, len, coneR, 14, xr, xg, xb, 1.0f, lightDir);

        pushCylinder(opaqueTris, o, ay, az, ax, shaftStart, shaftEnd, shaftR, 10, yr, yg, yb, 1.0f, lightDir);
        pushCone(opaqueTris, o, ay, az, ax, coneBase, len, coneR, 14, yr, yg, yb, 1.0f, lightDir);

        pushCylinder(opaqueTris, o, az, ax, ay, shaftStart, shaftEnd, shaftR, 10, zr, zg, zb, 1.0f, lightDir);
        pushCone(opaqueTris, o, az, ax, ay, coneBase, len, coneR, 14, zr, zg, zb, 1.0f, lightDir);

        // Sleek translucent filled 2-axis planar Move squares with single crisp border
        float xyr, xyg, xyb, xzr, xzg, xzb, yzr, yzg, yzb;
        axisColor(GizmoAxis::XY, 0.24f, 0.55f, 0.99f, xyr, xyg, xyb);
        axisColor(GizmoAxis::XZ, 0.32f, 0.77f, 0.29f, xzr, xzg, xzb);
        axisColor(GizmoAxis::YZ, 0.95f, 0.29f, 0.34f, yzr, yzg, yzb);
        pushPlanarHandle(transTris, lines, o, ax, ay, len * 0.30f, len * 0.56f, xyr, xyg, xyb,
                         gizmo.activeAxis == GizmoAxis::XY ? 0.55f : 0.28f, 0.92f);
        pushPlanarHandle(transTris, lines, o, ax, az, len * 0.30f, len * 0.56f, xzr, xzg, xzb,
                         gizmo.activeAxis == GizmoAxis::XZ ? 0.55f : 0.28f, 0.92f);
        pushPlanarHandle(transTris, lines, o, ay, az, len * 0.30f, len * 0.56f, yzr, yzg, yzb,
                         gizmo.activeAxis == GizmoAxis::YZ ? 0.55f : 0.28f, 0.92f);

        // Subtle camera-facing center pivot ring
        pushRingBand(transTris, o, gizmo.camRight, gizmo.camUp, len * 0.045f, len * 0.068f, 24, nr, ng, nb, 0.90f);
    } else if (gizmo.tool == ToolType::ROTATE) {
        const float radius = len * 0.85f;
        pushCircleLines(lines, o, ay, az, radius, 64, xr, xg, xb, 0.96f);
        pushCircleLines(lines, o, az, ax, radius, 64, yr, yg, yb, 0.96f);
        pushCircleLines(lines, o, ax, ay, radius, 64, zr, zg, zb, 0.96f);
        pushRingBand(transTris, o, gizmo.camRight, gizmo.camUp, len * 0.045f, len * 0.065f, 24, nr, ng, nb, 0.88f);
    } else if (gizmo.tool == ToolType::SCALE) {
        const float shaftStart = len * 0.22f;
        const float shaftEnd = len * 0.88f;
        const float shaftR = len * 0.017f;
        const float cubeCenter = len * 0.94f;
        const float cubeHalf = len * 0.056f;

        pushCylinder(opaqueTris, o, ax, ay, az, shaftStart, shaftEnd, shaftR, 10, xr, xg, xb, 1.0f, lightDir);
        pushSolidCube(opaqueTris, o + ax * cubeCenter, cubeHalf, xr, xg, xb, 1.0f, lightDir);

        pushCylinder(opaqueTris, o, ay, az, ax, shaftStart, shaftEnd, shaftR, 10, yr, yg, yb, 1.0f, lightDir);
        pushSolidCube(opaqueTris, o + ay * cubeCenter, cubeHalf, yr, yg, yb, 1.0f, lightDir);

        pushCylinder(opaqueTris, o, az, ax, ay, shaftStart, shaftEnd, shaftR, 10, zr, zg, zb, 1.0f, lightDir);
        pushSolidCube(opaqueTris, o + az * cubeCenter, cubeHalf, zr, zg, zb, 1.0f, lightDir);

        // Sleek translucent filled 2-axis planar Scale squares with single crisp border
        float xyr, xyg, xyb, xzr, xzg, xzb, yzr, yzg, yzb, ur, ug, ub;
        axisColor(GizmoAxis::XY, 0.24f, 0.55f, 0.99f, xyr, xyg, xyb);
        axisColor(GizmoAxis::XZ, 0.32f, 0.77f, 0.29f, xzr, xzg, xzb);
        axisColor(GizmoAxis::YZ, 0.95f, 0.29f, 0.34f, yzr, yzg, yzb);
        axisColor(GizmoAxis::FREE, nr, ng, nb, ur, ug, ub);

        pushPlanarHandle(transTris, lines, o, ax, ay, len * 0.32f, len * 0.56f, xyr, xyg, xyb,
                         gizmo.activeAxis == GizmoAxis::XY ? 0.55f : 0.28f, 0.92f);
        pushPlanarHandle(transTris, lines, o, ax, az, len * 0.32f, len * 0.56f, xzr, xzg, xzb,
                         gizmo.activeAxis == GizmoAxis::XZ ? 0.55f : 0.28f, 0.92f);
        pushPlanarHandle(transTris, lines, o, ay, az, len * 0.32f, len * 0.56f, yzr, yzg, yzb,
                         gizmo.activeAxis == GizmoAxis::YZ ? 0.55f : 0.28f, 0.92f);

        // Smooth camera-facing uniform 3-axis Scale ring band + subtle inner disc
        pushFilledDisc(transTris, o, gizmo.camRight, gizmo.camUp, len * 0.195f, 36, ur, ug, ub,
                       gizmo.activeAxis == GizmoAxis::FREE ? 0.28f : 0.08f);
        pushRingBand(transTris, o, gizmo.camRight, gizmo.camUp, len * 0.195f, len * 0.225f, 36, ur, ug, ub, 0.92f);
    }

    glClear(GL_DEPTH_BUFFER_BIT);
    if (!lineProgram_) return;
    glUseProgram(lineProgram_);
    glUniformMatrix4fv(lineLocMVP_, 1, GL_FALSE, vp.data());

    // Pass A: Opaque solid shafts, cones, and scale cubes with true 3D depth occlusion
    if (!opaqueTris.empty()) {
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glBindVertexArray(gizmoTriVao_);
        glBindBuffer(GL_ARRAY_BUFFER, gizmoTriVbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(opaqueTris.size() * sizeof(LineVertex)), opaqueTris.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(opaqueTris.size()));
    }

    // Pass B: Translucent planar handles, uniform scale disc, and center ring band
    if (!transTris.empty()) {
        glDepthMask(GL_FALSE);
        glBindVertexArray(gizmoTriVao_);
        glBindBuffer(GL_ARRAY_BUFFER, gizmoTriVbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(transTris.size() * sizeof(LineVertex)), transTris.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(transTris.size()));
    }

    // Pass C: Crisp single planar handle borders & smooth 64-segment Rotate rings
    if (!lines.empty()) {
        glDepthMask(GL_FALSE);
        glLineWidth(gizmo.tool == ToolType::ROTATE ? 2.6f : 1.8f);
        glBindVertexArray(gizmoLineVao_);
        glBindBuffer(GL_ARRAY_BUFFER, gizmoLineVbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(lines.size() * sizeof(LineVertex)), lines.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lines.size()));
    }

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDepthMask(GL_TRUE);
    glLineWidth(1.0f);
}

void Renderer::drawSculptCursor(const Mat4& vp, const SculptCursorState& cursor) {
    if (!cursor.visible || cursor.radius <= 1e-4f) return;

    auto emitRing = [](std::vector<LineVertex>& out, const Vec3& center, const Vec3& normal, float radius,
                       float r, float g, float b, float a) {
        const Vec3 n = (lengthSq(normal) > kEps * kEps) ? normalize(normal) : Vec3{0.0f, 1.0f, 0.0f};
        const Vec3 helper = (std::fabs(n.y) < 0.9f) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
        const Vec3 u = normalize(cross(helper, n));
        const Vec3 v = normalize(cross(n, u));
        const Vec3 c = center + n * 0.008f;
        constexpr int kSegs = 36;
        constexpr float kTwoPi = 6.28318530718f;
        for (int i = 0; i < kSegs; ++i) {
            const float a0 = (static_cast<float>(i) / static_cast<float>(kSegs)) * kTwoPi;
            const float a1 = (static_cast<float>(i + 1) / static_cast<float>(kSegs)) * kTwoPi;
            const Vec3 p0 = c + (u * std::cos(a0) + v * std::sin(a0)) * radius;
            const Vec3 p1 = c + (u * std::cos(a1) + v * std::sin(a1)) * radius;
            pushLine(out, p0, p1, r, g, b, a);
        }
    };

    std::vector<LineVertex> lines;
    lines.reserve(cursor.symmetryX ? 144 : 72);
    const float cr = cursor.invert ? 0.95f : 0.16f;
    const float cg = cursor.invert ? 0.36f : 0.84f;
    const float cb = cursor.invert ? 0.32f : 0.84f;
    emitRing(lines, cursor.center, cursor.normal, cursor.radius, cr, cg, cb, 0.95f);
    if (cursor.symmetryX) {
        emitRing(lines, cursor.symCenter, cursor.symNormal, cursor.radius, cr, cg, cb, 0.45f);
    }

    glUseProgram(lineProgram_);
    glUniformMatrix4fv(lineLocMVP_, 1, GL_FALSE, vp.data());
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glLineWidth(2.4f);
    glBindVertexArray(gizmoLineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, gizmoLineVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(lines.size() * sizeof(LineVertex)), lines.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lines.size()));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDepthMask(GL_TRUE);
    glLineWidth(1.0f);
}

void Renderer::render(
    const Scene& scene,
    const Camera& camera,
    SelectionMode mode,
    bool showWireframe,
    bool xrayMode,
    const GizmoRenderState& gizmo,
    bool showGrid,
    const SculptCursorState& sculptCursor,
    ShadingMode shadingMode,
    const RefImageState& refImage
) {
    if (!ready_) return;
    if (gridDirty_) {
        initGrid();
        gridDirty_ = false;
    }

    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    drawBackground();

    const float aspect = static_cast<float>(width_) / static_cast<float>(std::max(height_, 1));
    const Mat4 view = camera.getViewMatrix();
    const Mat4 proj = camera.getProjMatrix(aspect);
    const Mat4 vp = proj * view;
    const Vec3 camPos = camera.getEyePosition();

    if (showGrid) {
        drawGrid(vp);
    }
    if (refImage.enabled) {
        drawReferenceImage(vp, refImage);
    }

    const int32_t activeId = scene.getActiveObjectId();
    std::unordered_set<int32_t> aliveIds;
    const auto& objects = scene.getObjects();

    // Update GPU caches for visible objects
    for (const auto& obj : objects) {
        aliveIds.insert(obj.id);
        if (!obj.visible) continue;

        const bool isSelected = (obj.id == activeId);
        auto& cache = meshCache_[obj.id];
        const bool needsRebuild = !cache.initialized
            || cache.dirtyVersion != obj.mesh.dirtyVersion
            || cache.mirrorX != obj.mirrorX
            || cache.smoothShading != obj.smoothShading
            || std::fabs(cache.autoSmoothAngleDeg - obj.autoSmoothAngleDeg) > 0.1f
            || cache.solidifyEnabled != obj.solidifyEnabled
            || std::fabs(cache.solidifyThickness - obj.solidifyThickness) > 1e-4f
            || cache.subsurfEnabled != obj.subsurfEnabled
            || cache.subsurfLevels != obj.subsurfLevels
            || cache.subsurfSimple != obj.subsurfSimple
            || cache.arrayEnabled != obj.arrayEnabled
            || cache.arrayCount != obj.arrayCount
            || std::fabs(cache.arrayOffset.x - obj.arrayOffset.x) > 1e-4f
            || std::fabs(cache.arrayOffset.y - obj.arrayOffset.y) > 1e-4f
            || std::fabs(cache.arrayOffset.z - obj.arrayOffset.z) > 1e-4f
            || cache.darkTheme != !lightThemeGrid_
            || cache.isSelected != isSelected
            || cache.selectionMode != mode;

        if (needsRebuild) {
            uploadObjectCache(cache, obj, isSelected, mode);
        }
        if (obj.baseColorTexVersion > 0 && !obj.baseColorTexRgba.empty() &&
            obj.baseColorTexW > 0 && obj.baseColorTexH > 0 &&
            cache.uploadedTexVersion != obj.baseColorTexVersion) {
            if (cache.baseTex == 0) {
                glGenTextures(1, &cache.baseTex);
                glBindTexture(GL_TEXTURE_2D, cache.baseTex);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            } else {
                glBindTexture(GL_TEXTURE_2D, cache.baseTex);
            }
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, obj.baseColorTexW, obj.baseColorTexH, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, obj.baseColorTexRgba.data());
            cache.uploadedTexVersion = obj.baseColorTexVersion;
        }
    }

    // Pass 1: Solid shaded meshes with polygon offset to avoid Z-fighting with wireframes
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2.0f);
    glUseProgram(meshProgram_);
    glUniform3f(meshLocCameraPos_, camPos.x, camPos.y, camPos.z);
    if (meshLocView_ >= 0) {
        glUniformMatrix4fv(meshLocView_, 1, GL_FALSE, view.data());
    }
    if (meshLocShadingMode_ >= 0) {
        glUniform1i(meshLocShadingMode_, static_cast<int>(shadingMode));
    }
    if (meshLocAlpha_ >= 0) {
        glUniform1f(meshLocAlpha_, xrayMode ? 0.40f : 1.0f);
    }
    if (meshLocDarkTheme_ >= 0) {
        glUniform1f(meshLocDarkTheme_, lightThemeGrid_ ? 0.0f : 1.0f);
    }
    if (xrayMode) {
        glDepthMask(GL_FALSE);
    }

    for (const auto& obj : objects) {
        if (!obj.visible) continue;
        auto it = meshCache_.find(obj.id);
        if (it == meshCache_.end() || it->second.triCount <= 0) continue;

        const Mat4 model = obj.transform.toMatrix();
        const Mat4 mvp = vp * model;
        const Mat4 nmat = normalMatrix(model);
        glUniformMatrix4fv(meshLocMVP_, 1, GL_FALSE, mvp.data());
        glUniformMatrix4fv(meshLocModel_, 1, GL_FALSE, model.data());
        glUniformMatrix4fv(meshLocNormalMat_, 1, GL_FALSE, nmat.data());

        const bool hasTex = (it->second.baseTex != 0 && obj.baseColorTexVersion > 0);
        if (meshLocHasBaseTex_ >= 0) {
            glUniform1i(meshLocHasBaseTex_, hasTex ? 1 : 0);
        }
        if (hasTex) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, it->second.baseTex);
            if (meshLocBaseTex_ >= 0) glUniform1i(meshLocBaseTex_, 0);
        }

        glBindVertexArray(it->second.triVao);
        glDrawArrays(GL_TRIANGLES, 0, it->second.triCount);
    }
    glBindVertexArray(0);
    glDisable(GL_POLYGON_OFFSET_FILL);

    // Pass 2: Wireframe / edge overlay
    if (xrayMode) {
        glDisable(GL_DEPTH_TEST);
    }
    glUseProgram(lineProgram_);
    for (const auto& obj : objects) {
        if (!obj.visible) continue;
        const bool isSelected = (obj.id == activeId);
        const bool drawWire = xrayMode || showWireframe || (isSelected && (mode == SelectionMode::EDGE || mode == SelectionMode::VERTEX || mode == SelectionMode::FACE));
        if (!drawWire) continue;

        auto it = meshCache_.find(obj.id);
        if (it == meshCache_.end() || it->second.lineCount <= 0) continue;

        const Mat4 mvp = vp * obj.transform.toMatrix();
        glUniformMatrix4fv(lineLocMVP_, 1, GL_FALSE, mvp.data());
        glLineWidth((isSelected && obj.subsurfEnabled && obj.subsurfLevels > 0) ? 2.0f : (isSelected ? 1.6f : 1.0f));
        glBindVertexArray(it->second.lineVao);
        glDrawArrays(GL_LINES, 0, it->second.lineCount);
    }
    glBindVertexArray(0);
    glLineWidth(1.0f);

    // Pass 3: Vertex points (when active object is in VERTEX mode)
    if (mode == SelectionMode::VERTEX && activeId >= 0) {
        auto it = meshCache_.find(activeId);
        const SceneObject* activeObj = scene.findObject(activeId);
        if (activeObj && activeObj->visible && it != meshCache_.end() && it->second.ptCount > 0) {
            glUseProgram(pointProgram_);
            const Mat4 mvp = vp * activeObj->transform.toMatrix();
            glUniformMatrix4fv(pointLocMVP_, 1, GL_FALSE, mvp.data());
            glBindVertexArray(it->second.ptVao);
            glDrawArrays(GL_POINTS, 0, it->second.ptCount);
            glBindVertexArray(0);
        }
    }

    // Pass 4: 3D Transform Gizmo (always on top)
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    drawGizmo(vp, gizmo);
    if (sculptCursor.visible) {
        drawSculptCursor(vp, sculptCursor);
    }

    // Clean up orphaned cache entries
    for (auto it = meshCache_.begin(); it != meshCache_.end(); ) {
        if (aliveIds.find(it->first) == aliveIds.end()) {
            deleteCacheEntry(it->second);
            it = meshCache_.erase(it);
        } else {
            ++it;
        }
    }
}

} // namespace mb
