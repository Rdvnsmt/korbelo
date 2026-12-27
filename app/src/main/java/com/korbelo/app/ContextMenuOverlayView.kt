package com.korbelo.app

import android.content.Context
import android.graphics.Color
import android.graphics.Rect
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.util.AttributeSet
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.core.content.ContextCompat

class ContextMenuOverlayView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null
) : FrameLayout(context, attrs) {

    data class MenuItemSpec(
        val id: String,
        val label: String,
        val isDivider: Boolean = false,
        val isDanger: Boolean = false,
        val isAccent: Boolean = false,
        val children: List<MenuItemSpec> = emptyList()
    )

    var onItemSelected: ((String) -> Unit)? = null
    var obstacleViewsProvider: (() -> List<View>)? = null

    private val density = resources.displayMetrics.density
    private val cardWidthPx = (224f * density).toInt()
    private val subCardWidthPx = (218f * density).toInt()
    private val marginPx = (10f * density).toInt()
    private val subGapPx = (4f * density).toInt()
    private val rowHeightPx = (42f * density).toInt()

    private val cardView: LinearLayout
    private val headerView: TextView
    private val itemsContainer: LinearLayout

    private val subCardView: LinearLayout
    private val subHeaderView: TextView
    private val subItemsContainer: LinearLayout

    private var activeParentRow: View? = null
    private var mainCardX = 0f
    private var mainCardY = 0f

    private var currentTokens: ThemeTokens = StudioTheme.resolve(AppPreferences.THEME_KORBELO_DARK, AppPreferences.ACCENT_AUTO)
    private val cardBgs = mutableListOf<GradientDrawable>()
    private val cardHeaders = mutableListOf<TextView>()
    private val cardDividers = mutableListOf<View>()

    init {
        isClickable = true
        isFocusable = true
        setBackgroundColor(Color.TRANSPARENT)

        setOnClickListener { dismiss() }

        val mainParts = buildCard(cardWidthPx)
        cardView = mainParts.first
        headerView = mainParts.second
        itemsContainer = mainParts.third
        addView(cardView)

        val subParts = buildCard(subCardWidthPx)
        subCardView = subParts.first
        subHeaderView = subParts.second
        subItemsContainer = subParts.third
        subCardView.visibility = View.GONE
        addView(subCardView)
    }

    fun applyTheme(tokens: ThemeTokens) {
        currentTokens = tokens
        val strokePx = (1f * density).toInt().coerceAtLeast(1)
        for (bg in cardBgs) {
            bg.cornerRadius = 6f * density
            bg.setColor(tokens.panel)
            bg.setStroke(strokePx, tokens.border)
        }
        for (h in cardHeaders) {
            h.setTextColor(tokens.textMuted)
            (h.background as? GradientDrawable)?.setColor(tokens.panel)
        }
        for (d in cardDividers) {
            d.setBackgroundColor(tokens.border)
        }
    }

    private fun buildCard(widthPx: Int): Triple<LinearLayout, TextView, LinearLayout> {
        val bg = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = 6f * density
            setColor(currentTokens.panel)
            setStroke((1f * density).toInt().coerceAtLeast(1), currentTokens.border)
        }
        cardBgs.add(bg)
        val card = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            isClickable = true
            elevation = 0f
            background = bg
            layoutParams = LayoutParams(widthPx, ViewGroup.LayoutParams.WRAP_CONTENT)
        }

        val header = TextView(context).apply {
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f)
            letterSpacing = 0.01f
            isAllCaps = false
            typeface = Typeface.create("sans-serif-medium", Typeface.NORMAL)
            setTextColor(currentTokens.textMuted)
            setPadding((14f * density).toInt(), (10f * density).toInt(), (14f * density).toInt(), (8f * density).toInt())
            background = GradientDrawable().apply {
                shape = GradientDrawable.RECTANGLE
                cornerRadii = floatArrayOf(
                    6f * density, 6f * density,
                    6f * density, 6f * density,
                    0f, 0f, 0f, 0f
                )
                setColor(currentTokens.panel)
            }
        }
        cardHeaders.add(header)
        card.addView(header)

        val div = View(context).apply {
            setBackgroundColor(currentTokens.border)
            layoutParams = LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, (1f * density).toInt())
        }
        cardDividers.add(div)
        card.addView(div)

        val scroll = ScrollView(context).apply {
            isVerticalScrollBarEnabled = false
            layoutParams = LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            )
        }
        val container = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(0, (3f * density).toInt(), 0, (3f * density).toInt())
        }
        scroll.addView(container)
        card.addView(scroll)

        return Triple(card, header, container)
    }

    fun showAt(x: Float, y: Float, title: String, items: List<MenuItemSpec>) {
        activeParentRow = null
        subCardView.visibility = View.GONE
        headerView.text = title
        populateItems(itemsContainer, items, isSubMenu = false)

        visibility = View.VISIBLE
        cardView.post {
            val w = width.coerceAtLeast(cardWidthPx + marginPx * 2)
            val h = height.coerceAtLeast((280f * density).toInt())
            val maxCardH = (h - marginPx * 2).coerceAtLeast((160f * density).toInt())
            cardView.measure(
                MeasureSpec.makeMeasureSpec(cardWidthPx, MeasureSpec.EXACTLY),
                MeasureSpec.makeMeasureSpec(maxCardH, MeasureSpec.AT_MOST)
            )
            val cw = cardView.measuredWidth
            val ch = cardView.measuredHeight.coerceAtMost(maxCardH)
            val lp = cardView.layoutParams as LayoutParams
            lp.height = if (cardView.measuredHeight > maxCardH) maxCardH else ViewGroup.LayoutParams.WRAP_CONTENT
            cardView.layoutParams = lp

            val clampedX = x.toInt().coerceIn(marginPx, (w - cw - marginPx).coerceAtLeast(marginPx))
            val clampedY = y.toInt().coerceIn(marginPx, (h - ch - marginPx).coerceAtLeast(marginPx))
            mainCardX = clampedX.toFloat()
            mainCardY = clampedY.toFloat()
            cardView.translationX = mainCardX
            cardView.translationY = mainCardY
        }
        mainCardX = x.coerceAtLeast(marginPx.toFloat())
        mainCardY = y.coerceAtLeast(marginPx.toFloat())
        cardView.translationX = mainCardX
        cardView.translationY = mainCardY
    }

    private fun populateItems(container: LinearLayout, items: List<MenuItemSpec>, isSubMenu: Boolean) {
        container.removeAllViews()
        val textPrimary = currentTokens.text
        val textAccent = currentTokens.accentText
        val textDanger = currentTokens.danger
        val dividerColor = currentTokens.border
        val activeRowBg = currentTokens.surfaceHover
        val padH = (14f * density).toInt()

        for (item in items) {
            if (item.isDivider) {
                container.addView(View(context).apply {
                    setBackgroundColor(dividerColor)
                    layoutParams = LinearLayout.LayoutParams(
                        ViewGroup.LayoutParams.MATCH_PARENT,
                        (1f * density).toInt()
                    ).apply {
                        topMargin = (2f * density).toInt()
                        bottomMargin = (2f * density).toInt()
                    }
                })
                continue
            }

            val row = LinearLayout(context).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                setPadding(padH, 0, if (item.children.isNotEmpty()) (8f * density).toInt() else padH, 0)
                background = StudioTheme.createRowDrawable(currentTokens, density, false)
                layoutParams = LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, rowHeightPx)
            }

            val label = TextView(context).apply {
                text = item.label
                gravity = Gravity.CENTER_VERTICAL or Gravity.START
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f)
                typeface = Typeface.create("sans-serif", Typeface.NORMAL)
                setTextColor(
                    when {
                        item.isDanger -> textDanger
                        item.isAccent -> textAccent
                        else -> textPrimary
                    }
                )
                maxLines = 1
                layoutParams = LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f)
            }
            row.addView(label)

            if (item.children.isNotEmpty() && !isSubMenu) {
                val chevron = ImageView(context).apply {
                    setImageResource(R.drawable.ic_lucide_chevron_right)
                    imageTintList = android.content.res.ColorStateList.valueOf(currentTokens.textMuted)
                    layoutParams = LinearLayout.LayoutParams((16f * density).toInt(), (16f * density).toInt())
                }
                row.addView(chevron)

                row.setOnClickListener {
                    activeParentRow?.background = StudioTheme.createRowDrawable(currentTokens, density, false)
                    row.setBackgroundColor(activeRowBg)
                    activeParentRow = row
                    showSubMenu(item.label, item.children, row)
                }
            } else {
                row.setOnClickListener {
                    dismiss()
                    onItemSelected?.invoke(item.id)
                }
            }

            container.addView(row)
        }
    }

    private fun showSubMenu(title: String, children: List<MenuItemSpec>, anchorRow: View) {
        subHeaderView.text = title
        populateItems(subItemsContainer, children, isSubMenu = true)
        subCardView.visibility = View.VISIBLE

        subCardView.post {
            val w = width.coerceAtLeast(cardWidthPx + subCardWidthPx + marginPx * 2)
            val h = height.coerceAtLeast((280f * density).toInt())
            val maxSubH = (h - marginPx * 2).coerceAtLeast((140f * density).toInt())

            subCardView.measure(
                MeasureSpec.makeMeasureSpec(subCardWidthPx, MeasureSpec.EXACTLY),
                MeasureSpec.makeMeasureSpec(maxSubH, MeasureSpec.AT_MOST)
            )
            val sw = subCardView.measuredWidth
            val sh = subCardView.measuredHeight.coerceAtMost(maxSubH)
            val lp = subCardView.layoutParams as LayoutParams
            lp.height = if (subCardView.measuredHeight > maxSubH) maxSubH else ViewGroup.LayoutParams.WRAP_CONTENT
            subCardView.layoutParams = lp

            // Align vertically with tapped parent row
            val anchorLoc = IntArray(2)
            val rootLoc = IntArray(2)
            anchorRow.getLocationInWindow(anchorLoc)
            getLocationInWindow(rootLoc)
            val rowTopInOverlay = (anchorLoc[1] - rootLoc[1]).toFloat()
            val targetY = rowTopInOverlay.toInt().coerceIn(marginPx, (h - sh - marginPx).coerceAtLeast(marginPx))

            // Collect visible obstacle panel rects in overlay coordinates (4dp cushion)
            val cushion = (4f * density).toInt()
            val obstacleRects = obstacleViewsProvider?.invoke().orEmpty()
                .filter { it.visibility == View.VISIBLE && it.width > 0 && it.height > 0 }
                .map { v ->
                    val loc = IntArray(2)
                    v.getLocationInWindow(loc)
                    val ox = loc[0] - rootLoc[0]
                    val oy = loc[1] - rootLoc[1]
                    Rect(ox - cushion, oy - cushion, ox + v.width + cushion, oy + v.height + cushion)
                }

            val rightX = mainCardX + cardWidthPx + subGapPx
            val leftX = mainCardX - subGapPx - sw
            val rightRect = Rect(rightX.toInt(), targetY, (rightX + sw).toInt(), targetY + sh)
            val leftRect = Rect(leftX.toInt(), targetY, (leftX + sw).toInt(), targetY + sh)

            val rightFits = rightX + sw <= w - marginPx
            val rightClear = rightFits && obstacleRects.none { Rect.intersects(rightRect, it) }
            val leftFits = leftX >= marginPx
            val leftClear = leftFits && obstacleRects.none { Rect.intersects(leftRect, it) }

            val targetX = when {
                rightClear -> rightX
                leftClear -> leftX
                leftFits -> leftX
                !rightFits -> leftX.coerceAtLeast(marginPx.toFloat())
                else -> rightX.coerceAtMost((w - sw - marginPx).toFloat())
            }

            subCardView.translationX = targetX
            subCardView.translationY = targetY.toFloat()
        }
    }

    fun dismiss() {
        activeParentRow = null
        subCardView.visibility = View.GONE
        visibility = View.GONE
    }
}
