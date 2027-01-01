package com.korbelo.app

object EngineBridge {
    init {
        System.loadLibrary("korbelo_engine")
    }

    // Selection modes (matching Types.h)
    const val MODE_OBJECT = 0
    const val MODE_VERTEX = 1
    const val MODE_EDGE = 2
    const val MODE_FACE = 3
    const val MODE_PAINT = 4
    const val MODE_SCULPT = 5

    // Sculpt brushes (matching Types.h)
    const val SCULPT_DRAW = 0
    const val SCULPT_GRAB = 1
    const val SCULPT_SMOOTH = 2
    const val SCULPT_INFLATE = 3
    const val SCULPT_FLATTEN = 4
    const val SCULPT_CREASE = 5
    const val SCULPT_CLAY_STRIPS = 6
    const val SCULPT_PINCH = 7
    const val SCULPT_MASK = 8

    // Shading modes (matching Types.h)
    const val SHADING_CLAY = 0
    const val SHADING_MATCAP_SILVER = 1
    const val SHADING_MATCAP_CERAMIC = 2
    const val SHADING_FACE_ORIENTATION = 3

    // Tools (matching Types.h)
    const val TOOL_SELECT = 0
    const val TOOL_MOVE = 1
    const val TOOL_ROTATE = 2
    const val TOOL_SCALE = 3

    // Primitives (matching Types.h)
    const val PRIM_CUBE = 0
    const val PRIM_SPHERE = 1
    const val PRIM_CYLINDER = 2
    const val PRIM_CONE = 3
    const val PRIM_PLANE = 4
    const val PRIM_TORUS = 5

    // Camera presets (matching Types.h)
    const val CAM_PERSP = 0
    const val CAM_FRONT = 1
    const val CAM_RIGHT = 2
    const val CAM_TOP = 3
    const val CAM_BACK = 4
    const val CAM_LEFT = 5
    const val CAM_BOTTOM = 6

    // Interactive modal operations (matching Types.h)
    const val MODAL_NONE = 0
    const val MODAL_EXTRUDE = 1
    const val MODAL_INSET = 2
    const val MODAL_BEVEL = 3
    const val MODAL_EXTRUDE_ALONG_NORMALS = 4
    const val MODAL_EXTRUDE_INDIVIDUAL = 5
    const val MODAL_EXTRUDE_SCALE = 6
    const val MODAL_LOOP_CUT = 7

    // Adjust Last Operation kinds (matching Types.h)
    const val LAST_OP_NONE = 0
    const val LAST_OP_SUBDIVIDE = 1
    const val LAST_OP_TO_SPHERE = 2
    const val LAST_OP_DECIMATE = 3
    const val LAST_OP_BRIDGE = 4
    const val LAST_OP_SMOOTH = 5
    const val LAST_OP_BEVEL = 6
    const val LAST_OP_INSET = 7
    const val LAST_OP_EXTRUDE = 8
    const val LAST_OP_LOOP_CUT = 9
    const val LAST_OP_CIRCLE = 10
    const val LAST_OP_ADD_PRIMITIVE = 11

    const val ORIGIN_GEOMETRY = 0
    const val ORIGIN_BOTTOM = 1
    const val ORIGIN_WORLD = 2

    const val PIVOT_MEDIAN = 0
    const val PIVOT_INDIVIDUAL = 1

    // Import error codes (matching Importer.h)
    const val IMPORT_OK = 0
    const val IMPORT_ERR_INVALID = 1
    const val IMPORT_ERR_EMPTY = 2
    const val IMPORT_ERR_TOO_HIGH_POLY = 3
    const val IMPORT_ERR_EXTERNAL_BUFFER = 4

    external fun nativeInit()
    external fun nativeDestroy()
    external fun nativeSurfaceCreated()
    external fun nativeSurfaceChanged(w: Int, h: Int)
    external fun nativeRender()

