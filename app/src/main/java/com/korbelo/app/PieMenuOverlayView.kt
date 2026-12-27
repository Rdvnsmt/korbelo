package com.korbelo.app

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.util.AttributeSet
import android.view.MotionEvent
import android.view.View
import androidx.core.content.ContextCompat
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.sin

class PieMenuOverlayView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null
) : View(context, attrs) {

    companion object {
        const val TAG_MAIN = "MAIN"
        const val TAG_EXTRUDE = "EXTRUDE"

        fun mainSlices(context: Context): List<String> = listOf(
            context.getString(R.string.op_extrude),
            context.getString(R.string.op_inset),
            context.getString(R.string.op_bevel),
            context.getString(R.string.op_subdivide),
            context.getString(R.string.op_bridge),
            context.getString(R.string.op_fill),
            context.getString(R.string.op_delete),
            context.getString(R.string.pie_mode_switch)
        )

        fun extrudeSlices(context: Context): List<String> = listOf(
            context.getString(R.string.pie_region),
            context.getString(R.string.pie_normals),
            context.getString(R.string.pie_individual),
            context.getString(R.string.pie_scale),
            context.getString(R.string.pie_back)
        )

        val MAIN_SLICES = listOf(
            "Extrude",
            "Inset",
            "Bevel",
            "Subdivide",
            "Bridge",
            "Doldur",
            "Sil",
            "Obje/Edit"
        )

        val EXTRUDE_SLICES = listOf(
            "Region",
            "Along Normals",
            "Individual",
            "Scale",
            "Back"
        )
    }

    var onSliceSelected: ((menuTag: String, index: Int, label: String, centerX: Float, centerY: Float) -> Unit)? = null

    private var currentSlices: List<String> = MAIN_SLICES
    private var currentMenuTag: String = TAG_MAIN

    private val density = context.resources.displayMetrics.density
    private val outerRadius = 152f * density
    private val innerRadius = 46f * density
    private val labelRadius = 101f * density

    private var centerX = 0f
    private var centerY = 0f
    private var activeSlice = -1
    private val outerRect = RectF()
    private val innerRect = RectF()

    private val dimPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.argb(64, 0, 0, 0)
        style = Paint.Style.FILL
    }

    private val slicePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ContextCompat.getColor(context, R.color.bg_panel)
        style = Paint.Style.FILL
    }

    private val activeSlicePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ContextCompat.getColor(context, R.color.bg_button_active)
        style = Paint.Style.FILL
    }

    private val borderPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ContextCompat.getColor(context, R.color.border_subtle)
        style = Paint.Style.STROKE
        strokeWidth = 1f * density
    }

    private val activeBorderPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ContextCompat.getColor(context, R.color.accent_primary)
        style = Paint.Style.STROKE
        strokeWidth = 1.25f * density
    }

    private val centerPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ContextCompat.getColor(context, R.color.bg_primary)
        style = Paint.Style.FILL
    }

    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ContextCompat.getColor(context, R.color.text_primary)
        textSize = 11f * density
        textAlign = Paint.Align.CENTER
    }

    private val activeTextPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ContextCompat.getColor(context, R.color.accent_text)
        textSize = 11f * density
        textAlign = Paint.Align.CENTER
    }

    private val centerTextPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ContextCompat.getColor(context, R.color.text_secondary)
        textSize = 10.5f * density
        textAlign = Paint.Align.CENTER
    }

    fun applyTheme(tokens: ThemeTokens) {
        slicePaint.color = tokens.panel
        activeSlicePaint.color = tokens.surfaceHover
        borderPaint.color = tokens.border
        activeBorderPaint.color = tokens.accent
        centerPaint.color = tokens.bg
        textPaint.color = tokens.text
        activeTextPaint.color = tokens.accentText
        centerTextPaint.color = tokens.textMuted
        invalidate()
    }

    private fun sweepDeg(): Float = 360f / currentSlices.size.coerceAtLeast(1)
    private fun startOffsetDeg(): Float = -90f - sweepDeg() / 2f

    fun showAt(
        x: Float,
        y: Float,
        slices: List<String> = mainSlices(context),
        menuTag: String = TAG_MAIN
    ) {
        currentSlices = if (slices.isNotEmpty()) slices else mainSlices(context)
        currentMenuTag = menuTag
        val margin = outerRadius + 16f * density
        val maxW = width.toFloat().coerceAtLeast(margin * 2f)
        val maxH = height.toFloat().coerceAtLeast(margin * 2f)
        centerX = x.coerceIn(margin, maxW - margin)
        centerY = y.coerceIn(margin, maxH - margin)
        activeSlice = -1
        visibility = VISIBLE
        invalidate()
    }

    fun dismiss() {
        activeSlice = -1
        visibility = GONE
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        if (visibility != VISIBLE) return

        val sliceCount = currentSlices.size
        val sweep = sweepDeg()
        val startOffset = startOffsetDeg()

        // Subtle dark backdrop
        canvas.drawRect(0f, 0f, width.toFloat(), height.toFloat(), dimPaint)

        outerRect.set(
            centerX - outerRadius,
            centerY - outerRadius,
            centerX + outerRadius,
            centerY + outerRadius
        )
        innerRect.set(
            centerX - innerRadius,
            centerY - innerRadius,
            centerX + innerRadius,
            centerY + innerRadius
        )

        for (i in 0 until sliceCount) {
            val startAngle = startOffset + i * sweep
            val paint = if (i == activeSlice) activeSlicePaint else slicePaint
            val bPaint = if (i == activeSlice) activeBorderPaint else borderPaint
            canvas.drawArc(outerRect, startAngle, sweep, true, paint)
            canvas.drawArc(outerRect, startAngle, sweep, true, bPaint)
        }

        // Center cutout
        canvas.drawCircle(centerX, centerY, innerRadius, centerPaint)
        canvas.drawCircle(centerX, centerY, innerRadius, borderPaint)

        // Draw slice labels
        for (i in 0 until sliceCount) {
            val midDeg = startOffset + (i + 0.5f) * sweep
            val rad = Math.toRadians(midDeg.toDouble())
            val lx = centerX + (cos(rad) * labelRadius).toFloat()
            val ly = centerY + (sin(rad) * labelRadius).toFloat()
            val tp = if (i == activeSlice) activeTextPaint else textPaint
            val baseline = ly - (tp.descent() + tp.ascent()) / 2f
            canvas.drawText(currentSlices[i], lx, baseline, tp)
        }

        val centerLabel = when {
            activeSlice in currentSlices.indices -> currentSlices[activeSlice]
            currentMenuTag == TAG_EXTRUDE -> context.getString(R.string.op_extrude)
            else -> context.getString(R.string.pie_close)
        }
        val cb = centerY - (centerTextPaint.descent() + centerTextPaint.ascent()) / 2f
        canvas.drawText(centerLabel, centerX, cb, centerTextPaint)
    }

    private fun hitTestSlice(x: Float, y: Float): Int {
        val sliceCount = currentSlices.size
        val sweep = sweepDeg()
        val startOffset = startOffsetDeg()
        val dx = x - centerX
        val dy = y - centerY
        val dist = hypot(dx, dy)
        if (dist < innerRadius || dist > outerRadius + 24f * density) {
            return -1
        }
        var angleDeg = Math.toDegrees(atan2(dy.toDouble(), dx.toDouble())).toFloat()
        angleDeg -= startOffset
        while (angleDeg < 0f) angleDeg += 360f
        while (angleDeg >= 360f) angleDeg -= 360f
        val idx = (angleDeg / sweep).toInt()
        return idx.coerceIn(0, sliceCount - 1)
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        if (visibility != VISIBLE) return false

        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN,
            MotionEvent.ACTION_MOVE -> {
                val hit = hitTestSlice(event.x, event.y)
                if (hit != activeSlice) {
                    activeSlice = hit
                    invalidate()
                }
                return true
            }
            MotionEvent.ACTION_UP -> {
                val hit = hitTestSlice(event.x, event.y)
                if (hit in currentSlices.indices) {
                    val tag = currentMenuTag
                    val label = currentSlices[hit]
                    val cx = centerX
                    val cy = centerY
                    dismiss()
                    onSliceSelected?.invoke(tag, hit, label, cx, cy)
                } else {
                    dismiss()
                }
                return true
            }
            MotionEvent.ACTION_CANCEL -> {
                dismiss()
                return true
            }
        }
        return true
    }
}
