package com.korbelo.app

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.Typeface
import android.util.AttributeSet
import android.view.View

class SelectionBoxOverlayView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null
) : View(context, attrs) {

    private val density = resources.displayMetrics.density
    private val rect = RectF()
    private var active = false

    private var cutLineActive = false
    private var cutX0 = 0f
    private var cutY0 = 0f
    private var cutX1 = 0f
    private var cutY1 = 0f
    private var cutSnapStart = false
    private var cutSnapEnd = false
    private var cutAxisLocked = false
    private var cutLockedColor = 0
    private var cutAngleLabel: String? = null
    private val badgeRect = RectF()

    private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0x226366F1
        style = Paint.Style.FILL
    }

    private val strokePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFF6366F1.toInt()
        style = Paint.Style.STROKE
        strokeWidth = 1f * density
    }

    private val cutLinePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFF6366F1.toInt()
        style = Paint.Style.STROKE
        strokeWidth = 1.5f * density
        strokeCap = Paint.Cap.ROUND
    }

    private val cutPointPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFFA5B4FC.toInt()
        style = Paint.Style.FILL
    }

    private var snapRingPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFF34D399.toInt()
        style = Paint.Style.STROKE
        strokeWidth = 2f * density
    }

    private val cutLineLockedPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFF6366F1.toInt()
        style = Paint.Style.STROKE
        strokeWidth = 2.2f * density
        strokeCap = Paint.Cap.ROUND
    }

    private val badgeBgPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFF1D2027.toInt()
        style = Paint.Style.FILL
    }

    private val badgeBorderPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFF6366F1.toInt()
        style = Paint.Style.STROKE
        strokeWidth = 1.25f * density
    }

    private val badgeTextPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFFE6E8EE.toInt()
        textSize = 12f * density
        typeface = Typeface.create(Typeface.MONOSPACE, Typeface.BOLD)
    }

    fun applyTheme(tokens: ThemeTokens) {
        fillPaint.color = tokens.accentSoft
        strokePaint.color = tokens.accent
        cutLinePaint.color = tokens.accent
        cutPointPaint.color = tokens.accentText
        badgeBgPaint.color = tokens.panel
        badgeBorderPaint.color = tokens.accent
        badgeTextPaint.color = tokens.text
        invalidate()
    }

    private val cutSnapDotPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFF34D399.toInt()
        style = Paint.Style.FILL
    }

    init {
        isClickable = false
        isFocusable = false
    }

    fun setBox(x0: Float, y0: Float, x1: Float, y1: Float) {
        rect.set(
            minOf(x0, x1),
            minOf(y0, y1),
            maxOf(x0, x1),
            maxOf(y0, y1)
        )
        active = true
        invalidate()
    }

    fun clearBox() {
        if (active) {
            active = false
            invalidate()
        }
    }

    fun setCutLine(
        x0: Float,
        y0: Float,
        x1: Float,
        y1: Float,
        snapStart: Boolean = false,
        snapEnd: Boolean = false,
        axisLocked: Boolean = false,
        lockedColor: Int = 0,
        angleLabel: String? = null
    ) {
        cutX0 = x0
        cutY0 = y0
        cutX1 = x1
        cutY1 = y1
        cutSnapStart = snapStart
        cutSnapEnd = snapEnd
        cutAxisLocked = axisLocked
        cutLockedColor = lockedColor
        cutAngleLabel = angleLabel
        cutLineActive = true
        invalidate()
    }

    fun clearCutLine() {
        if (cutLineActive) {
            cutLineActive = false
            cutAxisLocked = false
            cutAngleLabel = null
            invalidate()
        }
    }

    override fun onDraw(canvas: Canvas) {
        if (active) {
            canvas.drawRect(rect, fillPaint)
            canvas.drawRect(rect, strokePaint)
        }
        if (cutLineActive) {
            val r = 4f * density
            val snapR = 10f * density
            val snapDotR = 5f * density
            val linePaint = if (cutAxisLocked && cutLockedColor != 0) {
                cutLineLockedPaint.color = cutLockedColor
                cutLineLockedPaint
            } else {
                cutLinePaint
            }
            canvas.drawLine(cutX0, cutY0, cutX1, cutY1, linePaint)
            if (cutSnapStart) {
                canvas.drawCircle(cutX0, cutY0, snapR, snapRingPaint)
                canvas.drawCircle(cutX0, cutY0, snapDotR, cutSnapDotPaint)
            } else {
                canvas.drawCircle(cutX0, cutY0, r, cutPointPaint)
            }
            if (cutSnapEnd) {
                canvas.drawCircle(cutX1, cutY1, snapR, snapRingPaint)
                canvas.drawCircle(cutX1, cutY1, snapDotR, cutSnapDotPaint)
            } else {
                val endPaint = if (cutAxisLocked && cutLockedColor != 0) {
                    cutPointPaint.apply { color = cutLockedColor }
                } else {
                    cutPointPaint
                }
                canvas.drawCircle(cutX1, cutY1, r, endPaint)
            }
            val label = cutAngleLabel
            if (cutAxisLocked && !label.isNullOrEmpty()) {
                val padH = 7f * density
                val padV = 4f * density
                val tw = badgeTextPaint.measureText(label)
                val fm = badgeTextPaint.fontMetrics
                val th = fm.descent - fm.ascent
                val bw = tw + padH * 2f
                val bh = th + padV * 2f
                val margin = 8f * density
                val bx = (cutX1 + 16f * density).coerceIn(margin, (width - bw - margin).coerceAtLeast(margin))
                val by = (cutY1 - bh - 14f * density).coerceIn(margin, (height - bh - margin).coerceAtLeast(margin))
                badgeRect.set(bx, by, bx + bw, by + bh)
                val cr = 5f * density
                canvas.drawRoundRect(badgeRect, cr, cr, badgeBgPaint)
                badgeBorderPaint.color = if (cutLockedColor != 0) cutLockedColor else badgeBorderPaint.color
                canvas.drawRoundRect(badgeRect, cr, cr, badgeBorderPaint)
                badgeTextPaint.color = if (cutLockedColor != 0) cutLockedColor else badgeTextPaint.color
                canvas.drawText(label, bx + padH, by + padV - fm.ascent, badgeTextPaint)
            }
        }
    }
}