    external fun nativeStylusDown(x: Float, y: Float, pressure: Float, multiSelect: Boolean)
    external fun nativeStylusMove(x: Float, y: Float, pressure: Float)
    external fun nativeStylusUp(x: Float, y: Float)
    external fun nativeBoxSelect(x0: Float, y0: Float, x1: Float, y1: Float, multiSelect: Boolean)
    external fun nativeOrbit(dx: Float, dy: Float)
    external fun nativePan(dx: Float, dy: Float)
    external fun nativeZoom(scaleFactor: Float)

    external fun nativeSetSelectionMode(mode: Int)
    external fun nativeSetTool(tool: Int)
    external fun nativeSetPaintColor(rgba: Int)
    external fun nativeSetWireframe(enabled: Boolean)
    external fun nativeSetXRay(enabled: Boolean)
    external fun nativeSetBrushSelect(enabled: Boolean)
    external fun nativeSetCameraPreset(preset: Int)
    external fun nativeToggleOrthographic(): Boolean
    external fun nativeSetOrthographic(enabled: Boolean)
    external fun nativeFocusSelected()

    external fun nativeAddPrimitive(type: Int): Int
    external fun nativeSelectObject(id: Int)
    external fun nativeSetObjectVisible(id: Int, visible: Boolean)
    external fun nativeDeleteObject(id: Int)
    external fun nativeDuplicateActive(): Int
    external fun nativeJoinAllVisible(): Int
    external fun nativeSeparateSelectedFaces(): Int
    external fun nativeRenameObject(id: Int, name: String)

    external fun nativeSetActiveMirrorX(enabled: Boolean)
    external fun nativeApplyActiveMirrorX()
    external fun nativeSetActiveSmoothShading(enabled: Boolean)
    external fun nativeSetActiveSubsurf(enabled: Boolean, levels: Int, simple: Boolean): Boolean
    external fun nativeApplyActiveSubsurf(): Boolean
    external fun nativeSetAutoSmoothAngle(angleDeg: Float)
    external fun nativeSetSolidify(enabled: Boolean, thickness: Float): Boolean
    external fun nativeApplySolidify(): Boolean
    external fun nativeApplyTransform(): Boolean
    external fun nativeSetOrigin(mode: Int): Boolean
    external fun nativeIsolateObject(id: Int): Boolean
    external fun nativeSetPivotMode(mode: Int)
    external fun nativeSetSculptBrush(brush: Int)
    external fun nativeSetSculptParams(radius: Float, strength: Float, invert: Boolean, symmetryX: Boolean)
    external fun nativeStylusHover(x: Float, y: Float)
    external fun nativeSetSelectedEdgeCrease(crease: Float): Boolean

