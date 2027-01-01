#include "Engine.h"

#include <jni.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace {

std::mutex gEngineMutex;
std::unique_ptr<mb::Engine> gEngine;

mb::Engine* getEngine() {
    std::lock_guard<std::mutex> lock(gEngineMutex);
    return gEngine.get();
}

jbyteArray toJByteArray(JNIEnv* env, const std::vector<uint8_t>& bytes) {
    const jsize len = static_cast<jsize>(bytes.size());
    jbyteArray arr = env->NewByteArray(len);
    if (!arr) return nullptr;
    if (len > 0) {
        env->SetByteArrayRegion(arr, 0, len, reinterpret_cast<const jbyte*>(bytes.data()));
    }
    return arr;
}

std::vector<int32_t> toIntVector(JNIEnv* env, jintArray arr) {
    std::vector<int32_t> out;
    if (!arr) return out;
    const jsize len = env->GetArrayLength(arr);
    if (len <= 0) return out;
    out.resize(static_cast<size_t>(len));
    env->GetIntArrayRegion(arr, 0, len, reinterpret_cast<jint*>(out.data()));
    return out;
}

} // namespace

extern "C" {

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeInit(JNIEnv* /*env*/, jclass /*clazz*/) {
    std::lock_guard<std::mutex> lock(gEngineMutex);
    gEngine = std::make_unique<mb::Engine>();
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeDestroy(JNIEnv* /*env*/, jclass /*clazz*/) {
    std::lock_guard<std::mutex> lock(gEngineMutex);
    gEngine.reset();
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSurfaceCreated(JNIEnv* /*env*/, jclass /*clazz*/) {
    if (auto* eng = getEngine()) eng->onSurfaceCreated();
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSurfaceChanged(JNIEnv* /*env*/, jclass /*clazz*/, jint width, jint height) {
    if (auto* eng = getEngine()) eng->onSurfaceChanged(static_cast<int>(width), static_cast<int>(height));
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeRender(JNIEnv* /*env*/, jclass /*clazz*/) {
    if (auto* eng = getEngine()) eng->render();
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeStylusDown(
    JNIEnv* /*env*/, jclass /*clazz*/, jfloat x, jfloat y, jfloat pressure, jboolean multiSelect
) {
    if (auto* eng = getEngine()) {
        eng->stylusDown(x, y, pressure, multiSelect == JNI_TRUE);
    }
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeStylusMove(
    JNIEnv* /*env*/, jclass /*clazz*/, jfloat x, jfloat y, jfloat pressure
) {
    if (auto* eng = getEngine()) eng->stylusMove(x, y, pressure);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeStylusUp(
    JNIEnv* /*env*/, jclass /*clazz*/, jfloat x, jfloat y
) {
    if (auto* eng = getEngine()) eng->stylusUp(x, y);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeBoxSelect(
    JNIEnv* /*env*/, jclass /*clazz*/, jfloat x0, jfloat y0, jfloat x1, jfloat y1, jboolean multiSelect
) {
    if (auto* eng = getEngine()) {
        eng->boxSelect(x0, y0, x1, y1, multiSelect == JNI_TRUE);
    }
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeOrbit(JNIEnv* /*env*/, jclass /*clazz*/, jfloat dx, jfloat dy) {
    if (auto* eng = getEngine()) eng->orbit(dx, dy);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativePan(JNIEnv* /*env*/, jclass /*clazz*/, jfloat dx, jfloat dy) {
    if (auto* eng = getEngine()) eng->pan(dx, dy);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeZoom(JNIEnv* /*env*/, jclass /*clazz*/, jfloat scaleFactor) {
    if (auto* eng = getEngine()) eng->zoom(scaleFactor);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetSelectionMode(JNIEnv* /*env*/, jclass /*clazz*/, jint mode) {
    if (auto* eng = getEngine()) eng->setSelectionMode(static_cast<int>(mode));
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetTool(JNIEnv* /*env*/, jclass /*clazz*/, jint tool) {
    if (auto* eng = getEngine()) eng->setTool(static_cast<int>(tool));
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetPaintColor(JNIEnv* /*env*/, jclass /*clazz*/, jint colorRGBA) {
    if (auto* eng = getEngine()) eng->setPaintColor(static_cast<uint32_t>(colorRGBA));
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetWireframe(JNIEnv* /*env*/, jclass /*clazz*/, jboolean enabled) {
    if (auto* eng = getEngine()) eng->setWireframe(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetXRay(JNIEnv* /*env*/, jclass /*clazz*/, jboolean enabled) {
    if (auto* eng = getEngine()) eng->setXRay(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetCameraPreset(JNIEnv* /*env*/, jclass /*clazz*/, jint preset) {
    if (auto* eng = getEngine()) eng->setCameraPreset(static_cast<int>(preset));
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeToggleOrthographic(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->toggleOrthographic()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetOrthographic(JNIEnv* /*env*/, jclass /*clazz*/, jboolean enabled) {
    if (auto* eng = getEngine()) eng->setOrthographic(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeFocusSelected(JNIEnv* /*env*/, jclass /*clazz*/) {
    if (auto* eng = getEngine()) eng->focusSelected();
}

JNIEXPORT jint JNICALL
Java_com_korbelo_app_EngineBridge_nativeAddPrimitive(JNIEnv* /*env*/, jclass /*clazz*/, jint type) {
    auto* eng = getEngine();
    return eng ? static_cast<jint>(eng->addPrimitive(static_cast<int>(type))) : -1;
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSelectObject(JNIEnv* /*env*/, jclass /*clazz*/, jint id) {
    if (auto* eng = getEngine()) eng->selectObject(static_cast<int32_t>(id));
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetObjectVisible(JNIEnv* /*env*/, jclass /*clazz*/, jint id, jboolean visible) {
    if (auto* eng = getEngine()) eng->setObjectVisible(static_cast<int32_t>(id), visible == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeDeleteObject(JNIEnv* /*env*/, jclass /*clazz*/, jint id) {
    if (auto* eng = getEngine()) eng->deleteObject(static_cast<int32_t>(id));
}

JNIEXPORT jint JNICALL
Java_com_korbelo_app_EngineBridge_nativeDuplicateActive(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return eng ? static_cast<jint>(eng->duplicateActive()) : -1;
}

JNIEXPORT jint JNICALL
Java_com_korbelo_app_EngineBridge_nativeJoinAllVisible(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return eng ? static_cast<jint>(eng->joinAllVisible()) : -1;
}

JNIEXPORT jint JNICALL
Java_com_korbelo_app_EngineBridge_nativeSeparateSelectedFaces(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return eng ? static_cast<jint>(eng->separateSelectedFaces()) : -1;
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeRenameObject(JNIEnv* env, jclass /*clazz*/, jint id, jstring name) {
    auto* eng = getEngine();
    if (!eng || !name) return;
    const char* chars = env->GetStringUTFChars(name, nullptr);
    if (!chars) return;
    std::string str(chars);
    env->ReleaseStringUTFChars(name, chars);
    eng->renameObject(static_cast<int32_t>(id), str);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetActiveMirrorX(JNIEnv* /*env*/, jclass /*clazz*/, jboolean enabled) {
    if (auto* eng = getEngine()) eng->setActiveMirrorX(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeApplyActiveMirrorX(JNIEnv* /*env*/, jclass /*clazz*/) {
    if (auto* eng = getEngine()) eng->applyActiveMirrorX();
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetActiveSmoothShading(JNIEnv* /*env*/, jclass /*clazz*/, jboolean enabled) {
    if (auto* eng = getEngine()) eng->setActiveSmoothShading(enabled == JNI_TRUE);
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetActiveSubsurf(
    JNIEnv* /*env*/, jclass /*clazz*/, jboolean enabled, jint levels, jboolean simple
) {
    auto* eng = getEngine();
    return (eng && eng->setActiveSubsurf(enabled == JNI_TRUE, static_cast<int>(levels), simple == JNI_TRUE))
        ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeApplyActiveSubsurf(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->applyActiveSubsurf()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetAutoSmoothAngle(JNIEnv* /*env*/, jclass /*clazz*/, jfloat angleDeg) {
    if (auto* eng = getEngine()) eng->setActiveAutoSmoothAngle(angleDeg);
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetSolidify(
    JNIEnv* /*env*/, jclass /*clazz*/, jboolean enabled, jfloat thickness
) {
    auto* eng = getEngine();
    return (eng && eng->setActiveSolidify(enabled == JNI_TRUE, thickness)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeApplySolidify(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->applyActiveSolidify()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeApplyTransform(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->applyActiveTransform()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetOrigin(JNIEnv* /*env*/, jclass /*clazz*/, jint mode) {
    auto* eng = getEngine();
    return (eng && eng->setActiveOrigin(static_cast<int>(mode))) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeIsolateObject(JNIEnv* /*env*/, jclass /*clazz*/, jint id) {
    auto* eng = getEngine();
    return (eng && eng->isolateObject(static_cast<int32_t>(id))) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetPivotMode(JNIEnv* /*env*/, jclass /*clazz*/, jint mode) {
    if (auto* eng = getEngine()) eng->setPivotMode(static_cast<int>(mode));
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetSculptBrush(JNIEnv* /*env*/, jclass /*clazz*/, jint brush) {
    if (auto* eng = getEngine()) eng->setSculptBrush(static_cast<int>(brush));
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetSculptParams(
    JNIEnv* /*env*/, jclass /*clazz*/, jfloat radius, jfloat strength, jboolean invert, jboolean symmetryX
) {
    if (auto* eng = getEngine()) {
        eng->setSculptParams(radius, strength, invert == JNI_TRUE, symmetryX == JNI_TRUE);
    }
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeStylusHover(JNIEnv* /*env*/, jclass /*clazz*/, jfloat x, jfloat y) {
    if (auto* eng = getEngine()) eng->stylusHover(x, y);
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetSelectedEdgeCrease(JNIEnv* /*env*/, jclass /*clazz*/, jfloat crease) {
    auto* eng = getEngine();
    return (eng && eng->setSelectedEdgeCrease(crease)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeExtrude(JNIEnv* /*env*/, jclass /*clazz*/, jfloat amount) {
    if (auto* eng = getEngine()) eng->extrude(amount);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeInset(JNIEnv* /*env*/, jclass /*clazz*/, jfloat amount) {
    if (auto* eng = getEngine()) eng->inset(amount);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeBevel(JNIEnv* /*env*/, jclass /*clazz*/, jfloat amount) {
    if (auto* eng = getEngine()) eng->bevel(amount);
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeBeginModalOp(JNIEnv* /*env*/, jclass /*clazz*/, jint opKind) {
    auto* eng = getEngine();
    return (eng && eng->beginModalOp(opKind)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeConfirmModalOp(JNIEnv* /*env*/, jclass /*clazz*/) {
    if (auto* eng = getEngine()) eng->confirmModalOp();
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeCancelModalOp(JNIEnv* /*env*/, jclass /*clazz*/) {
    if (auto* eng = getEngine()) eng->cancelModalOp();
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeResetModalOpToDefault(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->resetOrConfirmDefaultModalOp()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetModalLoopCutParams(JNIEnv* /*env*/, jclass /*clazz*/, jfloat spread, jint segments) {
    if (auto* eng = getEngine()) eng->setModalLoopCutParams(spread, static_cast<int>(segments));
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetModalInsetParams(
    JNIEnv* /*env*/, jclass /*clazz*/, jfloat thickness, jfloat depth, jboolean individual
) {
    if (auto* eng = getEngine()) eng->setModalInsetParams(thickness, depth, individual == JNI_TRUE);
}

JNIEXPORT jstring JNICALL
Java_com_korbelo_app_EngineBridge_nativeGetModalInfo(JNIEnv* env, jclass /*clazz*/) {
    auto* eng = getEngine();
    if (!eng) return env->NewStringUTF("");
    const std::string info = eng->getModalInfo();
    return env->NewStringUTF(info.c_str());
}

JNIEXPORT jstring JNICALL
Java_com_korbelo_app_EngineBridge_nativeGetGizmoHudInfo(JNIEnv* env, jclass /*clazz*/) {
    auto* eng = getEngine();
    if (!eng) return env->NewStringUTF("");
    const std::string info = eng->getGizmoHudInfo();
    return env->NewStringUTF(info.c_str());
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSubdivide(JNIEnv* /*env*/, jclass /*clazz*/) {
    if (auto* eng = getEngine()) eng->subdivide(1, 0.0f);
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeSubdivideEx(JNIEnv* /*env*/, jclass /*clazz*/, jint cuts, jfloat smoothness) {
    auto* eng = getEngine();
    return (eng && eng->subdivide(static_cast<int>(cuts), smoothness)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeToSphere(JNIEnv* /*env*/, jclass /*clazz*/, jfloat factor) {
    auto* eng = getEngine();
    return (eng && eng->toSphere(factor)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeCircleSelected(
    JNIEnv* /*env*/, jclass /*clazz*/, jfloat influence, jfloat radiusScale, jboolean flatten, jboolean regular
) {
    auto* eng = getEngine();
    return (eng && eng->circleSelected(influence, radiusScale, flatten == JNI_TRUE, regular == JNI_TRUE))
        ? JNI_TRUE
        : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeSmoothVertices(JNIEnv* /*env*/, jclass /*clazz*/, jfloat factor, jint iterations) {
    auto* eng = getEngine();
    return (eng && eng->smoothVertices(factor, static_cast<int>(iterations))) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeDecimate(JNIEnv* /*env*/, jclass /*clazz*/, jfloat ratio) {
    auto* eng = getEngine();
    return (eng && eng->decimate(ratio)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeBridgeEdgeLoops(JNIEnv* /*env*/, jclass /*clazz*/, jint cuts, jint twist) {
    auto* eng = getEngine();
    return (eng && eng->bridgeEdgeLoops(static_cast<int>(cuts), static_cast<int>(twist))) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeTriangulate(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->triangulate()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeTrisToQuads(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->trisToQuads(30.0f)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeFlipNormals(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->flipNormals()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeConnectVertices(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->connectVertices()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeDissolveSelected(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->dissolveSelected()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeHasSelectedVertexPair(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->hasSelectedVertexPair()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeKnifeCutLine(
    JNIEnv* /*env*/, jclass /*clazz*/, jfloat x0, jfloat y0, jfloat x1, jfloat y1, jboolean snapStart, jboolean snapEnd
) {
    auto* eng = getEngine();
    return (eng && eng->knifeCutLine(x0, y0, x1, y1, snapStart == JNI_TRUE, snapEnd == JNI_TRUE)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jfloatArray JNICALL
Java_com_korbelo_app_EngineBridge_nativeGetProjectedAxesAtScreen(
    JNIEnv* env, jclass /*clazz*/, jfloat x, jfloat y
) {
    auto* eng = getEngine();
    if (!eng) return nullptr;
    float dirs[6] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    if (!eng->getProjectedAxesAtScreen(x, y, dirs)) return nullptr;
    jfloatArray out = env->NewFloatArray(6);
    if (!out) return nullptr;
    env->SetFloatArrayRegion(out, 0, 6, dirs);
    return out;
}

JNIEXPORT jfloatArray JNICALL
Java_com_korbelo_app_EngineBridge_nativeSnapKnifePoint(
    JNIEnv* env, jclass /*clazz*/, jfloat x, jfloat y, jfloat radiusPx
) {
    auto* eng = getEngine();
    if (!eng) return nullptr;
    float ox = x, oy = y;
    if (!eng->snapScreenToVertex(x, y, radiusPx, ox, oy)) {
        return nullptr;
    }
    jfloatArray res = env->NewFloatArray(2);
    if (!res) return nullptr;
    jfloat buf[2] = {ox, oy};
    env->SetFloatArrayRegion(res, 0, 2, buf);
    return res;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeAdjustLastOp(
    JNIEnv* /*env*/, jclass /*clazz*/, jfloat f1, jfloat f2, jint i1, jint i2
) {
    auto* eng = getEngine();
    return (eng && eng->adjustLastOp(f1, f2, static_cast<int>(i1), static_cast<int>(i2))) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeClearLastOp(JNIEnv* /*env*/, jclass /*clazz*/) {
    if (auto* eng = getEngine()) eng->clearLastOp();
}

JNIEXPORT jstring JNICALL
Java_com_korbelo_app_EngineBridge_nativeGetLastOpJson(JNIEnv* env, jclass /*clazz*/) {
    auto* eng = getEngine();
    if (!eng) return env->NewStringUTF("");
    const std::string json = eng->getLastOpJson();
    return env->NewStringUTF(json.c_str());
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetMaxUndoSteps(JNIEnv* /*env*/, jclass /*clazz*/, jint limit) {
    if (auto* eng = getEngine()) eng->setMaxUndoSteps(static_cast<int>(limit));
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetAutoPerspective(JNIEnv* /*env*/, jclass /*clazz*/, jboolean enabled) {
    if (auto* eng = getEngine()) eng->setAutoPerspective(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetOrbitSensitivity(JNIEnv* /*env*/, jclass /*clazz*/, jfloat sensitivity) {
    if (auto* eng = getEngine()) eng->setOrbitSensitivity(sensitivity);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetInvertOrbitY(JNIEnv* /*env*/, jclass /*clazz*/, jboolean invert) {
    if (auto* eng = getEngine()) eng->setInvertOrbitY(invert == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetShowGrid(JNIEnv* /*env*/, jclass /*clazz*/, jboolean enabled) {
    if (auto* eng = getEngine()) eng->setShowGrid(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetViewportBgColor(
    JNIEnv* /*env*/, jclass /*clazz*/, jfloat r, jfloat g, jfloat b
) {
    if (auto* eng = getEngine()) eng->setViewportBgColor(r, g, b);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeMergeSelectedVertices(JNIEnv* /*env*/, jclass /*clazz*/) {
    if (auto* eng = getEngine()) eng->mergeSelectedVertices();
}

JNIEXPORT jint JNICALL
Java_com_korbelo_app_EngineBridge_nativeMergeByDistance(JNIEnv* /*env*/, jclass /*clazz*/, jfloat threshold) {
    auto* eng = getEngine();
    return eng ? static_cast<jint>(eng->mergeByDistance(threshold)) : 0;
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetBrushSelect(JNIEnv* /*env*/, jclass /*clazz*/, jboolean enabled) {
    if (auto* eng = getEngine()) eng->setBrushSelect(enabled == JNI_TRUE);
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeFillSelected(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->fillSelected()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeGridFillSelected(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->gridFillSelected()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeDeleteSelected(JNIEnv* /*env*/, jclass /*clazz*/) {
    if (auto* eng = getEngine()) eng->deleteSelected();
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeFillSelectedFacesColor(JNIEnv* /*env*/, jclass /*clazz*/, jint colorRGBA) {
    if (auto* eng = getEngine()) eng->fillSelectedFacesColor(static_cast<uint32_t>(colorRGBA));
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSelectAll(JNIEnv* /*env*/, jclass /*clazz*/) {
    if (auto* eng = getEngine()) eng->selectAll();
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeClearSelection(JNIEnv* /*env*/, jclass /*clazz*/) {
    if (auto* eng = getEngine()) eng->clearSelection();
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeInvertSelection(JNIEnv* /*env*/, jclass /*clazz*/) {
    if (auto* eng = getEngine()) eng->invertSelection();
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeSelectLoop(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->selectLoop()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeSelectEdgeRing(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->selectEdgeRing()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeSelectLinked(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->selectLinked()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeGrowSelection(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->growSelection()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeShrinkSelection(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->shrinkSelection()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeUndo(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->undo()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeRedo(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->redo()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL
Java_com_korbelo_app_EngineBridge_nativeGetStateJson(JNIEnv* env, jclass /*clazz*/) {
    auto* eng = getEngine();
    if (!eng) return env->NewStringUTF("");
    const std::string json = eng->getStateJson();
    return env->NewStringUTF(json.c_str());
}

JNIEXPORT jstring JNICALL
Java_com_korbelo_app_EngineBridge_nativeExportOBJ(JNIEnv* env, jclass /*clazz*/) {
    auto* eng = getEngine();
    if (!eng) return env->NewStringUTF("");
    const std::string obj = eng->exportOBJ();
    return env->NewStringUTF(obj.c_str());
}

JNIEXPORT jbyteArray JNICALL
Java_com_korbelo_app_EngineBridge_nativeExportGLB(JNIEnv* env, jclass /*clazz*/, jboolean useTextureAtlas) {
    auto* eng = getEngine();
    if (!eng) return env->NewByteArray(0);
    const auto bytes = eng->exportGLB(useTextureAtlas == JNI_TRUE);
    return toJByteArray(env, bytes);
}

JNIEXPORT jstring JNICALL
Java_com_korbelo_app_EngineBridge_nativeExportOBJFiltered(
    JNIEnv* env, jclass /*clazz*/, jintArray objectIds, jfloat scale, jboolean applyMirror
) {
    auto* eng = getEngine();
    if (!eng) return env->NewStringUTF("");
    mb::ExportOptions opts{};
    opts.selectedObjectIds = toIntVector(env, objectIds);
    opts.onlyVisible = opts.selectedObjectIds.empty();
    const float safeScale = std::isfinite(static_cast<float>(scale)) ? static_cast<float>(scale) : 1.0f;
    opts.scale = std::clamp(safeScale, 0.001f, 1000.0f);
    opts.applyMirror = (applyMirror == JNI_TRUE);
    const std::string obj = eng->exportOBJ(opts);
    return env->NewStringUTF(obj.c_str());
}

JNIEXPORT jbyteArray JNICALL
Java_com_korbelo_app_EngineBridge_nativeExportGLBFiltered(
    JNIEnv* env, jclass /*clazz*/, jboolean useTextureAtlas, jintArray objectIds, jfloat scale, jboolean applyMirror
) {
    auto* eng = getEngine();
    if (!eng) return env->NewByteArray(0);
    mb::ExportOptions opts{};
    opts.useTextureAtlas = (useTextureAtlas == JNI_TRUE);
    opts.selectedObjectIds = toIntVector(env, objectIds);
    opts.onlyVisible = opts.selectedObjectIds.empty();
    const float safeScale = std::isfinite(static_cast<float>(scale)) ? static_cast<float>(scale) : 1.0f;
    opts.scale = std::clamp(safeScale, 0.001f, 1000.0f);
    opts.applyMirror = (applyMirror == JNI_TRUE);
    const auto bytes = eng->exportGLB(opts);
    return toJByteArray(env, bytes);
}

JNIEXPORT jbyteArray JNICALL
Java_com_korbelo_app_EngineBridge_nativeSaveProject(JNIEnv* env, jclass /*clazz*/) {
    auto* eng = getEngine();
    if (!eng) return env->NewByteArray(0);
    const auto bytes = eng->saveProject();
    return toJByteArray(env, bytes);
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeLoadProject(JNIEnv* env, jclass /*clazz*/, jbyteArray data) {
    auto* eng = getEngine();
    if (!eng || !data) return JNI_FALSE;
    const jsize len = env->GetArrayLength(data);
    if (len <= 0) return JNI_FALSE;
    jbyte* ptr = env->GetByteArrayElements(data, nullptr);
    if (!ptr) return JNI_FALSE;
    const bool ok = eng->loadProject(reinterpret_cast<const uint8_t*>(ptr), static_cast<size_t>(len));
    env->ReleaseByteArrayElements(data, ptr, JNI_ABORT);
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL
Java_com_korbelo_app_EngineBridge_nativeImportModel(
    JNIEnv* env, jclass /*clazz*/, jbyteArray data, jstring filenameHint, jboolean replaceScene,
    jbyteArray baseColorRgba, jint baseColorW, jint baseColorH
) {
    auto* eng = getEngine();
    if (!eng || !data) return 1; // ImportError::INVALID_OR_UNSUPPORTED
    const jsize len = env->GetArrayLength(data);
    if (len <= 0) return 1;
    jbyte* ptr = env->GetByteArrayElements(data, nullptr);
    if (!ptr) return 1;

    std::string hint;
    if (filenameHint) {
        const char* chars = env->GetStringUTFChars(filenameHint, nullptr);
        if (chars) {
            hint.assign(chars);
            env->ReleaseStringUTFChars(filenameHint, chars);
        }
    }

    jbyte* texPtr = nullptr;
    const uint8_t* texData = nullptr;
    int texW = 0, texH = 0;
    if (baseColorRgba && baseColorW > 0 && baseColorH > 0) {
        const jsize texLen = env->GetArrayLength(baseColorRgba);
        if (texLen >= baseColorW * baseColorH * 4) {
            texPtr = env->GetByteArrayElements(baseColorRgba, nullptr);
            if (texPtr) {
                texData = reinterpret_cast<const uint8_t*>(texPtr);
                texW = static_cast<int>(baseColorW);
                texH = static_cast<int>(baseColorH);
            }
        }
    }

    const int32_t rc = eng->importModel(
        reinterpret_cast<const uint8_t*>(ptr),
        static_cast<size_t>(len),
        hint,
        replaceScene == JNI_TRUE,
        texData,
        texW,
        texH
    );
    if (texPtr) env->ReleaseByteArrayElements(baseColorRgba, texPtr, JNI_ABORT);
    env->ReleaseByteArrayElements(data, ptr, JNI_ABORT);
    return static_cast<jint>(rc);
}

JNIEXPORT jfloatArray JNICALL
Java_com_korbelo_app_EngineBridge_nativeGetCameraAngles(JNIEnv* env, jclass /*clazz*/) {
    float yaw = 0.65f, pitch = 0.45f;
    if (auto* eng = getEngine()) {
        eng->getCameraAngles(yaw, pitch);
    }
    jfloatArray out = env->NewFloatArray(2);
    if (out) {
        jfloat vals[2] = {yaw, pitch};
        env->SetFloatArrayRegion(out, 0, 2, vals);
    }
    return out;
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetShadingMode(JNIEnv* /*env*/, jclass /*clazz*/, jint mode) {
    if (auto* eng = getEngine()) eng->setShadingMode(static_cast<int>(mode));
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetReferenceImage(
    JNIEnv* env, jclass /*clazz*/, jbyteArray rgba, jint width, jint height,
    jint axis, jfloat opacity, jfloat scale
) {
    auto* eng = getEngine();
    if (!eng || !rgba || width <= 0 || height <= 0) return;
    const jsize len = env->GetArrayLength(rgba);
    if (len < width * height * 4) return;
    jbyte* ptr = env->GetByteArrayElements(rgba, nullptr);
    if (!ptr) return;
    eng->setReferenceImage(
        reinterpret_cast<const uint8_t*>(ptr),
        static_cast<int>(width),
        static_cast<int>(height),
        static_cast<int>(axis),
        opacity,
        scale
    );
    env->ReleaseByteArrayElements(rgba, ptr, JNI_ABORT);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeClearReferenceImage(JNIEnv* /*env*/, jclass /*clazz*/) {
    if (auto* eng = getEngine()) eng->clearReferenceImage();
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetActiveArray(
    JNIEnv* /*env*/, jclass /*clazz*/, jboolean enabled, jint count, jfloat ox, jfloat oy, jfloat oz
) {
    auto* eng = getEngine();
    return (eng && eng->setActiveArray(enabled == JNI_TRUE, static_cast<int>(count), ox, oy, oz))
        ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeApplyActiveArray(JNIEnv* /*env*/, jclass /*clazz*/) {
    auto* eng = getEngine();
    return (eng && eng->applyActiveArray()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeClearSculptMask(JNIEnv* /*env*/, jclass /*clazz*/) {
    if (auto* eng = getEngine()) eng->clearSculptMask();
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeRemeshActive(JNIEnv* /*env*/, jclass /*clazz*/, jfloat targetEdgeLen) {
    auto* eng = getEngine();
    return (eng && eng->remeshActive(targetEdgeLen)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetSnapIncrement(JNIEnv* /*env*/, jclass /*clazz*/, jboolean enabled) {
    if (auto* eng = getEngine()) eng->setSnapIncrement(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetPrecisionMod(JNIEnv* /*env*/, jclass /*clazz*/, jboolean enabled) {
    if (auto* eng = getEngine()) eng->setPrecisionMod(enabled == JNI_TRUE);
}

JNIEXPORT jboolean JNICALL
Java_com_korbelo_app_EngineBridge_nativeSetActiveTransform(
    JNIEnv* /*env*/, jclass /*clazz*/,
    jfloat px, jfloat py, jfloat pz,
    jfloat rx, jfloat ry, jfloat rz,
    jfloat sx, jfloat sy, jfloat sz,
    jboolean pushUndo
) {
    auto* eng = getEngine();
    return (eng && eng->setActiveTransform(px, py, pz, rx, ry, rz, sx, sy, sz, pushUndo == JNI_TRUE))
        ? JNI_TRUE
        : JNI_FALSE;
}

} // extern "C"
