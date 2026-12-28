#pragma once

#include "Camera.h"
#include "Scene.h"
#include "Types.h"

#include <GLES3/gl3.h>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace mb {

struct GizmoRenderState {
    bool visible = false;
    ToolType tool = ToolType::SELECT;
    Vec3 origin{0.0f, 0.0f, 0.0f};
    GizmoAxis activeAxis = GizmoAxis::NONE;
    float scale = 1.0f;
    Vec3 camRight{1.0f, 0.0f, 0.0f};
    Vec3 camUp{0.0f, 1.0f, 0.0f};
};

struct SculptCursorState {
    bool visible = false;
    Vec3 center{0.0f, 0.0f, 0.0f};
    Vec3 normal{0.0f, 1.0f, 0.0f};
    float radius = 0.30f;
    bool invert = false;
    bool symmetryX = false;
    Vec3 symCenter{0.0f, 0.0f, 0.0f};
    Vec3 symNormal{0.0f, 1.0f, 0.0f};
};

struct RefImageState {
    bool enabled = false;
    int axis = 0; // 0 = Front (XY), 1 = Right (YZ), 2 = Top (XZ)
    float opacity = 0.45f;
    float scale = 3.0f;
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;
    uint64_t version = 0;
};

class Renderer {
public:
    Renderer() = default;
    ~Renderer();

    // Must be called when EGL context is created or recreated after loss.
    // Resets all handles without calling glDelete* on dead context objects.
    void onSurfaceCreated();
    void onSurfaceChanged(int width, int height);
    void setViewportBgColor(float r, float g, float b);

    void render(
        const Scene& scene,
        const Camera& camera,
        SelectionMode mode,
        bool showWireframe,
        bool xrayMode,
        const GizmoRenderState& gizmo,
        bool showGrid = true,
        const SculptCursorState& sculptCursor = SculptCursorState{},
        ShadingMode shadingMode = ShadingMode::CLAY,
        const RefImageState& refImage = RefImageState{}
    );

    int getWidth() const { return width_; }
    int getHeight() const { return height_; }

private:
    struct CachedObjectBuffers {
        uint64_t dirtyVersion = 0;
        bool mirrorX = false;
        bool smoothShading = false;
        float autoSmoothAngleDeg = 35.0f;
        bool solidifyEnabled = false;
        float solidifyThickness = 0.08f;
        bool subsurfEnabled = false;
        int subsurfLevels = 0;
        bool subsurfSimple = false;
        bool arrayEnabled = false;
        int arrayCount = 1;
        Vec3 arrayOffset{1.5f, 0.0f, 0.0f};
        bool darkTheme = true;
        bool isSelected = false;
        SelectionMode selectionMode = SelectionMode::OBJECT;

        GLuint triVao = 0;
        GLuint triVbo = 0;
        GLsizei triCount = 0;
        size_t triCapacityBytes = 0;

        GLuint lineVao = 0;
        GLuint lineVbo = 0;
        GLsizei lineCount = 0;
        size_t lineCapacityBytes = 0;

        GLuint ptVao = 0;
        GLuint ptVbo = 0;
        GLsizei ptCount = 0;
        size_t ptCapacityBytes = 0;

        GLuint baseTex = 0;
        uint64_t uploadedTexVersion = 0;

        bool initialized = false;
    };

    void resetHandlesNoDelete();
    void initShaders();
    void initGrid();
    void initGizmoBuffers();
    void uploadObjectCache(
        CachedObjectBuffers& cache,
        const SceneObject& obj,
        bool isSelected,
        SelectionMode mode
    );
    void deleteCacheEntry(CachedObjectBuffers& entry);

    void drawBackground();
    void drawGrid(const Mat4& vp);
    void drawReferenceImage(const Mat4& vp, const RefImageState& refImage);
    void drawGizmo(const Mat4& vp, const GizmoRenderState& gizmo);
    void drawSculptCursor(const Mat4& vp, const SculptCursorState& cursor);

    static GLuint compileShader(GLenum type, const char* src);
    static GLuint linkProgram(const char* vsSrc, const char* fsSrc);

    int width_ = 1;
    int height_ = 1;
    bool ready_ = false;

    // Programs
    GLuint bgProgram_ = 0;
    GLuint meshProgram_ = 0;
    GLuint lineProgram_ = 0;
    GLuint pointProgram_ = 0;
    GLuint refImgProgram_ = 0;

    // Uniform locations
    GLint meshLocMVP_ = -1;
    GLint meshLocModel_ = -1;
    GLint meshLocNormalMat_ = -1;
    GLint meshLocView_ = -1;
    GLint meshLocCameraPos_ = -1;
    GLint meshLocAlpha_ = -1;
    GLint meshLocDarkTheme_ = -1;
    GLint meshLocShadingMode_ = -1;
    GLint meshLocHasBaseTex_ = -1;
    GLint meshLocBaseTex_ = -1;
    GLint lineLocMVP_ = -1;
    GLint pointLocMVP_ = -1;
    GLint bgLocColor_ = -1;
    GLint refImgLocMVP_ = -1;
    GLint refImgLocOpacity_ = -1;
    GLint refImgLocTex_ = -1;

    float bgR_ = 0.0863f;
    float bgG_ = 0.0941f;
    float bgB_ = 0.1137f;
    bool lightThemeGrid_ = false;
    bool gridDirty_ = false;

    // Static geometry
    GLuint bgVao_ = 0;

    GLuint gridVao_ = 0;
    GLuint gridVbo_ = 0;
    GLsizei gridVertexCount_ = 0;

    GLuint gizmoLineVao_ = 0;
    GLuint gizmoLineVbo_ = 0;
    GLuint gizmoTriVao_ = 0;
    GLuint gizmoTriVbo_ = 0;
    GLuint gizmoPtVao_ = 0;
    GLuint gizmoPtVbo_ = 0;

    GLuint refImgVao_ = 0;
    GLuint refImgVbo_ = 0;
    GLuint refImgTex_ = 0;
    uint64_t refImgUploadedVersion_ = 0;

    // Per-object cache keyed by SceneObject::id
    std::unordered_map<int32_t, CachedObjectBuffers> meshCache_;
};

} // namespace mb