    external fun nativeExtrude(distance: Float)
    external fun nativeInset(amount: Float)
    external fun nativeBevel(width: Float)
    external fun nativeBeginModalOp(opKind: Int): Boolean
    external fun nativeConfirmModalOp()
    external fun nativeCancelModalOp()
    external fun nativeResetModalOpToDefault(): Boolean
    external fun nativeSetModalLoopCutParams(spread: Float, segments: Int)
    external fun nativeSetModalInsetParams(thickness: Float, depth: Float, individual: Boolean)
    external fun nativeGetModalInfo(): String
    external fun nativeGetGizmoHudInfo(): String
    external fun nativeSubdivide()
    external fun nativeSubdivideEx(cuts: Int, smoothness: Float): Boolean
    external fun nativeToSphere(factor: Float): Boolean
    external fun nativeCircleSelected(
        influence: Float = 1f,
        radiusScale: Float = 1f,
        flatten: Boolean = true,
        regular: Boolean = true
    ): Boolean
    external fun nativeSmoothVertices(factor: Float, iterations: Int): Boolean
    external fun nativeDecimate(ratio: Float): Boolean
    external fun nativeBridgeEdgeLoops(cuts: Int, twist: Int): Boolean
    external fun nativeTriangulate(): Boolean
    external fun nativeTrisToQuads(): Boolean
    external fun nativeFlipNormals(): Boolean
    external fun nativeConnectVertices(): Boolean
    external fun nativeDissolveSelected(): Boolean
    external fun nativeHasSelectedVertexPair(): Boolean
    external fun nativeKnifeCutLine(
        x0: Float,
        y0: Float,
        x1: Float,
        y1: Float,
        snapStart: Boolean = true,
        snapEnd: Boolean = true
    ): Boolean
    external fun nativeGetProjectedAxesAtScreen(x: Float, y: Float): FloatArray?
    external fun nativeSnapKnifePoint(x: Float, y: Float, radiusPx: Float): FloatArray?
    external fun nativeAdjustLastOp(f1: Float, f2: Float, i1: Int, i2: Int): Boolean
    external fun nativeClearLastOp()
    external fun nativeGetLastOpJson(): String
    external fun nativeSetMaxUndoSteps(limit: Int)
    external fun nativeSetAutoPerspective(enabled: Boolean)
    external fun nativeSetOrbitSensitivity(sensitivity: Float)
    external fun nativeSetInvertOrbitY(invert: Boolean)
    external fun nativeSetShowGrid(enabled: Boolean)
    external fun nativeSetSnapIncrement(enabled: Boolean)
    external fun nativeSetPrecisionMod(enabled: Boolean)
    external fun nativeSetActiveTransform(
        px: Float, py: Float, pz: Float,
        rx: Float, ry: Float, rz: Float,
        sx: Float, sy: Float, sz: Float,
        pushUndo: Boolean
    ): Boolean
    external fun nativeSetViewportBgColor(r: Float, g: Float, b: Float)
    external fun nativeMergeSelectedVertices()
    external fun nativeMergeByDistance(threshold: Float): Int
    external fun nativeFillSelected(): Boolean
    external fun nativeGridFillSelected(): Boolean
    external fun nativeDeleteSelected()
    external fun nativeFillSelectedFacesColor(rgba: Int)

    external fun nativeSelectAll()
    external fun nativeClearSelection()
    external fun nativeInvertSelection()
    external fun nativeSelectLoop(): Boolean
    external fun nativeSelectEdgeRing(): Boolean
    external fun nativeSelectLinked(): Boolean
    external fun nativeGrowSelection(): Boolean
    external fun nativeShrinkSelection(): Boolean

    external fun nativeUndo(): Boolean
    external fun nativeRedo(): Boolean

    external fun nativeGetStateJson(): String
    external fun nativeExportOBJ(): String
    external fun nativeExportOBJFiltered(objectIds: IntArray?, scale: Float = 1f, applyMirror: Boolean = true): String
    external fun nativeExportGLB(useTextureAtlas: Boolean = true): ByteArray
    external fun nativeExportGLBFiltered(useTextureAtlas: Boolean, objectIds: IntArray?, scale: Float = 1f, applyMirror: Boolean = true): ByteArray
    external fun nativeSaveProject(): ByteArray
    external fun nativeLoadProject(data: ByteArray): Boolean
    external fun nativeImportModel(
        data: ByteArray,
        filenameHint: String,
        replaceScene: Boolean,
        baseColorRgba: ByteArray? = null,
        baseColorW: Int = 0,
        baseColorH: Int = 0
    ): Int
    external fun nativeGetCameraAngles(): FloatArray
    external fun nativeSetShadingMode(mode: Int)
    external fun nativeSetReferenceImage(
        rgba: ByteArray, width: Int, height: Int, axis: Int, opacity: Float, scale: Float
    )
    external fun nativeClearReferenceImage()
    external fun nativeSetActiveArray(enabled: Boolean, count: Int, ox: Float, oy: Float, oz: Float): Boolean
    external fun nativeApplyActiveArray(): Boolean
    external fun nativeClearSculptMask()
    external fun nativeRemeshActive(targetEdgeLen: Float): Boolean
}
