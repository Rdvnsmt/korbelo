package com.korbelo.app

import android.content.Context
import android.opengl.GLSurfaceView
import android.os.SystemClock
import android.util.AttributeSet
import android.view.HapticFeedbackConstants
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.ScaleGestureDetector
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class ViewportGLSurfaceView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null
) : GLSurfaceView(context, attrs), GLSurfaceView.Renderer {

    companion object {
        private const val PALM_REJECTION_WINDOW_MS = 300L
        private const val TWO_FINGER_PAIR_WINDOW_MS = 180L
        private const val TWO_FINGER_TAP_MAX_DURATION_MS = 280L
    }

    var onStylusSideButton: ((x: Float, y: Float) -> Unit)? = null
    var onSecondaryClick: ((x: Float, y: Float) -> Unit)? = null
    var onUiRefreshRequested: (() -> Unit)? = null
    var onModalStatusChanged: ((String) -> Unit)? = null
    var onGizmoHudChanged: ((String) -> Unit)? = null
    var onTwoFingerUndo: (() -> Unit)? = null
    var onThreeFingerRedo: (() -> Unit)? = null
    var onPerfStatsUpdated: ((fps: Int, frameMs: Float) -> Unit)? = null
    var onCameraAnglesChanged: ((yaw: Float, pitch: Float) -> Unit)? = null
    var perfHudEnabled: Boolean = false
    var sculptModeActive: Boolean = false
    var onBoxRectChanged: ((active: Boolean, x0: Float, y0: Float, x1: Float, y1: Float) -> Unit)? = null
    var onKnifeLineChanged: ((active: Boolean, x0: Float, y0: Float, x1: Float, y1: Float, holdLock: Boolean) -> Unit)? = null
    var onKnifeLineCommitted: ((x0: Float, y0: Float, x1: Float, y1: Float, holdLock: Boolean) -> Unit)? = null
    var multiSelectEnabled: Boolean = false
    var touchEditEnabled: Boolean = false
    var boxSelectAllowed: Boolean = false
    var knifeCutMode: Boolean = false
    var modalActive: Boolean = false
    var lastStylusX: Float = -1f
    var lastStylusY: Float = -1f

    private var knifeDragging: Boolean = false
    private var knifeSourceTouch: Boolean = false
    private var knifeStartX: Float = 0f
    private var knifeStartY: Float = 0f
    private var knifeCurX: Float = 0f
    private var knifeCurY: Float = 0f
    private var knifeSecondFingerDown: Boolean = false
    private var knifeDwellLocked: Boolean = false
    private var knifeShiftMeta: Boolean = false
    private val knifeDwellMinLenPx: Float = 24f * resources.displayMetrics.density
    private val knifeDwellRunnable = Runnable {
        if (knifeDragging && !knifeDwellLocked) {
            val len = kotlin.math.hypot((knifeCurX - knifeStartX).toDouble(), (knifeCurY - knifeStartY).toDouble())
            if (len >= knifeDwellMinLenPx) {
                knifeDwellLocked = true
                performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK)
                onKnifeLineChanged?.invoke(true, knifeStartX, knifeStartY, knifeCurX, knifeCurY, true)
            }
        }
    }

    private fun currentKnifeHoldLock(): Boolean =
        knifeSecondFingerDown || knifeDwellLocked || knifeShiftMeta

    private fun resetKnifeHoldState() {
        removeCallbacks(knifeDwellRunnable)
        knifeSecondFingerDown = false
        knifeDwellLocked = false
        knifeShiftMeta = false
    }

    private fun scheduleKnifeDwell() {
        removeCallbacks(knifeDwellRunnable)
        if (!knifeDwellLocked && knifeDragging) {
            val len = kotlin.math.hypot((knifeCurX - knifeStartX).toDouble(), (knifeCurY - knifeStartY).toDouble())
            if (len >= knifeDwellMinLenPx) {
                postDelayed(knifeDwellRunnable, 350L)
            }
        }
    }

    private val boxSlopPx: Float = 10f * resources.displayMetrics.density
    private var boxPending: Boolean = false
    private var boxDragging: Boolean = false
    private var boxStartX: Float = 0f
    private var boxStartY: Float = 0f
    private var boxPressure: Float = 0f
    private var boxMulti: Boolean = false
    private var boxSourceTouch: Boolean = false

    private var lastModalPollMs: Long = 0L

    private var lastStylusTimestampMs: Long = 0L
    private var isStylusHovering: Boolean = false
    private var prevStylusButtonDown: Boolean = false

    private var stylusActive: Boolean = false
    private var touchStylusActive: Boolean = false
    private var isTwoFingerGesture: Boolean = false
    private var didOrbitThisTouch: Boolean = false
    private var lastTouchX: Float = 0f
    private var lastTouchY: Float = 0f
    private var lastFocusX: Float = 0f
    private var lastFocusY: Float = 0f

    // Two-finger tap -> Undo state
    private val twoFingerTapSlopPx: Float = 22f * resources.displayMetrics.density
    private val orbitStartSlopPx: Float = 10f * resources.displayMetrics.density
    private var firstFingerDownMs: Long = 0L
    private var twoFingerDownMs: Long = 0L
    private var twoFingerTapCandidate: Boolean = false
    private var twoFingerMaxPointers: Int = 0
    private var twoFingerMovedTooMuch: Boolean = false
    private var twoFingerStartX0: Float = 0f
    private var twoFingerStartY0: Float = 0f
    private var twoFingerStartX1: Float = 0f
    private var twoFingerStartY1: Float = 0f
    private var threeFingerTapCandidate: Boolean = false
    private var threeFingerDownMs: Long = 0L
    private var threeFingerStartX2: Float = 0f
    private var threeFingerStartY2: Float = 0f

    // Performance HUD tracking
    private var smoothedFrameMs: Float = 0f
    private var lastPerfEmitMs: Long = 0L
    private var perfFramesInWindow: Int = 0
    private var lastAngleEmitMs: Long = 0L

    private val scaleGestureDetector = ScaleGestureDetector(
        context,
        object : ScaleGestureDetector.SimpleOnScaleGestureListener() {
            override fun onScale(detector: ScaleGestureDetector): Boolean {
                val factor = detector.scaleFactor
                if (!factor.isFinite() || factor <= 0f || factor == 1f) return true
                if (twoFingerTapCandidate) {
                    return true
                }
                val clampedFactor = factor.coerceIn(0.85f, 1.18f)
                queueEvent {
                    EngineBridge.nativeZoom(clampedFactor)
                    requestRender()
                }
                return true
            }
        }
    )

    init {
        setEGLContextClientVersion(3)
        setEGLConfigChooser(8, 8, 8, 8, 24, 0)
        preserveEGLContextOnPause = true
        setRenderer(this)
        renderMode = RENDERMODE_WHEN_DIRTY
        isFocusable = true
        isFocusableInTouchMode = true
    }

    fun postEngineAction(action: () -> Unit, refreshUi: Boolean = true) {
        queueEvent {
            action()
            requestRender()
            if (refreshUi) {
                post { onUiRefreshRequested?.invoke() }
            }
        }
    }

    override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
        EngineBridge.nativeSurfaceCreated()
        post { onUiRefreshRequested?.invoke() }
    }

    override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
        EngineBridge.nativeSurfaceChanged(width, height)
        requestRender()
    }

    override fun onDrawFrame(gl: GL10?) {
        if (!perfHudEnabled) {
            EngineBridge.nativeRender()
        } else {
            val t0 = System.nanoTime()
            EngineBridge.nativeRender()
            val drawMs = (System.nanoTime() - t0) / 1_000_000f
            smoothedFrameMs = if (smoothedFrameMs <= 0.01f) drawMs else (smoothedFrameMs * 0.8f + drawMs * 0.2f)
            perfFramesInWindow++
            val nowMs = SystemClock.uptimeMillis()
            if (lastPerfEmitMs == 0L) lastPerfEmitMs = nowMs
            val elapsedMs = nowMs - lastPerfEmitMs
            if (elapsedMs >= 250L) {
                val estFps = if (perfFramesInWindow > 1 && elapsedMs > 0L) {
                    ((perfFramesInWindow * 1000f) / elapsedMs).toInt().coerceIn(1, 240)
                } else {
                    (1000f / smoothedFrameMs.coerceAtLeast(4.16f)).toInt().coerceIn(1, 240)
                }
                val msSnapshot = smoothedFrameMs
                perfFramesInWindow = 0
                lastPerfEmitMs = nowMs
                post { onPerfStatsUpdated?.invoke(estFps, msSnapshot) }
            }
        }
        val angleCallback = onCameraAnglesChanged
        if (angleCallback != null) {
            val nowMs = SystemClock.uptimeMillis()
            if (nowMs - lastAngleEmitMs >= 32L) {
                lastAngleEmitMs = nowMs
                val angles = EngineBridge.nativeGetCameraAngles()
                if (angles.size >= 2) {
                    val yaw = angles[0]
                    val pitch = angles[1]
                    post { angleCallback(yaw, pitch) }
                }
            }
        }
    }

    private fun hasStylusPointer(event: MotionEvent): Boolean {
        for (i in 0 until event.pointerCount) {
            if (event.getToolType(i) == MotionEvent.TOOL_TYPE_STYLUS) {
                return true
            }
        }
        return false
    }

    private fun findStylusPointerIndex(event: MotionEvent): Int {
        for (i in 0 until event.pointerCount) {
            if (event.getToolType(i) == MotionEvent.TOOL_TYPE_STYLUS) {
                return i
            }
        }
        return -1
    }

    private fun checkStylusSideButton(event: MotionEvent, x: Float, y: Float): Boolean {
        val buttonNow = (event.buttonState and MotionEvent.BUTTON_STYLUS_PRIMARY) != 0
        val risingEdge = (buttonNow && !prevStylusButtonDown) ||
            (event.actionMasked == MotionEvent.ACTION_BUTTON_PRESS &&
                event.actionButton == MotionEvent.BUTTON_STYLUS_PRIMARY)
        prevStylusButtonDown = buttonNow
        if (risingEdge) {
            lastStylusTimestampMs = SystemClock.uptimeMillis()
            onStylusSideButton?.invoke(x, y)
            return true
        }
        return false
    }

    private fun shouldRejectFinger(): Boolean {
        if (isStylusHovering) return true
        val elapsed = SystemClock.uptimeMillis() - lastStylusTimestampMs
        return lastStylusTimestampMs != 0L && elapsed < PALM_REJECTION_WINDOW_MS
    }

    override fun onHoverEvent(event: MotionEvent): Boolean {
        if (hasStylusPointer(event)) {
            val idx = findStylusPointerIndex(event).coerceAtLeast(0)
            val x = event.getX(idx)
            val y = event.getY(idx)
            lastStylusX = x
            lastStylusY = y
            lastStylusTimestampMs = SystemClock.uptimeMillis()

            when (event.actionMasked) {
                MotionEvent.ACTION_HOVER_ENTER,
                MotionEvent.ACTION_HOVER_MOVE -> {
                    isStylusHovering = true
                    checkStylusSideButton(event, x, y)
                    if (sculptModeActive && !stylusActive) {
                        queueEvent {
                            EngineBridge.nativeStylusHover(x, y)
                            requestRender()
                        }
                    }
                }
                MotionEvent.ACTION_HOVER_EXIT -> {
                    isStylusHovering = false
                    prevStylusButtonDown = (event.buttonState and MotionEvent.BUTTON_STYLUS_PRIMARY) != 0
                    if (sculptModeActive) {
                        queueEvent {
                            EngineBridge.nativeStylusHover(-1f, -1f)
                            requestRender()
                        }
                    }
                }
                MotionEvent.ACTION_BUTTON_PRESS,
                MotionEvent.ACTION_BUTTON_RELEASE -> {
                    checkStylusSideButton(event, x, y)
                }
            }
            return true
        }
        return super.onHoverEvent(event)
    }

    override fun onGenericMotionEvent(event: MotionEvent): Boolean {
        if (event.actionMasked == MotionEvent.ACTION_BUTTON_PRESS &&
            event.actionButton == MotionEvent.BUTTON_SECONDARY) {
            stylusActive = false
            touchStylusActive = false
            onSecondaryClick?.invoke(event.x, event.y)
            return true
        }
        if (event.actionMasked == MotionEvent.ACTION_BUTTON_RELEASE &&
            event.actionButton == MotionEvent.BUTTON_SECONDARY) {
            return true
        }
        return super.onGenericMotionEvent(event)
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val now = SystemClock.uptimeMillis()

        // Intercept hardware mouse right-click (Blender reset-to-default / context menu)
        val isSecondaryPress =
            (event.actionMasked == MotionEvent.ACTION_DOWN &&
                (event.buttonState and MotionEvent.BUTTON_SECONDARY) != 0) ||
            (event.actionMasked == MotionEvent.ACTION_BUTTON_PRESS &&
                event.actionButton == MotionEvent.BUTTON_SECONDARY)
        if (isSecondaryPress) {
            stylusActive = false
            touchStylusActive = false
            onSecondaryClick?.invoke(event.x, event.y)
            return true
        }
        if (event.actionMasked == MotionEvent.ACTION_BUTTON_RELEASE &&
            event.actionButton == MotionEvent.BUTTON_SECONDARY) {
            return true
        }

        // Priority 1: S Pen / Stylus input
        val stylusIndex = findStylusPointerIndex(event)
        if (stylusIndex >= 0 || stylusActive) {
            if (stylusIndex >= 0) {
                lastStylusTimestampMs = now
                val x = event.getX(stylusIndex)
                val y = event.getY(stylusIndex)
                lastStylusX = x
                lastStylusY = y
                val pressure = event.getPressure(stylusIndex).coerceIn(0f, 1f)

                if (checkStylusSideButton(event, x, y)) {
                    if (stylusActive) {
                        stylusActive = false
                        queueEvent {
                            EngineBridge.nativeStylusUp(x, y)
                            requestRender()
                        }
                    }
                    return true
                }

                when (event.actionMasked) {
                    MotionEvent.ACTION_DOWN,
                    MotionEvent.ACTION_POINTER_DOWN -> {
                        if (event.getToolType(event.actionIndex) != MotionEvent.TOOL_TYPE_STYLUS &&
                            stylusActive && knifeDragging && !knifeSourceTouch) {
                            knifeSecondFingerDown = true
                            knifeShiftMeta = (event.metaState and KeyEvent.META_SHIFT_ON) != 0
                            onKnifeLineChanged?.invoke(true, knifeStartX, knifeStartY, knifeCurX, knifeCurY, true)
                            return true
                        }
                        if (event.getToolType(event.actionIndex) == MotionEvent.TOOL_TYPE_STYLUS || !stylusActive) {
                            stylusActive = true
                            val multi = multiSelectEnabled
                            if (knifeCutMode) {
                                resetKnifeHoldState()
                                knifeDragging = true
                                knifeSourceTouch = false
                                knifeStartX = x
                                knifeStartY = y
                                knifeCurX = x
                                knifeCurY = y
                                knifeShiftMeta = (event.metaState and KeyEvent.META_SHIFT_ON) != 0
                                onKnifeLineChanged?.invoke(true, x, y, x, y, currentKnifeHoldLock())
                            } else if (boxSelectAllowed && !sculptModeActive) {
                                boxPending = true
                                boxDragging = false
                                boxSourceTouch = false
                                boxStartX = x
                                boxStartY = y
                                boxPressure = pressure
                                boxMulti = multi
                            } else {
                                queueEvent {
                                    EngineBridge.nativeStylusDown(x, y, pressure, multi)
                                    requestRender()
                                }
                            }
                        }
                    }
                    MotionEvent.ACTION_POINTER_UP -> {
                        if (knifeDragging && !knifeSourceTouch &&
                            event.getToolType(event.actionIndex) != MotionEvent.TOOL_TYPE_STYLUS) {
                            knifeSecondFingerDown = false
                            onKnifeLineChanged?.invoke(
                                true, knifeStartX, knifeStartY, knifeCurX, knifeCurY, currentKnifeHoldLock()
                            )
                        }
                    }
                    MotionEvent.ACTION_MOVE -> {
                        if (stylusActive) {
                            if (knifeDragging && !knifeSourceTouch) {
                                knifeCurX = x
                                knifeCurY = y
                                knifeShiftMeta = (event.metaState and KeyEvent.META_SHIFT_ON) != 0
                                scheduleKnifeDwell()
                                onKnifeLineChanged?.invoke(true, knifeStartX, knifeStartY, x, y, currentKnifeHoldLock())
                            } else if (boxPending && !boxSourceTouch) {
                                val dist = kotlin.math.hypot((x - boxStartX).toDouble(), (y - boxStartY).toDouble())
                                if (boxDragging || dist >= boxSlopPx) {
                                    boxDragging = true
                                    val sx = boxStartX
                                    val sy = boxStartY
                                    onBoxRectChanged?.invoke(true, sx, sy, x, y)
                                }
                            } else {
                                val pollModal = (now - lastModalPollMs) >= 30L
                                if (pollModal) lastModalPollMs = now
                                queueEvent {
                                    EngineBridge.nativeStylusMove(x, y, pressure)
                                    requestRender()
                                    if (pollModal) {
                                        val info = EngineBridge.nativeGetModalInfo()
                                        val gInfo = EngineBridge.nativeGetGizmoHudInfo()
                                        post {
                                            onModalStatusChanged?.invoke(info)
                                            onGizmoHudChanged?.invoke(gInfo)
                                        }
                                    }
                                }
                            }
                        }
                    }
                    MotionEvent.ACTION_UP,
                    MotionEvent.ACTION_CANCEL -> {
                        stylusActive = false
                        prevStylusButtonDown = false
                        if (knifeDragging && !knifeSourceTouch) {
                            val sx = knifeStartX
                            val sy = knifeStartY
                            val hold = currentKnifeHoldLock() || (event.metaState and KeyEvent.META_SHIFT_ON) != 0
                            knifeDragging = false
                            resetKnifeHoldState()
                            onKnifeLineChanged?.invoke(false, 0f, 0f, 0f, 0f, false)
                            if (event.actionMasked == MotionEvent.ACTION_UP) {
                                onKnifeLineCommitted?.invoke(sx, sy, x, y, hold)
                            }
                        } else if (boxPending && !boxSourceTouch) {
                            val didDrag = boxDragging
                            val sx = boxStartX
                            val sy = boxStartY
                            val p = boxPressure
                            val multi = boxMulti
                            boxPending = false
                            boxDragging = false
                            onBoxRectChanged?.invoke(false, 0f, 0f, 0f, 0f)
                            if (event.actionMasked == MotionEvent.ACTION_UP) {
                                queueEvent {
                                    if (didDrag) {
                                        EngineBridge.nativeBoxSelect(sx, sy, x, y, multi)
                                    } else {
                                        EngineBridge.nativeStylusDown(sx, sy, p, multi)
                                        EngineBridge.nativeStylusUp(x, y)
                                    }
                                    val info = EngineBridge.nativeGetModalInfo()
                                    requestRender()
                                    post {
                                        onModalStatusChanged?.invoke(info)
                                        onUiRefreshRequested?.invoke()
                                    }
                                }
                            }
                        } else {
                            queueEvent {
                                EngineBridge.nativeStylusUp(x, y)
                                val info = EngineBridge.nativeGetModalInfo()
                                requestRender()
                                post {
                                    onModalStatusChanged?.invoke(info)
                                    onGizmoHudChanged?.invoke("")
                                    onUiRefreshRequested?.invoke()
                                }
                            }
                        }
                    }
                    MotionEvent.ACTION_POINTER_UP -> {
                        if (event.actionIndex == stylusIndex) {
                            stylusActive = false
                            if (boxPending && !boxSourceTouch) {
                                val didDrag = boxDragging
                                val sx = boxStartX
                                val sy = boxStartY
                                val p = boxPressure
                                val multi = boxMulti
                                boxPending = false
                                boxDragging = false
                                onBoxRectChanged?.invoke(false, 0f, 0f, 0f, 0f)
                                queueEvent {
                                    if (didDrag) {
                                        EngineBridge.nativeBoxSelect(sx, sy, x, y, multi)
                                    } else {
                                        EngineBridge.nativeStylusDown(sx, sy, p, multi)
                                        EngineBridge.nativeStylusUp(x, y)
                                    }
                                    val info = EngineBridge.nativeGetModalInfo()
                                    requestRender()
                                    post {
                                        onModalStatusChanged?.invoke(info)
                                        onUiRefreshRequested?.invoke()
                                    }
                                }
                            } else {
                                queueEvent {
                                    EngineBridge.nativeStylusUp(x, y)
                                    val info = EngineBridge.nativeGetModalInfo()
                                    requestRender()
                                    post {
                                        onModalStatusChanged?.invoke(info)
                                        onUiRefreshRequested?.invoke()
                                    }
                                }
                            }
                        }
                    }
                }
            } else if (event.actionMasked == MotionEvent.ACTION_UP || event.actionMasked == MotionEvent.ACTION_CANCEL) {
                stylusActive = false
                prevStylusButtonDown = false
            }
            return true
        }

        // Priority 2: Hardware-grade palm rejection for finger/palm touches
        if (shouldRejectFinger()) {
            return true
        }

        // Always feed multi-touch pinch detector when 2+ pointers are down (except during Knife Cut or 3-finger gestures)
        if (!knifeDragging && !threeFingerTapCandidate && twoFingerMaxPointers < 3 && (event.pointerCount >= 2 || isTwoFingerGesture)) {
            scaleGestureDetector.onTouchEvent(event)
        }

        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                isTwoFingerGesture = false
                firstFingerDownMs = now
                twoFingerMaxPointers = 1
                twoFingerTapCandidate = false
                threeFingerTapCandidate = false
                twoFingerMovedTooMuch = false
                twoFingerStartX0 = event.x
                twoFingerStartY0 = event.y
                lastTouchX = event.x
                lastTouchY = event.y
                if (knifeCutMode) {
                    resetKnifeHoldState()
                    touchStylusActive = true
                    knifeDragging = true
                    knifeSourceTouch = true
                    knifeStartX = event.x
                    knifeStartY = event.y
                    knifeCurX = event.x
                    knifeCurY = event.y
                    knifeShiftMeta = (event.metaState and KeyEvent.META_SHIFT_ON) != 0
                    onKnifeLineChanged?.invoke(true, event.x, event.y, event.x, event.y, currentKnifeHoldLock())
                } else if (touchEditEnabled || modalActive) {
                    touchStylusActive = true
                    val x = event.x
                    val y = event.y
                    val p = event.pressure.coerceIn(0f, 1f)
                    val multi = multiSelectEnabled
                    if (boxSelectAllowed && !sculptModeActive) {
                        boxPending = true
                        boxDragging = false
                        boxSourceTouch = true
                        boxStartX = x
                        boxStartY = y
                        boxPressure = p
                        boxMulti = multi
                    } else {
                        queueEvent {
                            EngineBridge.nativeStylusDown(x, y, p, multi)
                            requestRender()
                        }
                    }
                }
            }

            MotionEvent.ACTION_POINTER_DOWN -> {
                if (knifeDragging && knifeSourceTouch && touchStylusActive) {
                    // Holding a 2nd finger during Knife Cut enables angle/axis lock!
                    knifeSecondFingerDown = true
                    knifeShiftMeta = (event.metaState and KeyEvent.META_SHIFT_ON) != 0
                    onKnifeLineChanged?.invoke(true, knifeStartX, knifeStartY, knifeCurX, knifeCurY, true)
                    return true
                }
                if (touchStylusActive) {
                    val x = lastTouchX
                    val y = lastTouchY
                    touchStylusActive = false
                    if (knifeDragging && knifeSourceTouch) {
                        knifeDragging = false
                        resetKnifeHoldState()
                        onKnifeLineChanged?.invoke(false, 0f, 0f, 0f, 0f, false)
                    } else if (boxPending && boxSourceTouch) {
                        boxPending = false
                        boxDragging = false
                        onBoxRectChanged?.invoke(false, 0f, 0f, 0f, 0f)
                    } else {
                        queueEvent {
                            EngineBridge.nativeStylusUp(x, y)
                            requestRender()
                        }
                    }
                }
                isTwoFingerGesture = true
                twoFingerMaxPointers = maxOf(twoFingerMaxPointers, event.pointerCount)
                if (event.pointerCount == 2 && (now - firstFingerDownMs) <= TWO_FINGER_PAIR_WINDOW_MS && !twoFingerMovedTooMuch) {
                    twoFingerTapCandidate = true
                    threeFingerTapCandidate = false
                    twoFingerDownMs = now
                    twoFingerStartX0 = event.getX(0)
                    twoFingerStartY0 = event.getY(0)
                    twoFingerStartX1 = event.getX(1)
                    twoFingerStartY1 = event.getY(1)
                } else if (event.pointerCount == 3 && (now - firstFingerDownMs) <= 240L && !twoFingerMovedTooMuch) {
                    twoFingerTapCandidate = false
                    threeFingerTapCandidate = true
                    threeFingerDownMs = now
                    twoFingerStartX0 = event.getX(0)
                    twoFingerStartY0 = event.getY(0)
                    twoFingerStartX1 = event.getX(1)
                    twoFingerStartY1 = event.getY(1)
                    threeFingerStartX2 = event.getX(2)
                    threeFingerStartY2 = event.getY(2)
                } else {
                    twoFingerTapCandidate = false
                    threeFingerTapCandidate = false
                }
                lastFocusX = computeFocusX(event)
                lastFocusY = computeFocusY(event)
            }

            MotionEvent.ACTION_MOVE -> {
                if (event.pointerCount >= 2) {
                    isTwoFingerGesture = true
                    val fx = computeFocusX(event)
                    val fy = computeFocusY(event)
                    if (twoFingerMaxPointers >= 3) {
                        if (threeFingerTapCandidate && event.pointerCount >= 3) {
                            val moved0 = kotlin.math.hypot(
                                (event.getX(0) - twoFingerStartX0).toDouble(),
                                (event.getY(0) - twoFingerStartY0).toDouble()
                            )
                            val moved1 = kotlin.math.hypot(
                                (event.getX(1) - twoFingerStartX1).toDouble(),
                                (event.getY(1) - twoFingerStartY1).toDouble()
                            )
                            val moved2 = kotlin.math.hypot(
                                (event.getX(2) - threeFingerStartX2).toDouble(),
                                (event.getY(2) - threeFingerStartY2).toDouble()
                            )
                            if (moved0 > twoFingerTapSlopPx ||
                                moved1 > twoFingerTapSlopPx ||
                                moved2 > twoFingerTapSlopPx ||
                                (now - threeFingerDownMs) > 320L
                            ) {
                                threeFingerTapCandidate = false
                                twoFingerMovedTooMuch = true
                            }
                        } else if (threeFingerTapCandidate && (now - threeFingerDownMs) > 320L) {
                            threeFingerTapCandidate = false
                        }
                        lastFocusX = fx
                        lastFocusY = fy
                        return true
                    }
                    if (twoFingerTapCandidate) {
                        val moved0 = kotlin.math.hypot(
                            (event.getX(0) - twoFingerStartX0).toDouble(),
                            (event.getY(0) - twoFingerStartY0).toDouble()
                        )
                        val moved1 = kotlin.math.hypot(
                            (event.getX(1) - twoFingerStartX1).toDouble(),
                            (event.getY(1) - twoFingerStartY1).toDouble()
                        )
                        if (moved0 <= twoFingerTapSlopPx &&
                            moved1 <= twoFingerTapSlopPx &&
                            (now - twoFingerDownMs) <= TWO_FINGER_TAP_MAX_DURATION_MS
                        ) {
                            lastFocusX = fx
                            lastFocusY = fy
                            return true
                        }
                        twoFingerTapCandidate = false
                        twoFingerMovedTooMuch = true
                    }
                    val dx = (fx - lastFocusX).coerceIn(-120f, 120f)
                    val dy = (fy - lastFocusY).coerceIn(-120f, 120f)
                    lastFocusX = fx
                    lastFocusY = fy
                    if (dx != 0f || dy != 0f) {
                        queueEvent {
                            EngineBridge.nativePan(dx, dy)
                            requestRender()
                        }
                    }
                } else if (!isTwoFingerGesture) {
                    val x = event.x
                    val y = event.y
                    val moved = kotlin.math.hypot(
                        (x - twoFingerStartX0).toDouble(),
                        (y - twoFingerStartY0).toDouble()
                    )
                    if (moved > twoFingerTapSlopPx) {
                        twoFingerMovedTooMuch = true
                    }
                    if (knifeDragging && knifeSourceTouch && touchStylusActive) {
                        knifeCurX = x
                        knifeCurY = y
                        knifeShiftMeta = (event.metaState and KeyEvent.META_SHIFT_ON) != 0
                        scheduleKnifeDwell()
                        onKnifeLineChanged?.invoke(true, knifeStartX, knifeStartY, x, y, currentKnifeHoldLock())
                    } else if (touchEditEnabled && touchStylusActive) {
                        if (boxPending && boxSourceTouch) {
                            val dist = kotlin.math.hypot((x - boxStartX).toDouble(), (y - boxStartY).toDouble())
                            if (boxDragging || dist >= boxSlopPx) {
                                boxDragging = true
                                val sx = boxStartX
                                val sy = boxStartY
                                onBoxRectChanged?.invoke(true, sx, sy, x, y)
                            }
                        } else {
                            val p = event.pressure.coerceIn(0f, 1f)
                            val pollModal = (now - lastModalPollMs) >= 30L
                            if (pollModal) lastModalPollMs = now
                            queueEvent {
                                EngineBridge.nativeStylusMove(x, y, p)
                                requestRender()
                                if (pollModal) {
                                    val info = EngineBridge.nativeGetModalInfo()
                                    val gInfo = EngineBridge.nativeGetGizmoHudInfo()
                                    post {
                                        onModalStatusChanged?.invoke(info)
                                        onGizmoHudChanged?.invoke(gInfo)
                                    }
                                }
                            }
                        }
                    } else {
                        if (!didOrbitThisTouch && moved < orbitStartSlopPx) {
                            lastTouchX = x
                            lastTouchY = y
                        } else {
                            val dx = if (didOrbitThisTouch) x - lastTouchX else 0f
                            val dy = if (didOrbitThisTouch) y - lastTouchY else 0f
                            didOrbitThisTouch = true
                            if (dx != 0f || dy != 0f) {
                                queueEvent {
                                    EngineBridge.nativeOrbit(dx, dy)
                                    requestRender()
                                }
                            }
                        }
                    }
                    lastTouchX = x
                    lastTouchY = y
                }
            }

            MotionEvent.ACTION_POINTER_UP -> {
                if (knifeDragging && knifeSourceTouch && touchStylusActive && event.pointerCount <= 2) {
                    knifeSecondFingerDown = false
                    onKnifeLineChanged?.invoke(
                        true, knifeStartX, knifeStartY, knifeCurX, knifeCurY, currentKnifeHoldLock()
                    )
                    return true
                }
                if (event.pointerCount <= 2) {
                    val remaining = if (event.actionIndex == 0) 1 else 0
                    if (remaining < event.pointerCount) {
                        lastTouchX = event.getX(remaining)
                        lastTouchY = event.getY(remaining)
                        lastFocusX = lastTouchX
                        lastFocusY = lastTouchY
                    }
                } else {
                    var sumX = 0f
                    var sumY = 0f
                    var cnt = 0
                    for (i in 0 until event.pointerCount) {
                        if (i == event.actionIndex) continue
                        sumX += event.getX(i)
                        sumY += event.getY(i)
                        cnt++
                    }
                    if (cnt > 0) {
                        lastFocusX = sumX / cnt
                        lastFocusY = sumY / cnt
                    }
                }
            }

            MotionEvent.ACTION_UP -> {
                if (threeFingerTapCandidate &&
                    twoFingerMaxPointers == 3 &&
                    !twoFingerMovedTooMuch &&
                    (now - threeFingerDownMs) <= 320L
                ) {
                    onThreeFingerRedo?.invoke()
                } else if (twoFingerTapCandidate &&
                    twoFingerMaxPointers == 2 &&
                    !twoFingerMovedTooMuch &&
                    (now - twoFingerDownMs) <= TWO_FINGER_TAP_MAX_DURATION_MS
                ) {
                    onTwoFingerUndo?.invoke()
                }
                threeFingerTapCandidate = false
                resetTwoFingerTapState()
                if (touchStylusActive) {
                    val x = event.x
                    val y = event.y
                    touchStylusActive = false
                    if (knifeDragging && knifeSourceTouch) {
                        val sx = knifeStartX
                        val sy = knifeStartY
                        val hold = currentKnifeHoldLock() || (event.metaState and KeyEvent.META_SHIFT_ON) != 0
                        knifeDragging = false
                        resetKnifeHoldState()
                        onKnifeLineChanged?.invoke(false, 0f, 0f, 0f, 0f, false)
                        onKnifeLineCommitted?.invoke(sx, sy, x, y, hold)
                    } else if (boxPending && boxSourceTouch) {
                        val didDrag = boxDragging
                        val sx = boxStartX
                        val sy = boxStartY
                        val p = boxPressure
                        val multi = boxMulti
                        boxPending = false
                        boxDragging = false
                        onBoxRectChanged?.invoke(false, 0f, 0f, 0f, 0f)
                        queueEvent {
                            if (didDrag) {
                                EngineBridge.nativeBoxSelect(sx, sy, x, y, multi)
                            } else {
                                EngineBridge.nativeStylusDown(sx, sy, p, multi)
                                EngineBridge.nativeStylusUp(x, y)
                            }
                            val info = EngineBridge.nativeGetModalInfo()
                            requestRender()
                            post {
                                onModalStatusChanged?.invoke(info)
                                onUiRefreshRequested?.invoke()
                            }
                        }
                    } else {
                        queueEvent {
                            EngineBridge.nativeStylusUp(x, y)
                            val info = EngineBridge.nativeGetModalInfo()
                            requestRender()
                            post {
                                onModalStatusChanged?.invoke(info)
                                onGizmoHudChanged?.invoke("")
                                onUiRefreshRequested?.invoke()
                            }
                        }
                    }
                } else if (didOrbitThisTouch) {
                    // Refresh UI so Auto-Perspective turns off the Orto chip immediately
                    post { onUiRefreshRequested?.invoke() }
                } else if (!isTwoFingerGesture && !twoFingerMovedTooMuch && twoFingerMaxPointers == 1 && modalActive) {
                    // Tap anywhere on screen with a finger to confirm active modal op
                    val tx = event.x
                    val ty = event.y
                    queueEvent {
                        EngineBridge.nativeStylusDown(tx, ty, 1f, false)
                        EngineBridge.nativeStylusUp(tx, ty)
                        val info = EngineBridge.nativeGetModalInfo()
                        requestRender()
                        post {
                            onModalStatusChanged?.invoke(info)
                            onUiRefreshRequested?.invoke()
                        }
                    }
                }
                didOrbitThisTouch = false
                isTwoFingerGesture = false
            }

            MotionEvent.ACTION_CANCEL -> {
                resetTwoFingerTapState()
                if (touchStylusActive) {
                    val x = event.x
                    val y = event.y
                    touchStylusActive = false
                    if (knifeDragging && knifeSourceTouch) {
                        knifeDragging = false
                        resetKnifeHoldState()
                        onKnifeLineChanged?.invoke(false, 0f, 0f, 0f, 0f, false)
                    } else if (boxPending && boxSourceTouch) {
                        boxPending = false
                        boxDragging = false
                        onBoxRectChanged?.invoke(false, 0f, 0f, 0f, 0f)
                    } else {
                        queueEvent {
                            EngineBridge.nativeStylusUp(x, y)
                            val info = EngineBridge.nativeGetModalInfo()
                            requestRender()
                            post {
                                onModalStatusChanged?.invoke(info)
                                onGizmoHudChanged?.invoke("")
                                onUiRefreshRequested?.invoke()
                            }
                        }
                    }
                } else if (didOrbitThisTouch) {
                    // Refresh UI so Auto-Perspective turns off the Orto chip immediately
                    post { onUiRefreshRequested?.invoke() }
                } else if (!isTwoFingerGesture && !twoFingerMovedTooMuch && twoFingerMaxPointers == 1 && modalActive) {
                    // Tap anywhere on screen with a finger to confirm active modal op
                    val tx = event.x
                    val ty = event.y
                    queueEvent {
                        EngineBridge.nativeStylusDown(tx, ty, 1f, false)
                        EngineBridge.nativeStylusUp(tx, ty)
                        val info = EngineBridge.nativeGetModalInfo()
                        requestRender()
                        post {
                            onModalStatusChanged?.invoke(info)
                            onUiRefreshRequested?.invoke()
                        }
                    }
                }
                didOrbitThisTouch = false
                isTwoFingerGesture = false
            }
        }
        return true
    }

    private fun resetTwoFingerTapState() {
        twoFingerTapCandidate = false
        twoFingerMaxPointers = 0
        twoFingerMovedTooMuch = false
        firstFingerDownMs = 0L
        twoFingerDownMs = 0L
    }

    private fun computeFocusX(event: MotionEvent): Float {
        var sum = 0f
        for (i in 0 until event.pointerCount) sum += event.getX(i)
        return if (event.pointerCount > 0) sum / event.pointerCount else 0f
    }

    private fun computeFocusY(event: MotionEvent): Float {
        var sum = 0f
        for (i in 0 until event.pointerCount) sum += event.getY(i)
        return if (event.pointerCount > 0) sum / event.pointerCount else 0f
    }
}
