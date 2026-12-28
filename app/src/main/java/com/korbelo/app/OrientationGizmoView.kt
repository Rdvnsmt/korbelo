package com.korbelo.app

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Typeface
import android.util.AttributeSet
import android.view.HapticFeedbackConstants
import android.view.MotionEvent
import android.view.View
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.sin

class OrientationGizmoView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null
) : View(context, attrs) {

    var onPresetSelected: ((preset: Int) -> Unit)? = null
    var onToggleOrtho: (() -> Unit)? = null

    private var yaw: Float = 0.65f
    private var pitch: Float = 0.45f
    private var lastYaw: Float = Float.NaN
    private var lastPitch: Float = Float.NaN
    private var isLightTheme: Boolean = false

    private val bgPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.argb(120, 22, 24, 29)
        style = Paint.Style.FILL
    }
    private val borderPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.argb(90, 255, 255, 255)
        style = Paint.Style.STROKE
        strokeWidth = 1f * resources.displayMetrics.density
    }
    private val linePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeCap = Paint.Cap.ROUND
        strokeWidth = 2.2f * resources.displayMetrics.density
    }
    private val nodePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.FILL
    }
    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.WHITE
        textAlign = Paint.Align.CENTER
        typeface = Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD)
        textSize = 9.5f * resources.displayMetrics.density
    }

    private data class AxisNode(
        val label: String,
        val vx: Float,
        val vy: Float,
        val vz: Float,
        val color: Int,
        val positive: Boolean,
        val preset: Int,
        var sx: Float = 0f,
        var sy: Float = 0f,
        var depth: Float = 0f
    )

    private val nodes = arrayOf(
        AxisNode("X",  1f, 0f, 0f, Color.rgb(232, 78, 86),  true,  EngineBridge.CAM_RIGHT),
        AxisNode("-X", -1f, 0f, 0f, Color.rgb(150, 56, 62), false, EngineBridge.CAM_LEFT),
        AxisNode("Y",  0f, 1f, 0f, Color.rgb(92, 198, 98),  true,  EngineBridge.CAM_TOP),
        AxisNode("-Y", 0f, -1f, 0f, Color.rgb(62, 130, 66), false, EngineBridge.CAM_BOTTOM),
        AxisNode("Z",  0f, 0f, 1f, Color.rgb(74, 148, 240), true,  EngineBridge.CAM_FRONT),
        AxisNode("-Z", 0f, 0f, -1f, Color.rgb(50, 96, 156), false, EngineBridge.CAM_BACK)
    )

    fun updateAngles(newYaw: Float, newPitch: Float) {
        if (!newYaw.isNaN() && !newPitch.isNaN()) {
            if (kotlin.math.abs(newYaw - lastYaw) > 0.002f || kotlin.math.abs(newPitch - lastPitch) > 0.002f) {
                yaw = newYaw
                pitch = newPitch
                lastYaw = newYaw
                lastPitch = newPitch
                invalidate()
            }
        }
    }

    fun applyTheme(tokens: ThemeTokens) {
        isLightTheme = tokens.isLight
        bgPaint.color = if (isLightTheme) {
            Color.argb(175, 240, 242, 246)
        } else {
            Color.argb(135, 22, 24, 29)
        }
        borderPaint.color = if (isLightTheme) {
            Color.argb(70, 0, 0, 0)
        } else {
            Color.argb(70, 255, 255, 255)
        }
        invalidate()
    }

    private fun projectNodes() {
        val cx = width * 0.5f
        val cy = height * 0.5f
        val arm = (minOf(width, height) * 0.34f)

        // Match Camera::getEyePosition() spherical basis:
        // eyeDir = (cos(pitch)*sin(yaw), sin(pitch), cos(pitch)*cos(yaw))
        val cp = cos(pitch)
        val sp = sin(pitch)
        val cyaw = cos(yaw)
        val syaw = sin(yaw)

        val fwdX = -cp * syaw
        val fwdY = -sp
        val fwdZ = -cp * cyaw

        // right = normalize(cross(fwd, up(0,1,0))) = (cyaw, 0, -syaw)
        val rgtX = cyaw
        val rgtY = 0f
        val rgtZ = -syaw

        // camUp = cross(right, fwd)
        val upX = rgtY * fwdZ - rgtZ * fwdY
        val upY = rgtZ * fwdX - rgtX * fwdZ
        val upZ = rgtX * fwdY - rgtY * fwdX

        for (n in nodes) {
            val px = n.vx * rgtX + n.vy * rgtY + n.vz * rgtZ
            val py = n.vx * upX + n.vy * upY + n.vz * upZ
            val pz = -(n.vx * fwdX + n.vy * fwdY + n.vz * fwdZ) // positive toward camera
            n.sx = cx + px * arm
            n.sy = cy - py * arm
            n.depth = pz
        }
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val w = width.toFloat()
        val h = height.toFloat()
        if (w <= 0f || h <= 0f) return
        val cx = w * 0.5f
        val cy = h * 0.5f
        val bgRadius = minOf(w, h) * 0.46f
        canvas.drawCircle(cx, cy, bgRadius, bgPaint)
        canvas.drawCircle(cx, cy, bgRadius, borderPaint)

        projectNodes()
        val sorted = nodes.sortedBy { it.depth }
        val d = resources.displayMetrics.density
        val textOffset = (textPaint.descent() + textPaint.ascent()) * 0.5f

        for (n in sorted) {
            val alpha = (135 + ((n.depth + 1f) * 0.5f * 120f)).toInt().coerceIn(110, 255)
            val nodeRadius = (if (n.positive) 10.0f else 6.8f) * d
            if (n.positive) {
                linePaint.color = n.color
                linePaint.alpha = alpha
                canvas.drawLine(cx, cy, n.sx, n.sy, linePaint)
            }
            nodePaint.color = n.color
            nodePaint.alpha = alpha
            canvas.drawCircle(n.sx, n.sy, nodeRadius, nodePaint)

            if (n.positive || n.depth > -0.15f) {
                textPaint.alpha = alpha
                textPaint.textSize = (if (n.positive) 9.5f else 7.5f) * d
                canvas.drawText(n.label, n.sx, n.sy - textOffset, textPaint)
            }
        }
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        if (event.actionMasked == MotionEvent.ACTION_DOWN) {
            return true
        }
        if (event.actionMasked == MotionEvent.ACTION_UP) {
            projectNodes()
            val x = event.x
            val y = event.y
            val hitRadius = 15f * resources.displayMetrics.density
            val best = nodes
                .filter { hypot((x - it.sx).toDouble(), (y - it.sy).toDouble()) <= hitRadius }
                .maxByOrNull { it.depth }
            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK)
            if (best != null) {
                onPresetSelected?.invoke(best.preset)
            } else {
                onToggleOrtho?.invoke()
            }
            return true
        }
        return super.onTouchEvent(event)
    }
}
