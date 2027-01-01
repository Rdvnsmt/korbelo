package com.korbelo.app

import android.content.Context
import android.content.res.ColorStateList
import android.content.res.Configuration
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.text.Editable
import android.text.TextUtils
import android.text.TextWatcher
import android.util.TypedValue
import android.view.Gravity
import android.view.KeyEvent
import android.view.View
import android.view.ViewGroup
import android.view.WindowManager
import android.widget.Button
import android.widget.CheckBox
import android.widget.EditText
import android.widget.GridLayout
import android.widget.ImageButton
import android.widget.ImageView
import android.widget.LinearLayout
import androidx.core.widget.ImageViewCompat
import androidx.core.widget.TextViewCompat
import android.widget.PopupMenu
import android.widget.RadioButton
import android.widget.RadioGroup
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.TextView
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AlertDialog
import androidx.appcompat.app.AppCompatActivity
import androidx.appcompat.widget.AppCompatButton
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import com.google.android.material.switchmaterial.SwitchMaterial
import org.json.JSONArray
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.io.File
import java.util.Locale

class MainActivity : AppCompatActivity() {

    companion object {
        private const val AUTOSAVE_FILE = "autosave.myb"
        private const val DEFAULT_EXTRUDE_DIST = 0.4f
        private const val DEFAULT_INSET_AMOUNT = 0.2f
        private const val DEFAULT_BEVEL_WIDTH = 0.08f

        // 16 curated low-poly game palette colors (ARGB ints for Android UI)
        private val PALETTE_COLORS = intArrayOf(
            Color.parseColor("#5DA130"), // Çimen Yeşili
            Color.parseColor("#2E5E2E"), // Orman
            Color.parseColor("#8A8F98"), // Taş
            Color.parseColor("#505866"), // Kayrak
            Color.parseColor("#DEC488"), // Kum
            Color.parseColor("#8B5A2B"), // Ahşap
            Color.parseColor("#C96A4A"), // Terracotta
            Color.parseColor("#9C3F38"), // Tuğla
            Color.parseColor("#C0394B"), // Kızıl
            Color.parseColor("#2A6F97"), // Okyanus Mavisi
            Color.parseColor("#61A5D6"), // Gökyüzü
            Color.parseColor("#E8EEF5"), // Kar
            Color.parseColor("#E5B339"), // Altın
            Color.parseColor("#6E7785"), // Demir
            Color.parseColor("#7A5FA8"), // Mor
            Color.parseColor("#262A33")  // Koyu Kömür
        )
    }

    private lateinit var viewport: ViewportGLSurfaceView
    private lateinit var selectionBoxOverlay: SelectionBoxOverlayView
    private lateinit var contextMenu: ContextMenuOverlayView
    private lateinit var pieMenu: PieMenuOverlayView
    private lateinit var prefs: AppPreferences
    private lateinit var rightDrawer: View
    private lateinit var leftToolbarScroll: View
    private lateinit var btnToggleTools: Button
    private lateinit var btnTogglePanel: Button
    private lateinit var btnFocusMode: ImageButton
    private lateinit var btnExitFocus: ImageButton
    private lateinit var topHeaderBar: View
    private val isPhone: Boolean get() = resources.configuration.smallestScreenWidthDp < 600
    private var focusModeActive = false
    private var savedLeftVisible = true
    private var savedRightVisible = true
    private var savedTransformVisible = false
    private var savedCameraBarVisible = true
    private var savedGizmoVisible = true
    private var savedTransformToolsVisible = true
    private var savedPerfHudVisible = false
    private lateinit var modalHudBar: View
    private lateinit var gizmoHudBar: View
    private lateinit var tvGizmoHud: TextView
    private lateinit var modalActionBar: View
    private lateinit var btnModalDefault: Button
    private lateinit var modalLoopCutBar: View
    private lateinit var scrubModalLoopSpread: ScrubNumberView
    private lateinit var scrubModalLoopSegs: ScrubNumberView
    private var modalLoopCutBarActive = false
    private lateinit var modalInsetBar: View
    private lateinit var btnModalInsetIndividual: Button
    private lateinit var scrubModalInsetThickness: ScrubNumberView
    private lateinit var scrubModalInsetDepth: ScrubNumberView
    private var modalInsetBarActive = false
    private var modalInsetIndividual = false
    private var suppressModalInsetCallback = false
    private lateinit var editSubModeGroup: View
    private lateinit var leftEditToolsGroup: View
    private lateinit var leftObjectToolsGroup: View
    private lateinit var leftSculptToolsGroup: View
    private lateinit var leftSelectDivider: View
    private lateinit var leftSelectToolsGroup: View
    private lateinit var sculptBrushButtons: Map<Int, Button>
    private lateinit var btnSculptInvert: Button
    private lateinit var btnSculptSymX: Button
    private lateinit var scrubSculptRadius: ScrubNumberView
    private lateinit var scrubSculptStrength: ScrubNumberView
    private lateinit var btnSculptSubdiv: Button
    private var sculptBrush = EngineBridge.SCULPT_DRAW
    private var sculptRadius = 0.30f
    private var sculptStrength = 0.50f
    private var sculptInvert = false
    private var sculptSymX = true
    private lateinit var cameraQuickBar: View
    private lateinit var adjustLastOpPanel: View
    private lateinit var lastOpBody: View
    private lateinit var tvLastOpTitle: TextView
    private lateinit var lastOpSegmentedRow: View
    private lateinit var btnLastOpSegA: Button
    private lateinit var btnLastOpSegB: Button
    private lateinit var scrubLastOpParam1: ScrubNumberView
    private lateinit var scrubLastOpParam2: ScrubNumberView
    private lateinit var scrubLastOpParam3: ScrubNumberView
    private lateinit var btnLastOpToggle: Button
    private lateinit var tvModalStatus: TextView
    private lateinit var btnModalConfirm: Button
    private lateinit var btnKnifeSnap: Button
    private lateinit var btnKnifeAngleSnap: Button
    private var knifeVertexSnap = true
    private var knifeAngleSnap = false
    private var knifeShiftHeld = false
    private var ctrlKeyHeld = false
    private var snapToggleOn = false
    private var precisionToggleOn = false
    private lateinit var btnModSnap: Button
    private lateinit var btnModPrecision: Button
    private lateinit var btnToggleTransform: Button
    private lateinit var transformFloatingPanel: View
    private lateinit var transformToolsFloatingBar: View
    private lateinit var tvTransformPanelTitle: TextView
    private lateinit var btnTransformClose: Button
    private lateinit var btnTransformReset: Button
    private var transformPanelExpanded = false
    private var suppressTransformScrub = false
    private var transformUndoPushed = false
    private lateinit var scrubLocX: ScrubNumberView
    private lateinit var scrubLocY: ScrubNumberView
    private lateinit var scrubLocZ: ScrubNumberView
    private lateinit var scrubRotX: ScrubNumberView
    private lateinit var scrubRotY: ScrubNumberView
    private lateinit var scrubRotZ: ScrubNumberView
    private lateinit var scrubScaleX: ScrubNumberView
    private lateinit var scrubScaleY: ScrubNumberView
    private lateinit var scrubScaleZ: ScrubNumberView
    private var knifeStrokeActive = false
    private var knifeProjAxes: FloatArray? = null
    private var knifeLastRawX0 = 0f
    private var knifeLastRawY0 = 0f
    private var knifeLastRawX1 = 0f
    private var knifeLastRawY1 = 0f
    private var knifeLastHoldLock = false
    private lateinit var btnOpExtrude: Button
    private lateinit var btnOpInset: Button
    private lateinit var btnOpBevel: Button
    private lateinit var btnOpConnectCut: Button
    private lateinit var btnOpLoopCut: Button
    private lateinit var tvStats: TextView
    private lateinit var outlinerContainer: LinearLayout
    private lateinit var paletteGrid: GridLayout
    private lateinit var viewCustomColorPreview: View
    private lateinit var btnPickCustomColor: Button
    private val userPaletteColors = PALETTE_COLORS.copyOf()

    private lateinit var modeButtons: Map<Int, Button>
    private lateinit var btnModeEdit: Button
    private lateinit var toolButtons: Map<Int, Button>
    private lateinit var btnTouchEdit: Button
    private lateinit var btnXRay: Button
    private lateinit var btnWireframeTop: Button
    private lateinit var btnOrtho: Button
    private lateinit var btnMultiSelect: Button
    private lateinit var btnBrushSelect: Button
    private var brushSelectEnabled = false
    private var modalActive = false
    private var activeModalOpKind = EngineBridge.MODAL_NONE
    private var knifeCutActive = false
    private var xrayEnabled = false
    private var wireframeEnabled = false
    private var orthoEnabled = false
    private var lastEditSubMode = EngineBridge.MODE_FACE
    private lateinit var switchMirrorX: SwitchMaterial
    private lateinit var switchSmooth: SwitchMaterial
    private lateinit var switchSubsurf: SwitchMaterial
    private lateinit var subsurfControlsGroup: View
    private lateinit var btnSubsurfCatmull: Button
    private lateinit var btnSubsurfSimple: Button
    private lateinit var scrubSubsurfLevels: ScrubNumberView
    private lateinit var scrubEdgeCrease: ScrubNumberView
    private lateinit var btnApplySubsurf: Button
    private lateinit var switchArray: SwitchMaterial
    private lateinit var arrayControlsGroup: View
    private lateinit var scrubArrayCount: ScrubNumberView
    private lateinit var scrubArrayOffsetX: ScrubNumberView
    private lateinit var scrubArrayOffsetY: ScrubNumberView
    private lateinit var scrubArrayOffsetZ: ScrubNumberView
    private lateinit var btnApplyArray: Button
    private lateinit var orientationGizmo: OrientationGizmoView
    private lateinit var tvPerfHud: TextView
    private lateinit var btnShading: Button
    private lateinit var scrubAutoSmoothAngle: ScrubNumberView
    private lateinit var switchSolidify: SwitchMaterial
    private lateinit var solidifyControlsGroup: View
    private lateinit var scrubSolidifyThickness: ScrubNumberView
    private lateinit var btnApplySolidify: Button
    private lateinit var btnModPivot: Button
    private lateinit var btnTransformApply: Button
    private lateinit var btnTransformOrigin: Button

    private var activeSubsurfEnabled = false
    private var activeSubsurfLevels = 1
    private var activeSubsurfSimple = false
    private var activeAutoSmoothAngle = 35f
    private var activeSolidifyEnabled = false
    private var activeSolidifyThickness = 0.08f
    private var activeArrayEnabled = false
    private var activeArrayCount = 3
    private var activeArrayOffsetX = 1.5f
    private var activeArrayOffsetY = 0f
    private var activeArrayOffsetZ = 0f
    private var currentShadingMode = EngineBridge.SHADING_CLAY
    private var pendingRefImageAxis = 0
    private var pendingRefImageOpacity = 0.45f
    private var pendingRefImageScale = 3.5f
    private var pivotIndividual = false
    private lateinit var currentThemeTokens: ThemeTokens

    private val swatchViews = mutableListOf<View>()

    private var engineInitialized = false
    private var suppressSwitchCallbacks = false
    private var currentLastOpKind = EngineBridge.LAST_OP_NONE
    private var currentLastOpF1 = 0f
    private var currentLastOpF2 = 0f
    private var currentLastOpI1 = 1
    private var currentLastOpI2 = 0
    private var currentMode = EngineBridge.MODE_OBJECT
    private var currentTool = EngineBridge.TOOL_SELECT
    private data class ExportSceneObject(
        val id: Int,
        val name: String,
        val visible: Boolean,
        val active: Boolean
    )

    private var activeObjectId = -1
    private var cachedSceneObjects: List<ExportSceneObject> = emptyList()
    private var pendingGlbUseAtlas = true
    private var pendingExportObjectIds: IntArray? = null
    private var pendingExportScale: Float = 1.0f
    private var pendingExportApplyMirror: Boolean = true
    private var lastExportFormat: Int = 0
    private var lastExportScope: Int = 1
    private var pendingImportReplaceScene = false
    private var selectedColorIndex = 0
    private var selectedColorRgba = argbToRgbaInt(PALETTE_COLORS[0])

    // SAF launchers
    private val exportGlbLauncher = registerForActivityResult(
        ActivityResultContracts.CreateDocument("model/gltf-binary")
    ) { uri -> if (uri != null) exportGlbToUri(uri) }

    private val exportObjLauncher = registerForActivityResult(
        ActivityResultContracts.CreateDocument("text/plain")
    ) { uri -> if (uri != null) exportObjToUri(uri) }

    private val saveProjectLauncher = registerForActivityResult(
        ActivityResultContracts.CreateDocument("application/octet-stream")
    ) { uri -> if (uri != null) saveProjectToUri(uri) }

    private val openProjectLauncher = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri -> if (uri != null) loadProjectFromUri(uri) }

    private val importModelLauncher = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri -> if (uri != null) importModelFromUri(uri, pendingImportReplaceScene) }

    private val pickRefImageLauncher = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri -> if (uri != null) loadReferenceImageFromUri(uri) }

    override fun attachBaseContext(newBase: Context) {
        val lang = AppPreferences(newBase).language
        val locale = Locale(lang)
        Locale.setDefault(locale)
        val config = Configuration(newBase.resources.configuration)
        config.setLocale(locale)
        super.attachBaseContext(newBase.createConfigurationContext(config))
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        requestedOrientation = android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
        enableImmersiveFullscreen()
        setContentView(R.layout.activity_main)

        if (!engineInitialized) {
            EngineBridge.nativeInit()
            engineInitialized = true
        }

        prefs = AppPreferences(this)
        currentThemeTokens = StudioTheme.resolve(prefs.themeId, prefs.accentId)
        bindViews()
        setupPaletteGrid()
        setupTopBar()
        setupLeftToolbar()
        setupRightDrawer()
        setupAdjustLastOpPanel()
        setupViewportAndPie()

        applyPreferencesToEngine()
        applyCurrentTheme()
        if (isPhone) {
            applyPhoneResponsiveLayout()
        }
        updateModeChipUI(currentMode)
        updateToolButtonUI(currentTool)
        updateOrthoButtonUI(false)
        updateActiveEditToolUI(null, false)
        updateSwatchSelectionUI()
        syncBoxSelectAllowed()

        // Restore autosave if present
        val autosave = File(filesDir, AUTOSAVE_FILE)
        if (autosave.exists() && autosave.length() > 0L) {
            viewport.postEngineAction({
                try {
                    val data = autosave.readBytes()
                    if (data.isNotEmpty()) {
                        EngineBridge.nativeLoadProject(data)
                    }
                } catch (_: Throwable) {
                    // Ignore corrupt autosave
                }
            }, refreshUi = true)
        } else {
            viewport.postEngineAction({
                EngineBridge.nativeSetPaintColor(selectedColorRgba)
            }, refreshUi = true)
        }
    }

    override fun onResume() {
        super.onResume()
        enableImmersiveFullscreen()
        viewport.onResume()
        refreshStateFromEngine()
    }

    override fun onPause() {
        // Autosave synchronously on GL thread before pausing if enabled in preferences
        if (prefs.autoSave) {
            saveAutosave()
        }
        viewport.onPause()
        super.onPause()
    }

    override fun onDestroy() {
        if (engineInitialized) {
            engineInitialized = false
            EngineBridge.nativeDestroy()
        }
        super.onDestroy()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) enableImmersiveFullscreen()
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent?): Boolean {
        return when (keyCode) {
            KeyEvent.KEYCODE_STYLUS_BUTTON_PRIMARY,
            KeyEvent.KEYCODE_F11 -> {
                if (pieMenu.visibility == View.VISIBLE || contextMenu.visibility == View.VISIBLE) {
                    pieMenu.dismiss()
                    contextMenu.dismiss()
                } else {
                    val px = if (viewport.lastStylusX >= 0f) viewport.lastStylusX else viewport.width / 2f
                    val py = if (viewport.lastStylusY >= 0f) viewport.lastStylusY else viewport.height / 2f
                    showStylusMenu(px, py)
                }
                true
            }
            KeyEvent.KEYCODE_F12 -> {
                performUndoWithFeedback()
                true
            }
            KeyEvent.KEYCODE_ESCAPE -> {
                when {
                    contextMenu.visibility == View.VISIBLE -> contextMenu.dismiss()
                    pieMenu.visibility == View.VISIBLE -> pieMenu.dismiss()
                    knifeCutActive -> exitKnifeCutMode()
                    else -> resetOrDefaultModalOp()
                }
                true
            }
            KeyEvent.KEYCODE_SHIFT_LEFT,
            KeyEvent.KEYCODE_SHIFT_RIGHT -> {
                if (!knifeShiftHeld) {
                    knifeShiftHeld = true
                    syncModifiersToEngine()
                    if (knifeStrokeActive) {
                        updateKnifeOverlayPreview(knifeLastRawX0, knifeLastRawY0, knifeLastRawX1, knifeLastRawY1, knifeLastHoldLock)
                    }
                }
                super.onKeyDown(keyCode, event)
            }
            KeyEvent.KEYCODE_CTRL_LEFT,
            KeyEvent.KEYCODE_CTRL_RIGHT -> {
                if (!ctrlKeyHeld) {
                    ctrlKeyHeld = true
                    syncModifiersToEngine()
                    if (knifeStrokeActive) {
                        updateKnifeOverlayPreview(knifeLastRawX0, knifeLastRawY0, knifeLastRawX1, knifeLastRawY1, knifeLastHoldLock)
                    }
                }
                super.onKeyDown(keyCode, event)
            }
            KeyEvent.KEYCODE_N -> {
                setTransformPanelExpanded(!transformPanelExpanded)
                true
            }
            else -> super.onKeyDown(keyCode, event)
        }
    }

    override fun onKeyUp(keyCode: Int, event: KeyEvent?): Boolean {
        if (keyCode == KeyEvent.KEYCODE_SHIFT_LEFT || keyCode == KeyEvent.KEYCODE_SHIFT_RIGHT) {
            if (knifeShiftHeld) {
                knifeShiftHeld = false
                syncModifiersToEngine()
                if (knifeStrokeActive) {
                    updateKnifeOverlayPreview(knifeLastRawX0, knifeLastRawY0, knifeLastRawX1, knifeLastRawY1, knifeLastHoldLock)
                }
            }
        } else if (keyCode == KeyEvent.KEYCODE_CTRL_LEFT || keyCode == KeyEvent.KEYCODE_CTRL_RIGHT) {
            if (ctrlKeyHeld) {
                ctrlKeyHeld = false
                syncModifiersToEngine()
                if (knifeStrokeActive) {
                    updateKnifeOverlayPreview(knifeLastRawX0, knifeLastRawY0, knifeLastRawX1, knifeLastRawY1, knifeLastHoldLock)
                }
            }
        }
        return super.onKeyUp(keyCode, event)
    }

    private fun performUndoWithFeedback() {
        viewport.queueEvent {
            val undone = EngineBridge.nativeUndo()
            val info = EngineBridge.nativeGetModalInfo()
            viewport.requestRender()
            runOnUiThread {
                updateModalHud(info)
                if (undone) {
                    syncLastOpPanel()
                    refreshStateFromEngine()
                    Toast.makeText(this, R.string.msg_undo, Toast.LENGTH_SHORT).show()
                }
            }
        }
    }

    private fun performRedoWithFeedback() {
        viewport.queueEvent {
            val redone = EngineBridge.nativeRedo()
            val info = EngineBridge.nativeGetModalInfo()
            viewport.requestRender()
            runOnUiThread {
                updateModalHud(info)
                if (redone) {
                    syncLastOpPanel()
                    refreshStateFromEngine()
                    Toast.makeText(this, R.string.msg_redo, Toast.LENGTH_SHORT).show()
                }
            }
        }
    }

    private fun enableImmersiveFullscreen() {
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        WindowCompat.setDecorFitsSystemWindows(window, false)
        val controller = WindowInsetsControllerCompat(window, window.decorView)
        controller.hide(WindowInsetsCompat.Type.systemBars())
        controller.systemBarsBehavior =
            WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
    }

    private fun bindViews() {
        viewport = findViewById(R.id.viewport)
        selectionBoxOverlay = findViewById(R.id.selectionBoxOverlay)
        contextMenu = findViewById(R.id.contextMenuOverlay)
        pieMenu = findViewById(R.id.pieMenuOverlay)
        rightDrawer = findViewById(R.id.rightDrawer)
        leftToolbarScroll = findViewById(R.id.leftToolbarScroll)
        btnToggleTools = findViewById(R.id.btnToggleTools)
        btnTogglePanel = findViewById(R.id.btnTogglePanel)
        btnFocusMode = findViewById(R.id.btnFocusMode)
        btnExitFocus = findViewById(R.id.btnExitFocus)
        topHeaderBar = findViewById(R.id.topHeaderBar)
        modalHudBar = findViewById(R.id.modalHudBar)
        gizmoHudBar = findViewById(R.id.gizmoHudBar)
        tvGizmoHud = findViewById(R.id.tvGizmoHud)
        modalActionBar = findViewById(R.id.modalActionBar)
        btnModalDefault = findViewById(R.id.btnModalDefault)
        modalLoopCutBar = findViewById(R.id.modalLoopCutBar)
        scrubModalLoopSpread = findViewById(R.id.scrubModalLoopSpread)
        scrubModalLoopSegs = findViewById(R.id.scrubModalLoopSegs)
        scrubModalLoopSpread.configure(getString(R.string.param_width), 0f, 0.50f, 0.01f, 0f, isInteger = false, format = "%.2f", default = 0f)
        scrubModalLoopSegs.configure(getString(R.string.param_segments), 1f, 6f, 1f, 1f, isInteger = true, default = 1f)
        scrubModalLoopSpread.onValueChanged = { value, _ ->
            val segs = scrubModalLoopSegs.getValue().toInt().coerceIn(1, 6)
            scrubModalLoopSegs.visibility = if (value > 0.001f) View.VISIBLE else View.GONE
            viewport.queueEvent {
                EngineBridge.nativeSetModalLoopCutParams(value, segs)
                viewport.requestRender()
            }
        }
        scrubModalLoopSegs.onValueChanged = { value, _ ->
            val spread = scrubModalLoopSpread.getValue().coerceIn(0f, 0.50f)
            val segs = value.toInt().coerceIn(1, 6)
            viewport.queueEvent {
                EngineBridge.nativeSetModalLoopCutParams(spread, segs)
                viewport.requestRender()
            }
        }
        modalInsetBar = findViewById(R.id.modalInsetBar)
        btnModalInsetIndividual = findViewById(R.id.btnModalInsetIndividual)
        scrubModalInsetThickness = findViewById(R.id.scrubModalInsetThickness)
        scrubModalInsetDepth = findViewById(R.id.scrubModalInsetDepth)
        scrubModalInsetThickness.configure(getString(R.string.param_thickness), 0.01f, 0.95f, 0.02f, 0.08f, isInteger = false, format = "%.2f", default = 0.08f)
        scrubModalInsetDepth.configure(getString(R.string.param_depth), -1.0f, 1.0f, 0.05f, 0f, isInteger = false, format = "%.2f", default = 0f)
        btnModalInsetIndividual.setOnClickListener {
            modalInsetIndividual = !modalInsetIndividual
            btnModalInsetIndividual.isSelected = modalInsetIndividual
            val t = scrubModalInsetThickness.getValue().coerceIn(0.01f, 0.95f)
            val d = scrubModalInsetDepth.getValue().coerceIn(-1.0f, 1.0f)
            val ind = modalInsetIndividual
            viewport.queueEvent {
                EngineBridge.nativeSetModalInsetParams(t, d, ind)
                viewport.requestRender()
            }
        }
        scrubModalInsetThickness.onValueChanged = { value, _ ->
            if (!suppressModalInsetCallback) {
                val t = value.coerceIn(0.01f, 0.95f)
                val d = scrubModalInsetDepth.getValue().coerceIn(-1.0f, 1.0f)
                val ind = modalInsetIndividual
                tvModalStatus.text = getString(R.string.modal_drag_hint, getString(R.string.op_inset), String.format("%.2f", t))
                viewport.queueEvent {
                    EngineBridge.nativeSetModalInsetParams(t, d, ind)
                    viewport.requestRender()
                }
            }
        }
        scrubModalInsetDepth.onValueChanged = { value, _ ->
            if (!suppressModalInsetCallback) {
                val t = scrubModalInsetThickness.getValue().coerceIn(0.01f, 0.95f)
                val d = value.coerceIn(-1.0f, 1.0f)
                val ind = modalInsetIndividual
                viewport.queueEvent {
                    EngineBridge.nativeSetModalInsetParams(t, d, ind)
                    viewport.requestRender()
                }
            }
        }
        editSubModeGroup = findViewById(R.id.editSubModeGroup)
        leftEditToolsGroup = findViewById(R.id.leftEditToolsGroup)
        leftObjectToolsGroup = findViewById(R.id.leftObjectToolsGroup)
        leftSculptToolsGroup = findViewById(R.id.leftSculptToolsGroup)
        leftSelectDivider = findViewById(R.id.leftSelectDivider)
        leftSelectToolsGroup = findViewById(R.id.leftSelectToolsGroup)
        cameraQuickBar = findViewById(R.id.cameraQuickBar)
        adjustLastOpPanel = findViewById(R.id.adjustLastOpPanel)
        lastOpBody = findViewById(R.id.lastOpBody)
        tvLastOpTitle = findViewById(R.id.tvLastOpTitle)
        lastOpSegmentedRow = findViewById(R.id.lastOpSegmentedRow)
        btnLastOpSegA = findViewById(R.id.btnLastOpSegA)
        btnLastOpSegB = findViewById(R.id.btnLastOpSegB)
        scrubLastOpParam1 = findViewById(R.id.scrubLastOpParam1)
        scrubLastOpParam2 = findViewById(R.id.scrubLastOpParam2)
        scrubLastOpParam3 = findViewById(R.id.scrubLastOpParam3)
        btnLastOpToggle = findViewById(R.id.btnLastOpToggle)
        tvModalStatus = findViewById(R.id.tvModalStatus)
        btnModalConfirm = findViewById(R.id.btnModalConfirm)
        btnKnifeSnap = findViewById(R.id.btnKnifeSnap)
        btnKnifeSnap.setOnClickListener {
            knifeVertexSnap = !knifeVertexSnap
            updateKnifeSnapButtonUI()
        }
        btnKnifeAngleSnap = findViewById(R.id.btnKnifeAngleSnap)
        btnKnifeAngleSnap.setOnClickListener {
            knifeAngleSnap = !knifeAngleSnap
            btnKnifeAngleSnap.isSelected = knifeAngleSnap
            if (knifeStrokeActive) {
                updateKnifeOverlayPreview(knifeLastRawX0, knifeLastRawY0, knifeLastRawX1, knifeLastRawY1, knifeLastHoldLock)
            }
        }
        btnOpExtrude = findViewById(R.id.btnOpExtrude)
        btnOpInset = findViewById(R.id.btnOpInset)
        btnOpBevel = findViewById(R.id.btnOpBevel)
        btnOpConnectCut = findViewById(R.id.btnOpConnectCut)
        btnOpLoopCut = findViewById(R.id.btnOpLoopCut)
        btnModSnap = findViewById(R.id.btnModSnap)
        btnModPrecision = findViewById(R.id.btnModPrecision)
        btnModSnap.setOnClickListener {
            snapToggleOn = !snapToggleOn
            syncModifiersToEngine()
        }
        btnModPrecision.setOnClickListener {
            precisionToggleOn = !precisionToggleOn
            syncModifiersToEngine()
        }
        btnToggleTransform = findViewById(R.id.btnToggleTransform)
        transformFloatingPanel = findViewById(R.id.transformFloatingPanel)
        transformToolsFloatingBar = findViewById(R.id.transformToolsFloatingBar)
        tvTransformPanelTitle = findViewById(R.id.tvTransformPanelTitle)
        btnTransformClose = findViewById(R.id.btnTransformClose)
        btnTransformReset = findViewById(R.id.btnTransformReset)
        scrubLocX = findViewById(R.id.scrubLocX)
        scrubLocY = findViewById(R.id.scrubLocY)
        scrubLocZ = findViewById(R.id.scrubLocZ)
        scrubRotX = findViewById(R.id.scrubRotX)
        scrubRotY = findViewById(R.id.scrubRotY)
        scrubRotZ = findViewById(R.id.scrubRotZ)
        scrubScaleX = findViewById(R.id.scrubScaleX)
        scrubScaleY = findViewById(R.id.scrubScaleY)
        scrubScaleZ = findViewById(R.id.scrubScaleZ)
        setupTransformPanel()
        tvStats = findViewById(R.id.tvStats)
        outlinerContainer = findViewById(R.id.outlinerContainer)
        paletteGrid = findViewById(R.id.paletteGrid)
        viewCustomColorPreview = findViewById(R.id.viewCustomColorPreview)
        btnPickCustomColor = findViewById(R.id.btnPickCustomColor)
        viewCustomColorPreview.setOnClickListener { showCustomColorPickerDialog() }
        btnPickCustomColor.setOnClickListener { showCustomColorPickerDialog() }

        btnModeEdit = findViewById(R.id.btnModeEdit)
        modeButtons = mapOf(
            EngineBridge.MODE_OBJECT to findViewById(R.id.btnModeObject),
            EngineBridge.MODE_VERTEX to findViewById(R.id.btnModeVertex),
            EngineBridge.MODE_EDGE to findViewById(R.id.btnModeEdge),
            EngineBridge.MODE_FACE to findViewById(R.id.btnModeFace),
            EngineBridge.MODE_PAINT to findViewById(R.id.btnModePaint),
            EngineBridge.MODE_SCULPT to findViewById(R.id.btnModeSculpt)
        )

        sculptBrushButtons = mapOf(
            EngineBridge.SCULPT_DRAW to findViewById(R.id.btnSculptDraw),
            EngineBridge.SCULPT_GRAB to findViewById(R.id.btnSculptGrab),
            EngineBridge.SCULPT_SMOOTH to findViewById(R.id.btnSculptSmooth),
            EngineBridge.SCULPT_INFLATE to findViewById(R.id.btnSculptInflate),
            EngineBridge.SCULPT_FLATTEN to findViewById(R.id.btnSculptFlatten),
            EngineBridge.SCULPT_CREASE to findViewById(R.id.btnSculptCrease),
            EngineBridge.SCULPT_CLAY_STRIPS to findViewById(R.id.btnSculptClayStrips),
            EngineBridge.SCULPT_PINCH to findViewById(R.id.btnSculptPinch),
            EngineBridge.SCULPT_MASK to findViewById(R.id.btnSculptMask)
        )
        findViewById<Button>(R.id.btnSculptClearMask).setOnClickListener {
            viewport.postEngineAction({ EngineBridge.nativeClearSculptMask() }, true)
            Toast.makeText(this, R.string.msg_mask_cleared, Toast.LENGTH_SHORT).show()
        }
        findViewById<Button>(R.id.btnSculptRemesh).setOnClickListener {
            viewport.queueEvent {
                val ok = EngineBridge.nativeRemeshActive(0f)
                viewport.requestRender()
                runOnUiThread {
                    val msg = if (ok) R.string.msg_remesh_done else R.string.msg_remesh_failed
                    Toast.makeText(this, msg, Toast.LENGTH_SHORT).show()
                    if (ok) refreshStateFromEngine()
                }
            }
        }
        btnSculptInvert = findViewById(R.id.btnSculptInvert)
        btnSculptSymX = findViewById(R.id.btnSculptSymX)
        scrubSculptRadius = findViewById(R.id.scrubSculptRadius)
        scrubSculptStrength = findViewById(R.id.scrubSculptStrength)
        btnSculptSubdiv = findViewById(R.id.btnSculptSubdiv)
        setupSculptControls()

        toolButtons = mapOf(
            EngineBridge.TOOL_SELECT to findViewById(R.id.btnToolSelect),
            EngineBridge.TOOL_MOVE to findViewById(R.id.btnToolMove),
            EngineBridge.TOOL_ROTATE to findViewById(R.id.btnToolRotate),
            EngineBridge.TOOL_SCALE to findViewById(R.id.btnToolScale)
        )

        btnTouchEdit = findViewById(R.id.btnTouchEdit)
        btnXRay = findViewById(R.id.btnXRay)
        btnWireframeTop = findViewById(R.id.btnWireframeTop)
        btnOrtho = findViewById(R.id.btnOrtho)
        btnMultiSelect = findViewById(R.id.btnMultiSelect)
        btnBrushSelect = findViewById(R.id.btnBrushSelect)
        switchMirrorX = findViewById(R.id.switchMirrorX)
        switchSmooth = findViewById(R.id.switchSmooth)
        switchSubsurf = findViewById(R.id.switchSubsurf)
        subsurfControlsGroup = findViewById(R.id.subsurfControlsGroup)
        btnSubsurfCatmull = findViewById(R.id.btnSubsurfCatmull)
        btnSubsurfSimple = findViewById(R.id.btnSubsurfSimple)
        scrubSubsurfLevels = findViewById(R.id.scrubSubsurfLevels)
        scrubEdgeCrease = findViewById(R.id.scrubEdgeCrease)
        btnApplySubsurf = findViewById(R.id.btnApplySubsurf)
        switchArray = findViewById(R.id.switchArray)
        arrayControlsGroup = findViewById(R.id.arrayControlsGroup)
        scrubArrayCount = findViewById(R.id.scrubArrayCount)
        scrubArrayOffsetX = findViewById(R.id.scrubArrayOffsetX)
        scrubArrayOffsetY = findViewById(R.id.scrubArrayOffsetY)
        scrubArrayOffsetZ = findViewById(R.id.scrubArrayOffsetZ)
        btnApplyArray = findViewById(R.id.btnApplyArray)
        orientationGizmo = findViewById(R.id.orientationGizmo)
        tvPerfHud = findViewById(R.id.tvPerfHud)
        btnShading = findViewById(R.id.btnShading)
        scrubAutoSmoothAngle = findViewById(R.id.scrubAutoSmoothAngle)
        switchSolidify = findViewById(R.id.switchSolidify)
        solidifyControlsGroup = findViewById(R.id.solidifyControlsGroup)
        scrubSolidifyThickness = findViewById(R.id.scrubSolidifyThickness)
        btnApplySolidify = findViewById(R.id.btnApplySolidify)
        btnModPivot = findViewById(R.id.btnModPivot)
        btnTransformApply = findViewById(R.id.btnTransformApply)
        btnTransformOrigin = findViewById(R.id.btnTransformOrigin)

        // Style Material switches using active theme tokens
        val thumbTint = StudioTheme.createSwitchThumbTint(currentThemeTokens)
        val trackTint = StudioTheme.createSwitchTrackTint(currentThemeTokens)
        for (sw in listOf(switchMirrorX, switchSmooth, switchSolidify, switchSubsurf, switchArray)) {
            sw.thumbTintList = thumbTint
            sw.trackTintList = trackTint
        }
    }

    private fun setupViewportAndPie() {
        viewport.onUiRefreshRequested = { refreshStateFromEngine() }
        viewport.onModalStatusChanged = { info -> updateModalHud(info) }
        viewport.onGizmoHudChanged = { info -> updateGizmoHud(info) }
        viewport.onTwoFingerUndo = { performUndoWithFeedback() }
        viewport.onThreeFingerRedo = { performRedoWithFeedback() }
        viewport.onPerfStatsUpdated = { fps, frameMs ->
            if (prefs.showPerfHud) {
                tvPerfHud.text = getString(R.string.perf_hud_format, fps, frameMs)
            }
        }
        viewport.onCameraAnglesChanged = { yaw, pitch ->
            orientationGizmo.updateAngles(yaw, pitch)
        }
        orientationGizmo.onPresetSelected = { preset ->
            viewport.postEngineAction({ EngineBridge.nativeSetCameraPreset(preset) }, true)
        }
        orientationGizmo.onToggleOrtho = {
            viewport.queueEvent {
                val nowOrtho = EngineBridge.nativeToggleOrthographic()
                viewport.requestRender()
                runOnUiThread {
                    orthoEnabled = nowOrtho
                    btnOrtho.isSelected = nowOrtho
                    btnOrtho.setText(if (nowOrtho) R.string.action_ortho else R.string.action_persp)
                }
            }
        }
        viewport.onBoxRectChanged = { active, x0, y0, x1, y1 ->
            if (active) selectionBoxOverlay.setBox(x0, y0, x1, y1)
            else selectionBoxOverlay.clearBox()
        }
        viewport.onKnifeLineChanged = { active, x0, y0, x1, y1, holdLock ->
            if (active) {
                if (!knifeStrokeActive) {
                    knifeStrokeActive = true
                    var ax0 = x0
                    var ay0 = y0
                    if (knifeVertexSnap) {
                        val p0 = EngineBridge.nativeSnapKnifePoint(x0, y0, 32f)
                        if (p0 != null && p0.size == 2) {
                            ax0 = p0[0]
                            ay0 = p0[1]
                        }
                    }
                    knifeProjAxes = EngineBridge.nativeGetProjectedAxesAtScreen(ax0, ay0)
                }
                knifeLastRawX0 = x0
                knifeLastRawY0 = y0
                knifeLastRawX1 = x1
                knifeLastRawY1 = y1
                knifeLastHoldLock = holdLock
                updateKnifeOverlayPreview(x0, y0, x1, y1, holdLock)
            } else {
                knifeStrokeActive = false
                knifeProjAxes = null
                selectionBoxOverlay.clearCutLine()
            }
        }
        viewport.onKnifeLineCommitted = { x0, y0, x1, y1, holdLock ->
            var sx0 = x0
            var sy0 = y0
            val snapStart = knifeVertexSnap
            if (snapStart) {
                val p0 = EngineBridge.nativeSnapKnifePoint(x0, y0, 32f)
                if (p0 != null && p0.size == 2) {
                    sx0 = p0[0]
                    sy0 = p0[1]
                }
            }
            val angleLocked = knifeAngleSnap || holdLock || knifeShiftHeld || snapToggleOn || precisionToggleOn || ctrlKeyHeld
            val snapRes = computeKnifeAngleSnap(sx0, sy0, x1, y1, angleLocked)
            val fx0 = sx0
            val fy0 = sy0
            val fx1 = snapRes.x1
            val fy1 = snapRes.y1
            val snapEnd = snapStart && !snapRes.locked
            knifeStrokeActive = false
            knifeProjAxes = null
            viewport.queueEvent {
                val ok = EngineBridge.nativeKnifeCutLine(fx0, fy0, fx1, fy1, snapStart, snapEnd)
                viewport.requestRender()
                runOnUiThread {
                    if (viewport.multiSelectEnabled && ok) {
                        // Continuous multi-cut mode: stay in Knife Cut until user taps Cancel
                        knifeStrokeActive = false
                        selectionBoxOverlay.clearCutLine()
                        adjustLastOpPanel.visibility = View.GONE
                        currentLastOpKind = EngineBridge.LAST_OP_NONE
                    } else {
                        exitKnifeCutMode()
                        if (!ok) {
                            Toast.makeText(this, R.string.msg_knife_cut_failed, Toast.LENGTH_SHORT).show()
                        } else {
                            adjustLastOpPanel.visibility = View.GONE
                            currentLastOpKind = EngineBridge.LAST_OP_NONE
                        }
                    }
                    refreshStateFromEngine()
                }
            }
        }
        viewport.onStylusSideButton = { x, y ->
            runOnUiThread {
                showStylusMenu(x, y)
            }
        }

        viewport.onSecondaryClick = { x, y ->
            when {
                knifeCutActive -> exitKnifeCutMode()
                modalActive -> resetOrDefaultModalOp()
                else -> {
                    viewport.queueEvent {
                        val handled = EngineBridge.nativeResetModalOpToDefault()
                        val info = EngineBridge.nativeGetModalInfo()
                        viewport.requestRender()
                        runOnUiThread {
                            if (handled) {
                                updateModalHud(info)
                                syncLastOpPanel()
                                refreshStateFromEngine()
                            } else {
                                showStylusMenu(x, y)
                            }
                        }
                    }
                }
            }
        }

        contextMenu.onItemSelected = { id -> handleContextMenuAction(id) }
        contextMenu.obstacleViewsProvider = {
            listOf(
                rightDrawer,
                transformFloatingPanel,
                transformToolsFloatingBar,
                cameraQuickBar,
                findViewById(R.id.leftToolbarScroll)
            )
        }

        btnModalDefault.setOnClickListener {
            resetOrDefaultModalOp()
        }
        findViewById<Button>(R.id.btnModalConfirm).setOnClickListener {
            val prevKind = activeModalOpKind
            val keepLooping = viewport.multiSelectEnabled && prevKind == EngineBridge.MODAL_LOOP_CUT
            viewport.queueEvent {
                EngineBridge.nativeConfirmModalOp()
                viewport.requestRender()
                runOnUiThread {
                    updateModalHud("")
                    syncLastOpPanel()
                    refreshStateFromEngine()
                    if (keepLooping) {
                        startModalOp(EngineBridge.MODAL_LOOP_CUT)
                    } else {
                        activeModalOpKind = EngineBridge.MODAL_NONE
                    }
                }
            }
        }
        findViewById<Button>(R.id.btnModalCancel).setOnClickListener {
            if (knifeCutActive) {
                exitKnifeCutMode()
            } else {
                viewport.postEngineAction({ EngineBridge.nativeCancelModalOp() }, true)
                updateModalHud("")
            }
        }

        pieMenu.onSliceSelected = { menuTag, index, _, cx, cy ->
            if (menuTag == PieMenuOverlayView.TAG_MAIN) {
                when (index) {
                    0 -> pieMenu.showAt(cx, cy, PieMenuOverlayView.extrudeSlices(this), PieMenuOverlayView.TAG_EXTRUDE)
                    1 -> startModalOp(EngineBridge.MODAL_INSET)
                    2 -> startModalOp(EngineBridge.MODAL_BEVEL)
                    3 -> runLastOpAction { EngineBridge.nativeSubdivideEx(1, 0f) }
                    4 -> runBridgeEdgeLoops()
                    5 -> performFill()
                    6 -> viewport.postEngineAction({ EngineBridge.nativeDeleteSelected() })
                    7 -> {
                        val nextMode = if (currentMode == EngineBridge.MODE_OBJECT) {
                            lastEditSubMode
                        } else {
                            EngineBridge.MODE_OBJECT
                        }
                        setSelectionMode(nextMode)
                    }
                }
            } else if (menuTag == PieMenuOverlayView.TAG_EXTRUDE) {
                when (index) {
                    0 -> startModalOp(EngineBridge.MODAL_EXTRUDE)
                    1 -> startModalOp(EngineBridge.MODAL_EXTRUDE_ALONG_NORMALS)
                    2 -> startModalOp(EngineBridge.MODAL_EXTRUDE_INDIVIDUAL)
                    3 -> startModalOp(EngineBridge.MODAL_EXTRUDE_SCALE)
                    4 -> pieMenu.showAt(cx, cy, PieMenuOverlayView.mainSlices(this), PieMenuOverlayView.TAG_MAIN)
                }
            }
        }
    }

    private fun setupTopBar() {
        for ((mode, btn) in modeButtons) {
            btn.setOnClickListener { setSelectionMode(mode) }
        }
        btnModeEdit.setOnClickListener {
            setSelectionMode(lastEditSubMode)
        }

        findViewById<Button>(R.id.btnUndo).setOnClickListener {
            viewport.postEngineAction({ EngineBridge.nativeUndo() })
        }

        findViewById<Button>(R.id.btnRedo).setOnClickListener {
            viewport.postEngineAction({ EngineBridge.nativeRedo() })
        }

        findViewById<Button>(R.id.btnAdd).setOnClickListener { anchor ->
            val popup = PopupMenu(this, anchor)
            popup.menu.add(0, EngineBridge.PRIM_CUBE, 0, getString(R.string.prim_cube))
            popup.menu.add(0, EngineBridge.PRIM_SPHERE, 1, getString(R.string.prim_sphere))
            popup.menu.add(0, EngineBridge.PRIM_CYLINDER, 2, getString(R.string.prim_cylinder))
            popup.menu.add(0, EngineBridge.PRIM_CONE, 3, getString(R.string.prim_cone))
            popup.menu.add(0, EngineBridge.PRIM_PLANE, 4, getString(R.string.prim_plane))
            popup.menu.add(0, EngineBridge.PRIM_TORUS, 5, getString(R.string.prim_torus))
            popup.menu.add(0, 99, 6, getString(R.string.add_ref_image))
            popup.setOnMenuItemClickListener { item ->
                val type = item.itemId
                if (type == 99) {
                    showReferenceImageDialog()
                    return@setOnMenuItemClickListener true
                }
                viewport.queueEvent {
                    EngineBridge.nativeAddPrimitive(type)
                    viewport.requestRender()
                    runOnUiThread {
                        refreshStateFromEngine()
                        syncLastOpPanel()
                    }
                }
                true
            }
            popup.show()
        }

        // Blender Numpad 1 / 3 / 7 flat orthographic views + long-press for Back/Left
        findViewById<Button>(R.id.btnCamFront).apply {
            setOnClickListener {
                viewport.postEngineAction({ EngineBridge.nativeSetCameraPreset(EngineBridge.CAM_FRONT) }, true)
            }
            setOnLongClickListener {
                viewport.postEngineAction({ EngineBridge.nativeSetCameraPreset(EngineBridge.CAM_BACK) }, true)
                Toast.makeText(this@MainActivity, R.string.cam_back, Toast.LENGTH_SHORT).show()
                true
            }
        }
        findViewById<Button>(R.id.btnCamRight).apply {
            setOnClickListener {
                viewport.postEngineAction({ EngineBridge.nativeSetCameraPreset(EngineBridge.CAM_RIGHT) }, true)
            }
            setOnLongClickListener {
                viewport.postEngineAction({ EngineBridge.nativeSetCameraPreset(EngineBridge.CAM_LEFT) }, true)
                Toast.makeText(this@MainActivity, R.string.cam_left, Toast.LENGTH_SHORT).show()
                true
            }
        }
        findViewById<Button>(R.id.btnCamTop).apply {
            setOnClickListener {
                viewport.postEngineAction({ EngineBridge.nativeSetCameraPreset(EngineBridge.CAM_TOP) }, true)
            }
            setOnLongClickListener {
                viewport.postEngineAction({ EngineBridge.nativeSetCameraPreset(EngineBridge.CAM_BOTTOM) }, true)
                Toast.makeText(this@MainActivity, R.string.cam_bottom, Toast.LENGTH_SHORT).show()
                true
            }
        }
        findViewById<Button>(R.id.btnCamFocus).setOnClickListener {
            viewport.postEngineAction({ EngineBridge.nativeFocusSelected() }, false)
        }

        btnTouchEdit.isSelected = false
        btnTouchEdit.setOnClickListener {
            val next = !viewport.touchEditEnabled
            viewport.touchEditEnabled = next
            btnTouchEdit.isSelected = next
        }

        btnXRay.isSelected = false
        btnXRay.setOnClickListener {
            setXRayEnabled(!xrayEnabled)
        }

        btnWireframeTop.isSelected = false
        btnWireframeTop.setOnClickListener {
            setWireframeEnabled(!wireframeEnabled)
        }

        btnOrtho.isSelected = false
        btnOrtho.setOnClickListener {
            viewport.queueEvent {
                val nowOrtho = EngineBridge.nativeToggleOrthographic()
                viewport.requestRender()
                runOnUiThread { updateOrthoButtonUI(nowOrtho) }
            }
        }

        findViewById<Button>(R.id.btnProject).setOnClickListener { anchor ->
            val popup = PopupMenu(this, anchor)
            popup.menu.add(0, 0, 0, getString(R.string.project_save))
            popup.menu.add(0, 1, 1, getString(R.string.project_open))
            popup.setOnMenuItemClickListener { item ->
                when (item.itemId) {
                    0 -> saveProjectLauncher.launch("proje.myb")
                    1 -> openProjectLauncher.launch(arrayOf("*/*"))
                }
                true
            }
            popup.show()
        }

        findViewById<Button>(R.id.btnImport).setOnClickListener { anchor ->
            val popup = PopupMenu(this, anchor)
            popup.menu.add(0, 0, 0, getString(R.string.import_add_to_scene))
            popup.menu.add(0, 1, 1, getString(R.string.import_replace_scene))
            popup.setOnMenuItemClickListener { item ->
                when (item.itemId) {
                    0 -> {
                        pendingImportReplaceScene = false
                        importModelLauncher.launch(arrayOf("*/*"))
                    }
                    1 -> {
                        pendingImportReplaceScene = true
                        importModelLauncher.launch(arrayOf("*/*"))
                    }
                }
                true
            }
            popup.show()
        }

        findViewById<Button>(R.id.btnExport).setOnClickListener {
            showExportDialog()
        }

        findViewById<View>(R.id.btnThemeQuick).setOnClickListener {
            showThemeQuickDialog()
        }

        findViewById<Button>(R.id.btnSettings).setOnClickListener {
            showSettingsDialog()
        }

        btnToggleTools.setOnClickListener {
            setLeftDrawerVisible(leftToolbarScroll.visibility != View.VISIBLE)
        }

        btnFocusMode.setOnClickListener {
            setFocusMode(true)
        }

        btnExitFocus.setOnClickListener {
            setFocusMode(false)
        }

        btnTogglePanel.setOnClickListener {
            setRightDrawerVisible(rightDrawer.visibility != View.VISIBLE)
        }
    }

    private fun setupLeftToolbar() {
        for ((tool, btn) in toolButtons) {
            btn.setOnClickListener { anchor ->
                if (tool == EngineBridge.TOOL_SELECT && currentTool == EngineBridge.TOOL_SELECT) {
                    showSelectionMenu(anchor)
                } else {
                    setTool(tool)
                }
            }
            if (tool == EngineBridge.TOOL_SELECT) {
                btn.setOnLongClickListener { anchor ->
                    showSelectionMenu(anchor)
                    true
                }
            }
        }

        findViewById<Button>(R.id.btnOpExtrude).apply {
            setOnClickListener {
                startModalOp(EngineBridge.MODAL_EXTRUDE)
            }
            setOnLongClickListener {
                pieMenu.showAt(
                    viewport.width / 2f,
                    viewport.height / 2f,
                    PieMenuOverlayView.EXTRUDE_SLICES,
                    PieMenuOverlayView.TAG_EXTRUDE
                )
                true
            }
        }
        findViewById<Button>(R.id.btnOpInset).setOnClickListener {
            startModalOp(EngineBridge.MODAL_INSET)
        }
        findViewById<Button>(R.id.btnOpBevel).setOnClickListener {
            startModalOp(EngineBridge.MODAL_BEVEL)
        }
        findViewById<Button>(R.id.btnOpSubdivide).setOnClickListener {
            runLastOpAction { EngineBridge.nativeSubdivideEx(1, 0f) }
        }
        findViewById<Button>(R.id.btnOpConnectCut).setOnClickListener {
            runConnectCut()
        }
        findViewById<Button>(R.id.btnOpLoopCut).setOnClickListener {
            startModalOp(EngineBridge.MODAL_LOOP_CUT)
        }
        findViewById<Button>(R.id.btnOpBridge).setOnClickListener {
            runBridgeEdgeLoops()
        }
        findViewById<Button>(R.id.btnOpCircle).setOnClickListener {
            runCircleSelected()
        }
        findViewById<Button>(R.id.btnOpToSphere).setOnClickListener {
            runLastOpAction { EngineBridge.nativeToSphere(1.0f) }
        }
        findViewById<Button>(R.id.btnOpSmooth).setOnClickListener {
            runLastOpAction { EngineBridge.nativeSmoothVertices(0.5f, 1) }
        }
        findViewById<Button>(R.id.btnOpDecimate).setOnClickListener {
            runDecimate(0.5f)
        }

        // Object Mode 2-column tools
        findViewById<Button>(R.id.btnObjSubdivide).setOnClickListener {
            runLastOpAction { EngineBridge.nativeSubdivideEx(1, 0f) }
        }
        findViewById<Button>(R.id.btnObjToSphere).setOnClickListener {
            runLastOpAction { EngineBridge.nativeToSphere(1.0f) }
        }
        findViewById<Button>(R.id.btnObjSmooth).setOnClickListener {
            runLastOpAction { EngineBridge.nativeSmoothVertices(0.5f, 1) }
        }
        findViewById<Button>(R.id.btnObjDecimate).setOnClickListener {
            runDecimate(0.5f)
        }
        findViewById<Button>(R.id.btnObjDuplicate).setOnClickListener {
            viewport.postEngineAction({ EngineBridge.nativeDuplicateActive() })
        }
        findViewById<Button>(R.id.btnObjDelete).setOnClickListener {
            viewport.postEngineAction({ EngineBridge.nativeDeleteSelected() })
        }
        findViewById<Button>(R.id.btnObjJoin).setOnClickListener {
            viewport.postEngineAction({ EngineBridge.nativeJoinAllVisible() })
        }
        findViewById<Button>(R.id.btnObjTriangulate).setOnClickListener {
            runSimpleOp { EngineBridge.nativeTriangulate() }
        }
        findViewById<Button>(R.id.btnOpTriangulate).setOnClickListener {
            runSimpleOp { EngineBridge.nativeTriangulate() }
        }
        val runQuads = {
            viewport.queueEvent {
                val ok = EngineBridge.nativeTrisToQuads()
                viewport.requestRender()
                runOnUiThread {
                    if (!ok) Toast.makeText(this, R.string.msg_quads_failed, Toast.LENGTH_SHORT).show()
                    else refreshStateFromEngine()
                }
            }
        }
        findViewById<Button>(R.id.btnOpTrisToQuads).setOnClickListener { runQuads() }
        findViewById<Button>(R.id.btnObjTrisToQuads).setOnClickListener { runQuads() }
        findViewById<Button>(R.id.btnOpMerge).setOnClickListener { anchor ->
            val popup = PopupMenu(this, anchor)
            popup.menu.add(0, 0, 0, getString(R.string.merge_at_center))
            popup.menu.add(0, 1, 1, getString(R.string.merge_by_distance_quick))
            popup.menu.add(0, 2, 2, getString(R.string.merge_by_distance_custom))
            popup.setOnMenuItemClickListener { item ->
                when (item.itemId) {
                    0 -> viewport.postEngineAction({ EngineBridge.nativeMergeSelectedVertices() })
                    1 -> runMergeByDistance(0.01f)
                    2 -> showMergeByDistanceDialog()
                }
                true
            }
            popup.show()
        }
        findViewById<Button>(R.id.btnOpFill).setOnClickListener { anchor ->
            val popup = PopupMenu(this, anchor)
            popup.menu.add(0, 0, 0, getString(R.string.ctx_fill))
            popup.menu.add(0, 1, 1, getString(R.string.ctx_grid_fill))
            popup.setOnMenuItemClickListener { item ->
                when (item.itemId) {
                    0 -> performFill()
                    1 -> performGridFill()
                }
                true
            }
            popup.show()
        }
        findViewById<Button>(R.id.btnOpDelete).setOnClickListener { anchor ->
            showDeleteOrDissolveMenu(anchor)
        }
        findViewById<Button>(R.id.btnOpDuplicate).setOnClickListener {
            viewport.queueEvent {
                val res = EngineBridge.nativeDuplicateActive()
                viewport.requestRender()
                runOnUiThread {
                    if (res < 0) {
                        Toast.makeText(this, R.string.msg_dup_failed, Toast.LENGTH_SHORT).show()
                    } else if (currentMode != EngineBridge.MODE_OBJECT && currentMode != EngineBridge.MODE_PAINT) {
                        currentTool = EngineBridge.TOOL_MOVE
                        updateToolButtonUI(currentTool)
                    }
                    refreshStateFromEngine()
                }
            }
        }

        btnMultiSelect.isSelected = false
        btnMultiSelect.setOnClickListener {
            val next = !viewport.multiSelectEnabled
            viewport.multiSelectEnabled = next
            btnMultiSelect.isSelected = next
        }

        btnBrushSelect.isSelected = false
        btnBrushSelect.setOnClickListener {
            brushSelectEnabled = !brushSelectEnabled
            btnBrushSelect.isSelected = brushSelectEnabled
            if (brushSelectEnabled && currentTool != EngineBridge.TOOL_SELECT) {
                currentTool = EngineBridge.TOOL_SELECT
                updateToolButtonUI(currentTool)
                viewport.postEngineAction({ EngineBridge.nativeSetTool(EngineBridge.TOOL_SELECT) }, false)
            }
            syncBoxSelectAllowed()
            viewport.postEngineAction({ EngineBridge.nativeSetBrushSelect(brushSelectEnabled) }, false)
        }

        findViewById<Button>(R.id.btnSelectAll).setOnClickListener { anchor ->
            showSelectionMenu(anchor)
        }

        findViewById<Button>(R.id.btnPie).setOnClickListener {
            val cx = viewport.width / 2f
            val cy = viewport.height / 2f
            showStylusMenu(cx, cy)
        }
    }

    private fun setupRightDrawer() {
        findViewById<Button>(R.id.btnJoin).setOnClickListener {
            viewport.postEngineAction({ EngineBridge.nativeJoinAllVisible() })
        }
        findViewById<Button>(R.id.btnSeparate).setOnClickListener {
            viewport.postEngineAction({ EngineBridge.nativeSeparateSelectedFaces() })
        }

        switchMirrorX.setOnCheckedChangeListener { _, isChecked ->
            if (!suppressSwitchCallbacks) {
                viewport.postEngineAction({ EngineBridge.nativeSetActiveMirrorX(isChecked) })
            }
        }
        findViewById<Button>(R.id.btnApplyMirror).setOnClickListener {
            viewport.postEngineAction({ EngineBridge.nativeApplyActiveMirrorX() })
        }
        switchSmooth.setOnCheckedChangeListener { _, isChecked ->
            scrubAutoSmoothAngle.visibility = if (isChecked) View.VISIBLE else View.GONE
            if (!suppressSwitchCallbacks) {
                viewport.postEngineAction({ EngineBridge.nativeSetActiveSmoothShading(isChecked) })
            }
        }

        scrubAutoSmoothAngle.configure(getString(R.string.param_auto_smooth), 0f, 180f, 5f, 35f, isInteger = true, format = "%.0f°", default = 35f)
        scrubAutoSmoothAngle.onValueChanged = { value, _ ->
            if (!suppressSwitchCallbacks) {
                val angle = value.coerceIn(0f, 180f)
                activeAutoSmoothAngle = angle
                viewport.queueEvent {
                    EngineBridge.nativeSetAutoSmoothAngle(angle)
                    viewport.requestRender()
                }
            }
        }

        scrubSolidifyThickness.configure(getString(R.string.param_thickness), 0.01f, 1.00f, 0.01f, 0.08f, isInteger = false, format = "%.2f", default = 0.08f)
        switchSolidify.setOnCheckedChangeListener { _, isChecked ->
            if (!suppressSwitchCallbacks) {
                activeSolidifyEnabled = isChecked
                solidifyControlsGroup.visibility = if (isChecked) View.VISIBLE else View.GONE
                val th = activeSolidifyThickness.coerceIn(0.005f, 2.0f)
                viewport.postEngineAction({ EngineBridge.nativeSetSolidify(isChecked, th) })
            }
        }
        scrubSolidifyThickness.onValueChanged = { value, isFinal ->
            if (!suppressSwitchCallbacks) {
                val th = value.coerceIn(0.005f, 2.0f)
                activeSolidifyThickness = th
                val en = activeSolidifyEnabled
                if (isFinal) {
                    viewport.postEngineAction({ EngineBridge.nativeSetSolidify(en, th) })
                } else {
                    viewport.queueEvent {
                        EngineBridge.nativeSetSolidify(en, th)
                        viewport.requestRender()
                    }
                }
            }
        }
        btnApplySolidify.setOnClickListener {
            viewport.postEngineAction({ EngineBridge.nativeApplySolidify() })
        }

        btnModPivot.setOnClickListener {
            pivotIndividual = !pivotIndividual
            btnModPivot.isSelected = pivotIndividual
            btnModPivot.setTypeface(null, if (pivotIndividual) Typeface.BOLD else Typeface.NORMAL)
            btnModPivot.text = getString(
                if (pivotIndividual) R.string.mod_pivot_individual else R.string.mod_pivot_median
            )
            val mode = if (pivotIndividual) EngineBridge.PIVOT_INDIVIDUAL else EngineBridge.PIVOT_MEDIAN
            viewport.queueEvent { EngineBridge.nativeSetPivotMode(mode) }
        }

        btnTransformApply.setOnClickListener {
            viewport.postEngineAction({ EngineBridge.nativeApplyTransform() })
        }
        btnTransformOrigin.setOnClickListener { anchor ->
            val popup = PopupMenu(this, anchor)
            popup.menu.add(0, EngineBridge.ORIGIN_GEOMETRY, 0, getString(R.string.origin_geometry))
            popup.menu.add(0, EngineBridge.ORIGIN_BOTTOM, 1, getString(R.string.origin_bottom))
            popup.menu.add(0, EngineBridge.ORIGIN_WORLD, 2, getString(R.string.origin_world))
            popup.setOnMenuItemClickListener { item ->
                val mode = item.itemId
                viewport.postEngineAction({ EngineBridge.nativeSetOrigin(mode) })
                true
            }
            popup.show()
        }

        scrubSubsurfLevels.configure(getString(R.string.param_levels), 0f, 4f, 1f, 1f, isInteger = true, default = 0f)
        scrubEdgeCrease.configure(getString(R.string.param_crease), 0f, 1f, 0.05f, 0f, isInteger = false, format = "%.2f", default = 0f)

        switchSubsurf.setOnCheckedChangeListener { _, isChecked ->
            if (!suppressSwitchCallbacks) {
                activeSubsurfEnabled = isChecked
                subsurfControlsGroup.visibility = if (isChecked) View.VISIBLE else View.GONE
                val lv = activeSubsurfLevels.coerceIn(0, 4)
                val simple = activeSubsurfSimple
                viewport.postEngineAction({ EngineBridge.nativeSetActiveSubsurf(isChecked, lv, simple) })
            }
        }
        btnSubsurfCatmull.setOnClickListener {
            activeSubsurfSimple = false
            btnSubsurfCatmull.isSelected = true
            btnSubsurfSimple.isSelected = false
            val lv = activeSubsurfLevels.coerceIn(0, 4)
            viewport.postEngineAction({ EngineBridge.nativeSetActiveSubsurf(activeSubsurfEnabled, lv, false) })
        }
        btnSubsurfSimple.setOnClickListener {
            activeSubsurfSimple = true
            btnSubsurfCatmull.isSelected = false
            btnSubsurfSimple.isSelected = true
            val lv = activeSubsurfLevels.coerceIn(0, 4)
            viewport.postEngineAction({ EngineBridge.nativeSetActiveSubsurf(activeSubsurfEnabled, lv, true) })
        }
        scrubSubsurfLevels.onValueChanged = { value, isFinal ->
            if (!suppressSwitchCallbacks) {
                val lv = value.toInt().coerceIn(0, 4)
                activeSubsurfLevels = lv
                val en = activeSubsurfEnabled
                val simple = activeSubsurfSimple
                viewport.queueEvent {
                    EngineBridge.nativeSetActiveSubsurf(en, lv, simple)
                    viewport.requestRender()
                    if (isFinal) {
                        runOnUiThread { refreshStateFromEngine() }
                    }
                }
            }
        }
        scrubEdgeCrease.onValueChanged = { value, isFinal ->
            if (!suppressSwitchCallbacks) {
                val c = value.coerceIn(0f, 1f)
                viewport.queueEvent {
                    val ok = EngineBridge.nativeSetSelectedEdgeCrease(c)
                    viewport.requestRender()
                    if (isFinal) {
                        runOnUiThread {
                            if (!ok) {
                                Toast.makeText(this, R.string.msg_crease_need_edge, Toast.LENGTH_SHORT).show()
                            }
                            refreshStateFromEngine()
                        }
                    }
                }
            }
        }
        btnApplySubsurf.setOnClickListener {
            viewport.postEngineAction({ EngineBridge.nativeApplyActiveSubsurf() })
        }

        findViewById<Button>(R.id.btnShading).setOnClickListener { anchor ->
            val popup = PopupMenu(this, anchor)
            popup.menu.add(0, EngineBridge.SHADING_CLAY, 0, getString(R.string.shading_clay))
            popup.menu.add(0, EngineBridge.SHADING_MATCAP_SILVER, 1, getString(R.string.shading_matcap_silver))
            popup.menu.add(0, EngineBridge.SHADING_MATCAP_CERAMIC, 2, getString(R.string.shading_matcap_ceramic))
            popup.menu.add(0, EngineBridge.SHADING_FACE_ORIENTATION, 3, getString(R.string.shading_face_orientation))
            popup.setOnMenuItemClickListener { item ->
                currentShadingMode = item.itemId
                btnShading.isSelected = (currentShadingMode != EngineBridge.SHADING_CLAY)
                viewport.postEngineAction({ EngineBridge.nativeSetShadingMode(currentShadingMode) }, false)
                true
            }
            popup.show()
        }

        findViewById<Button>(R.id.btnFillFaces).setOnClickListener {
            val color = selectedColorRgba
            viewport.postEngineAction({ EngineBridge.nativeFillSelectedFacesColor(color) })
        }

        // Array modifier controls
        scrubArrayCount.configure(getString(R.string.param_count), 1f, 20f, 1f, 3f, true, "%.0f")
        scrubArrayOffsetX.configure(getString(R.string.param_offset_x), -10f, 10f, 0.1f, 1.5f, false, "%.2f")
        scrubArrayOffsetY.configure(getString(R.string.param_offset_y), -10f, 10f, 0.1f, 0f, false, "%.2f")
        scrubArrayOffsetZ.configure(getString(R.string.param_offset_z), -10f, 10f, 0.1f, 0f, false, "%.2f")
        val pushArray = { isFinal: Boolean ->
            val en = activeArrayEnabled
            val cnt = activeArrayCount
            val ox = activeArrayOffsetX
            val oy = activeArrayOffsetY
            val oz = activeArrayOffsetZ
            viewport.queueEvent {
                EngineBridge.nativeSetActiveArray(en, cnt, ox, oy, oz)
                viewport.requestRender()
                if (isFinal) runOnUiThread { refreshStateFromEngine() }
            }
        }
        switchArray.setOnCheckedChangeListener { _, isChecked ->
            if (!suppressSwitchCallbacks) {
                activeArrayEnabled = isChecked
                arrayControlsGroup.visibility = if (isChecked) View.VISIBLE else View.GONE
                pushArray(true)
            }
        }
        scrubArrayCount.onValueChanged = { v, f ->
            if (!suppressSwitchCallbacks) { activeArrayCount = v.toInt().coerceIn(1, 20); pushArray(f) }
        }
        scrubArrayOffsetX.onValueChanged = { v, f ->
            if (!suppressSwitchCallbacks) { activeArrayOffsetX = v; pushArray(f) }
        }
        scrubArrayOffsetY.onValueChanged = { v, f ->
            if (!suppressSwitchCallbacks) { activeArrayOffsetY = v; pushArray(f) }
        }
        scrubArrayOffsetZ.onValueChanged = { v, f ->
            if (!suppressSwitchCallbacks) { activeArrayOffsetZ = v; pushArray(f) }
        }
        btnApplyArray.setOnClickListener {
            viewport.queueEvent {
                val ok = EngineBridge.nativeApplyActiveArray()
                viewport.requestRender()
                runOnUiThread {
                    if (ok) refreshStateFromEngine()
                }
            }
        }
    }

    private fun loadUserPalette() {
        val csv = getSharedPreferences("korbelo_prefs", MODE_PRIVATE)
            .getString("custom_palette_csv", null) ?: return
        val parts = csv.split(",")
        if (parts.size == userPaletteColors.size) {
            parts.forEachIndexed { idx, hex ->
                try {
                    userPaletteColors[idx] = hex.trim().toInt()
                } catch (_: Throwable) {
                    // keep default swatch
                }
            }
        }
    }

    private fun saveUserPalette() {
        getSharedPreferences("korbelo_prefs", MODE_PRIVATE)
            .edit()
            .putString("custom_palette_csv", userPaletteColors.joinToString(","))
            .apply()
    }

    private fun rgbaIntToArgb(rgba: Int): Int {
        val r = (rgba ushr 24) and 0xFF
        val g = (rgba ushr 16) and 0xFF
        val b = (rgba ushr 8) and 0xFF
        val a = rgba and 0xFF
        return Color.argb(a, r, g, b)
    }

    private fun applySelectedColorArgb(argb: Int, swatchIndex: Int) {
        selectedColorIndex = swatchIndex
        selectedColorRgba = argbToRgbaInt(argb)
        updateSwatchSelectionUI()
        val color = selectedColorRgba
        viewport.postEngineAction({ EngineBridge.nativeSetPaintColor(color) }, false)
    }

    private fun showCustomColorPickerDialog() {
        val density = resources.displayMetrics.density
        val tokens = currentThemeTokens
        val initialArgb = rgbaIntToArgb(selectedColorRgba)
        val hsv = FloatArray(3)
        Color.colorToHSV(initialArgb, hsv)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            val pad = (16f * density).toInt()
            setPadding(pad, (10f * density).toInt(), pad, (6f * density).toInt())
        }

        val previewRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            layoutParams = LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply {
                bottomMargin = (12f * density).toInt()
            }
        }
        val previewBox = View(this).apply {
            layoutParams = LinearLayout.LayoutParams(
                (72f * density).toInt(),
                (44f * density).toInt()
            ).apply {
                marginEnd = (12f * density).toInt()
            }
        }
        val hexInput = EditText(this).apply {
            hint = getString(R.string.custom_color_hex_hint)
            setText(String.format("#%06X", initialArgb and 0xFFFFFF))
            setSingleLine(true)
            setTextColor(tokens.text)
            setHintTextColor(tokens.textMuted)
            backgroundTintList = ColorStateList.valueOf(tokens.accent)
            typeface = Typeface.MONOSPACE
            layoutParams = LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f)
        }
        val rgbLabel = TextView(this).apply {
            setTextColor(tokens.textMuted)
            textSize = 12f
            typeface = Typeface.MONOSPACE
            layoutParams = LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply {
                marginStart = (10f * density).toInt()
            }
        }
        previewRow.addView(previewBox)
        previewRow.addView(hexInput)
        previewRow.addView(rgbLabel)
        root.addView(previewRow)

        fun makeLabel(textRes: Int): TextView = TextView(this).apply {
            text = getString(textRes)
            setTextColor(tokens.textMuted)
            textSize = 12.5f
            setPadding(0, (4f * density).toInt(), 0, (2f * density).toInt())
        }

        val barHeight = (18f * density).toInt()
        val barRadius = 4f * density

        val hueSeek = SeekBar(this).apply {
            max = 360
            progress = hsv[0].toInt().coerceIn(0, 360)
            minHeight = (38f * density).toInt()
            progressDrawable = GradientDrawable(
                GradientDrawable.Orientation.LEFT_RIGHT,
                intArrayOf(
                    Color.RED, Color.YELLOW, Color.GREEN,
                    Color.CYAN, Color.BLUE, Color.MAGENTA, Color.RED
                )
            ).apply {
                cornerRadius = barRadius
                setSize(0, barHeight)
            }
            thumbTintList = ColorStateList.valueOf(tokens.text)
        }

        val satSeek = SeekBar(this).apply {
            max = 100
            progress = (hsv[1] * 100f).toInt().coerceIn(0, 100)
            minHeight = (38f * density).toInt()
            thumbTintList = ColorStateList.valueOf(tokens.text)
        }

        val valSeek = SeekBar(this).apply {
            max = 100
            progress = (hsv[2] * 100f).toInt().coerceIn(0, 100)
            minHeight = (38f * density).toInt()
            thumbTintList = ColorStateList.valueOf(tokens.text)
        }

        root.addView(makeLabel(R.string.color_hue))
        root.addView(hueSeek)
        root.addView(makeLabel(R.string.color_sat))
        root.addView(satSeek)
        root.addView(makeLabel(R.string.color_val))
        root.addView(valSeek)

        var suppressHex = false
        var suppressSliders = false

        fun updateVisuals(updateHex: Boolean) {
            val col = Color.HSVToColor(hsv)
            previewBox.background = GradientDrawable().apply {
                shape = GradientDrawable.RECTANGLE
                cornerRadius = 6f * density
                setColor(col)
                setStroke((1.5f * density).toInt().coerceAtLeast(2), tokens.border)
            }
            val pureHue = Color.HSVToColor(floatArrayOf(hsv[0], 1f, 1f))
            val satStart = Color.HSVToColor(floatArrayOf(hsv[0], 0f, hsv[2]))
            val satEnd = Color.HSVToColor(floatArrayOf(hsv[0], 1f, hsv[2]))
            satSeek.progressDrawable = GradientDrawable(
                GradientDrawable.Orientation.LEFT_RIGHT,
                intArrayOf(satStart, satEnd)
            ).apply {
                cornerRadius = barRadius
                setSize(0, barHeight)
            }
            val valEnd = Color.HSVToColor(floatArrayOf(hsv[0], hsv[1], 1f))
            valSeek.progressDrawable = GradientDrawable(
                GradientDrawable.Orientation.LEFT_RIGHT,
                intArrayOf(Color.BLACK, if (hsv[1] > 0.01f) valEnd else pureHue.let { valEnd })
            ).apply {
                cornerRadius = barRadius
                setSize(0, barHeight)
            }
            rgbLabel.text = "${Color.red(col)},${Color.green(col)},${Color.blue(col)}"
            if (updateHex) {
                suppressHex = true
                hexInput.setText(String.format("#%06X", col and 0xFFFFFF))
                suppressHex = false
            }
        }

        val seekListener = object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(seekBar: SeekBar?, progress: Int, fromUser: Boolean) {
                if (suppressSliders) return
                hsv[0] = hueSeek.progress.toFloat()
                hsv[1] = satSeek.progress / 100f
                hsv[2] = valSeek.progress / 100f
                updateVisuals(updateHex = true)
            }
            override fun onStartTrackingTouch(seekBar: SeekBar?) {}
            override fun onStopTrackingTouch(seekBar: SeekBar?) {}
        }
        hueSeek.setOnSeekBarChangeListener(seekListener)
        satSeek.setOnSeekBarChangeListener(seekListener)
        valSeek.setOnSeekBarChangeListener(seekListener)

        hexInput.addTextChangedListener(object : TextWatcher {
            override fun beforeTextChanged(s: CharSequence?, start: Int, count: Int, after: Int) {}
            override fun onTextChanged(s: CharSequence?, start: Int, before: Int, count: Int) {}
            override fun afterTextChanged(s: Editable?) {
                if (suppressHex) return
                val raw = s?.toString()?.trim()?.removePrefix("#") ?: return
                if (raw.length == 6) {
                    try {
                        val parsed = Color.parseColor("#$raw")
                        Color.colorToHSV(parsed, hsv)
                        suppressSliders = true
                        hueSeek.progress = hsv[0].toInt().coerceIn(0, 360)
                        satSeek.progress = (hsv[1] * 100f).toInt().coerceIn(0, 100)
                        valSeek.progress = (hsv[2] * 100f).toInt().coerceIn(0, 100)
                        suppressSliders = false
                        updateVisuals(updateHex = false)
                    } catch (_: Throwable) {
                        // ignore partial/invalid hex
                    }
                }
            }
        })

        updateVisuals(updateHex = false)

        val dlg = AlertDialog.Builder(this, R.style.KorbeloDialogTheme)
            .setTitle(R.string.custom_color_title)
            .setView(root)
            .setPositiveButton(R.string.dialog_ok) { _, _ ->
                val chosen = Color.HSVToColor(hsv)
                applySelectedColorArgb(chosen, -1)
            }
            .setNegativeButton(R.string.dialog_cancel, null)
            .create()
        dlg.show()
        StudioTheme.styleAlertDialog(dlg, tokens, density)
    }

    private fun setupPaletteGrid() {
        loadUserPalette()
        paletteGrid.removeAllViews()
        swatchViews.clear()
        val density = resources.displayMetrics.density
        val margin = (3f * density).toInt()
        val size = (42f * density).toInt()

        userPaletteColors.forEachIndexed { index, argb ->
            val swatch = View(this).apply {
                contentDescription = getString(R.string.cd_color_swatch)
                layoutParams = GridLayout.LayoutParams().apply {
                    width = 0
                    height = size
                    columnSpec = GridLayout.spec(index % 4, 1f)
                    rowSpec = GridLayout.spec(index / 4)
                    setMargins(margin, margin, margin, margin)
                }
                background = createSwatchDrawable(argb, index == selectedColorIndex)
                setOnClickListener {
                    applySelectedColorArgb(userPaletteColors[index], index)
                }
                setOnLongClickListener {
                    val customArgb = rgbaIntToArgb(selectedColorRgba)
                    userPaletteColors[index] = customArgb
                    selectedColorIndex = index
                    saveUserPalette()
                    updateSwatchSelectionUI()
                    Toast.makeText(this@MainActivity, R.string.msg_swatch_saved, Toast.LENGTH_SHORT).show()
                    true
                }
            }
            swatchViews.add(swatch)
            paletteGrid.addView(swatch)
        }
        updateSwatchSelectionUI()
    }

    private fun createSwatchDrawable(argb: Int, selected: Boolean): GradientDrawable {
        val density = resources.displayMetrics.density
        return GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = 4f * density
            setColor(argb)
            val strokeColor = if (selected) {
                currentThemeTokens.accent
            } else {
                currentThemeTokens.border
            }
            val strokePx = if (selected) (1.5f * density).toInt().coerceAtLeast(2) else (1f * density).toInt().coerceAtLeast(1)
            setStroke(strokePx, strokeColor)
        }
    }

    private fun updateSwatchSelectionUI() {
        swatchViews.forEachIndexed { index, view ->
            view.background = createSwatchDrawable(userPaletteColors[index], index == selectedColorIndex)
        }
        if (::viewCustomColorPreview.isInitialized) {
            viewCustomColorPreview.background = createSwatchDrawable(
                rgbaIntToArgb(selectedColorRgba),
                selectedColorIndex == -1
            )
        }
    }

    private fun setSelectionMode(mode: Int) {
        if (knifeCutActive) exitKnifeCutMode()
        currentMode = mode
        updateModeChipUI(mode)
        syncBoxSelectAllowed()
        viewport.postEngineAction({ EngineBridge.nativeSetSelectionMode(mode) })
    }

    private fun setTool(tool: Int) {
        currentTool = tool
        updateToolButtonUI(tool)
        syncBoxSelectAllowed()
        viewport.postEngineAction({ EngineBridge.nativeSetTool(tool) }, false)
    }

    private fun syncBoxSelectAllowed() {
        viewport.boxSelectAllowed = (currentTool == EngineBridge.TOOL_SELECT) &&
            !brushSelectEnabled &&
            !modalActive &&
            !knifeCutActive &&
            (currentMode != EngineBridge.MODE_PAINT && currentMode != EngineBridge.MODE_SCULPT)
        if (!viewport.boxSelectAllowed) {
            selectionBoxOverlay.clearBox()
        }
    }

    private fun updateKnifeSnapButtonUI() {
        val stateLabel = getString(if (knifeVertexSnap) R.string.toggle_on else R.string.toggle_off)
        btnKnifeSnap.text = "${getString(R.string.knife_snap_vertex)}: $stateLabel"
        btnKnifeSnap.isSelected = knifeVertexSnap
    }

    private data class KnifeSnapResult(
        val x1: Float,
        val y1: Float,
        val locked: Boolean,
        val color: Int,
        val label: String?
    )

    private fun computeKnifeAngleSnap(x0: Float, y0: Float, x1: Float, y1: Float, lockRequested: Boolean): KnifeSnapResult {
        val dx = x1 - x0
        val dy = y1 - y0
        val len = kotlin.math.hypot(dx.toDouble(), dy.toDouble()).toFloat()
        if (!lockRequested || len < 8f) {
            return KnifeSnapResult(x1, y1, false, 0, null)
        }
        val ux = dx / len
        val uy = dy / len
        val tokens = currentThemeTokens
        val invSqrt2 = 0.70710677f

        data class Cand(val vx: Float, val vy: Float, val label: String, val color: Int, val bias: Float)
        val cands = mutableListOf(
            Cand(1f, 0f, "0°", tokens.accentText, 0f),
            Cand(-1f, 0f, "0°", tokens.accentText, 0f),
            Cand(0f, 1f, "90°", tokens.accentText, 0f),
            Cand(0f, -1f, "90°", tokens.accentText, 0f),
            Cand(invSqrt2, invSqrt2, "45°", tokens.accentText, 0f),
            Cand(invSqrt2, -invSqrt2, "45°", tokens.accentText, 0f),
            Cand(-invSqrt2, invSqrt2, "45°", tokens.accentText, 0f),
            Cand(-invSqrt2, -invSqrt2, "45°", tokens.accentText, 0f)
        )

        val axes = knifeProjAxes
        if (axes != null && axes.size == 6) {
            val colX = if (tokens.isLight) 0xFFDC2626.toInt() else 0xFFEF4444.toInt()
            val colY = if (tokens.isLight) 0xFF16A34A.toInt() else 0xFF22C55E.toInt()
            val colZ = if (tokens.isLight) 0xFF2563EB.toInt() else 0xFF3B82F6.toInt()
            val axisMeta = arrayOf(
                Triple(0, "X", colX),
                Triple(2, "Y", colY),
                Triple(4, "Z", colZ)
            )
            for ((idx, name, col) in axisMeta) {
                val ax = axes[idx]
                val ay = axes[idx + 1]
                val al = kotlin.math.hypot(ax.toDouble(), ay.toDouble()).toFloat()
                if (al > 0.5f) {
                    val nx = ax / al
                    val ny = ay / al
                    val degLabel = when {
                        kotlin.math.abs(ny) < 0.03f -> "$name · 0°"
                        kotlin.math.abs(nx) < 0.03f -> "$name · 90°"
                        else -> name
                    }
                    cands.add(Cand(nx, ny, degLabel, col, 0.008f))
                    cands.add(Cand(-nx, -ny, degLabel, col, 0.008f))
                }
            }
        }

        var best = cands[0]
        var bestScore = -1e9f
        for (c in cands) {
            val score = ux * c.vx + uy * c.vy + c.bias
            if (score > bestScore) {
                bestScore = score
                best = c
            }
        }
        val proj = (dx * best.vx + dy * best.vy).coerceAtLeast(8f)
        return KnifeSnapResult(x0 + best.vx * proj, y0 + best.vy * proj, true, best.color, best.label)
    }

    private fun updateKnifeOverlayPreview(x0: Float, y0: Float, x1: Float, y1: Float, holdLock: Boolean) {
        var sx0 = x0
        var sy0 = y0
        var sx1 = x1
        var sy1 = y1
        var snap0 = false
        var snap1 = false
        if (knifeVertexSnap) {
            val p0 = EngineBridge.nativeSnapKnifePoint(x0, y0, 32f)
            if (p0 != null && p0.size == 2) {
                sx0 = p0[0]
                sy0 = p0[1]
                snap0 = true
            }
        }
        val angleLocked = knifeAngleSnap || holdLock || knifeShiftHeld || snapToggleOn || precisionToggleOn || ctrlKeyHeld
        val snapRes = computeKnifeAngleSnap(sx0, sy0, x1, y1, angleLocked)
        if (snapRes.locked) {
            sx1 = snapRes.x1
            sy1 = snapRes.y1
            snap1 = false
        } else if (knifeVertexSnap) {
            val p1 = EngineBridge.nativeSnapKnifePoint(x1, y1, 32f)
            if (p1 != null && p1.size == 2) {
                sx1 = p1[0]
                sy1 = p1[1]
                snap1 = true
            }
        }
        selectionBoxOverlay.setCutLine(sx0, sy0, sx1, sy1, snap0, snap1, snapRes.locked, snapRes.color, snapRes.label)
    }

    private fun enterKnifeCutMode() {
        knifeCutActive = true
        knifeStrokeActive = false
        knifeProjAxes = null
        viewport.knifeCutMode = true
        syncBoxSelectAllowed()
        tvModalStatus.text = getString(R.string.modal_knife_cut_hint)
        btnModalConfirm.visibility = View.GONE
        btnModalDefault.visibility = View.GONE
        btnKnifeAngleSnap.visibility = View.VISIBLE
        btnKnifeAngleSnap.isSelected = knifeAngleSnap
        btnKnifeSnap.visibility = View.VISIBLE
        updateKnifeSnapButtonUI()
        updateActiveEditToolUI(null, true)
        modalHudBar.visibility = View.VISIBLE
        modalActionBar.visibility = View.VISIBLE
    }

    private fun exitKnifeCutMode() {
        knifeCutActive = false
        knifeStrokeActive = false
        knifeProjAxes = null
        viewport.knifeCutMode = false
        selectionBoxOverlay.clearCutLine()
        btnModalConfirm.visibility = View.VISIBLE
        btnModalDefault.visibility = View.VISIBLE
        btnKnifeAngleSnap.visibility = View.GONE
        btnKnifeSnap.visibility = View.GONE
        updateActiveEditToolUI(null, false)
        if (!modalActive) {
            modalHudBar.visibility = View.GONE
            modalActionBar.visibility = View.GONE
        }
        syncBoxSelectAllowed()
    }

    private fun resetOrDefaultModalOp() {
        viewport.queueEvent {
            val handled = EngineBridge.nativeResetModalOpToDefault()
            val info = EngineBridge.nativeGetModalInfo()
            viewport.requestRender()
            runOnUiThread {
                if (handled) {
                    updateModalHud(info)
                    syncLastOpPanel()
                    refreshStateFromEngine()
                }
            }
        }
    }

    private fun showDeleteOrDissolveMenu(anchor: View) {
        if (currentMode == EngineBridge.MODE_OBJECT || currentMode == EngineBridge.MODE_PAINT) {
            viewport.postEngineAction({ EngineBridge.nativeDeleteSelected() })
            return
        }
        val delRes = when (currentMode) {
            EngineBridge.MODE_VERTEX -> R.string.delete_vertices
            EngineBridge.MODE_EDGE -> R.string.delete_edges
            else -> R.string.delete_faces
        }
        val disRes = when (currentMode) {
            EngineBridge.MODE_VERTEX -> R.string.dissolve_vertices
            EngineBridge.MODE_EDGE -> R.string.dissolve_edges
            else -> R.string.dissolve_faces
        }
        val popup = PopupMenu(this, anchor)
        popup.menu.add(0, 0, 0, getString(delRes))
        popup.menu.add(0, 1, 1, getString(disRes))
        popup.setOnMenuItemClickListener { item ->
            when (item.itemId) {
                0 -> viewport.postEngineAction({ EngineBridge.nativeDeleteSelected() })
                1 -> runDissolve()
            }
            true
        }
        popup.show()
    }

    private fun runDissolve() {
        viewport.queueEvent {
            val ok = EngineBridge.nativeDissolveSelected()
            viewport.requestRender()
            runOnUiThread {
                if (!ok) {
                    Toast.makeText(this, R.string.msg_dissolve_failed, Toast.LENGTH_SHORT).show()
                } else {
                    adjustLastOpPanel.visibility = View.GONE
                    currentLastOpKind = EngineBridge.LAST_OP_NONE
                }
                refreshStateFromEngine()
            }
        }
    }

    private fun setXRayEnabled(enabled: Boolean) {
        xrayEnabled = enabled
        btnXRay.isSelected = enabled
        viewport.postEngineAction({ EngineBridge.nativeSetXRay(enabled) }, false)
    }

    private fun setWireframeEnabled(enabled: Boolean) {
        wireframeEnabled = enabled
        btnWireframeTop.isSelected = enabled
        viewport.postEngineAction({ EngineBridge.nativeSetWireframe(enabled) }, false)
    }

    private fun updateOrthoButtonUI(enabled: Boolean) {
        orthoEnabled = enabled
        btnOrtho.isSelected = enabled
        btnOrtho.setText(if (enabled) R.string.action_ortho else R.string.action_persp)
        btnOrtho.setTypeface(null, if (enabled) Typeface.BOLD else Typeface.NORMAL)
    }

    private fun updateModeChipUI(activeMode: Int) {
        val inEditMode = activeMode == EngineBridge.MODE_VERTEX ||
            activeMode == EngineBridge.MODE_EDGE ||
            activeMode == EngineBridge.MODE_FACE
        if (inEditMode) {
            lastEditSubMode = activeMode
        }
        btnModeEdit.isSelected = inEditMode
        btnModeEdit.setTypeface(null, if (inEditMode) Typeface.BOLD else Typeface.NORMAL)
        editSubModeGroup.visibility = if (inEditMode) View.VISIBLE else View.GONE
        leftEditToolsGroup.visibility = if (inEditMode) View.VISIBLE else View.GONE
        leftObjectToolsGroup.visibility = if (activeMode == EngineBridge.MODE_OBJECT) View.VISIBLE else View.GONE
        val inSculpt = (activeMode == EngineBridge.MODE_SCULPT)
        val inPaint = (activeMode == EngineBridge.MODE_PAINT)
        leftSculptToolsGroup.visibility = if (inSculpt) View.VISIBLE else View.GONE
        leftSelectDivider.visibility = if (inSculpt) View.GONE else View.VISIBLE
        leftSelectToolsGroup.visibility = if (inSculpt) View.GONE else View.VISIBLE
        transformToolsFloatingBar.visibility = if (inSculpt || inPaint) View.GONE else View.VISIBLE
        viewport.sculptModeActive = inSculpt

        for ((mode, btn) in modeButtons) {
            val active = (mode == activeMode)
            btn.isSelected = active
            btn.setTypeface(null, if (active) Typeface.BOLD else Typeface.NORMAL)
        }
    }

    private fun setupSculptControls() {
        for ((brush, btn) in sculptBrushButtons) {
            btn.setOnClickListener {
                sculptBrush = brush
                updateSculptUI()
                viewport.queueEvent { EngineBridge.nativeSetSculptBrush(brush) }
            }
        }
        btnSculptInvert.setOnClickListener {
            sculptInvert = !sculptInvert
            updateSculptUI()
            syncSculptParamsToEngine()
        }
        btnSculptSymX.setOnClickListener {
            sculptSymX = !sculptSymX
            updateSculptUI()
            syncSculptParamsToEngine()
        }
        scrubSculptRadius.configure(
            getString(R.string.param_sculpt_radius), 0.05f, 1.50f, 0.05f, sculptRadius,
            isInteger = false, format = "%.2f", default = 0.30f
        )
        scrubSculptRadius.onValueChanged = { value, _ ->
            sculptRadius = value.coerceIn(0.05f, 1.50f)
            syncSculptParamsToEngine()
        }
        scrubSculptStrength.configure(
            getString(R.string.param_sculpt_strength), 0.05f, 1.00f, 0.05f, sculptStrength,
            isInteger = false, format = "%.2f", default = 0.50f
        )
        scrubSculptStrength.onValueChanged = { value, _ ->
            sculptStrength = value.coerceIn(0.05f, 1.00f)
            syncSculptParamsToEngine()
        }
        btnSculptSubdiv.setOnClickListener {
            viewport.postEngineAction({ EngineBridge.nativeSubdivideEx(1, 0.5f) }, true)
        }
        updateSculptUI()
    }

    private fun updateSculptUI() {
        for ((brush, btn) in sculptBrushButtons) {
            val active = (brush == sculptBrush)
            btn.isSelected = active
            btn.setTypeface(null, if (active) Typeface.BOLD else Typeface.NORMAL)
        }
        btnSculptInvert.isSelected = sculptInvert
        btnSculptInvert.setTypeface(null, if (sculptInvert) Typeface.BOLD else Typeface.NORMAL)
        btnSculptInvert.text = getString(if (sculptInvert) R.string.sculpt_sub else R.string.sculpt_add)
        btnSculptSymX.isSelected = sculptSymX
        btnSculptSymX.setTypeface(null, if (sculptSymX) Typeface.BOLD else Typeface.NORMAL)
    }

    private fun syncSculptParamsToEngine() {
        val r = sculptRadius
        val s = sculptStrength
        val inv = sculptInvert
        val sym = sculptSymX
        viewport.queueEvent {
            EngineBridge.nativeSetSculptParams(r, s, inv, sym)
            viewport.requestRender()
        }
    }

    private fun updateToolButtonUI(activeTool: Int) {
        for ((tool, btn) in toolButtons) {
            val active = (tool == activeTool)
            btn.isSelected = active
            btn.setTypeface(null, if (active) Typeface.BOLD else Typeface.NORMAL)
        }
    }

    private fun updateActiveEditToolUI(modalOp: String?, knifeActive: Boolean) {
        val extrudeActive = modalOp?.startsWith("EXTRUDE") == true
        val insetActive = (modalOp == "INSET")
        val bevelActive = (modalOp == "BEVEL")
        val loopActive = (modalOp == "LOOP_CUT" || modalOp == "LOOP_CUT_PICK")

        btnOpExtrude.isSelected = extrudeActive
        btnOpInset.isSelected = insetActive
        btnOpBevel.isSelected = bevelActive
        btnOpConnectCut.isSelected = knifeActive
        btnOpLoopCut.isSelected = loopActive

        btnOpExtrude.setTypeface(null, if (extrudeActive) Typeface.BOLD else Typeface.NORMAL)
        btnOpInset.setTypeface(null, if (insetActive) Typeface.BOLD else Typeface.NORMAL)
        btnOpBevel.setTypeface(null, if (bevelActive) Typeface.BOLD else Typeface.NORMAL)
        btnOpConnectCut.setTypeface(null, if (knifeActive) Typeface.BOLD else Typeface.NORMAL)
        btnOpLoopCut.setTypeface(null, if (loopActive) Typeface.BOLD else Typeface.NORMAL)
    }

    private fun refreshStateFromEngine() {
        viewport.queueEvent {
            val jsonStr = try {
                EngineBridge.nativeGetStateJson()
            } catch (_: Throwable) {
                ""
            }
            if (jsonStr.isNotEmpty()) {
                runOnUiThread { applyStateJson(jsonStr) }
            }
        }
    }

    private fun startModalOp(opKind: Int) {
        viewport.queueEvent {
            val started = EngineBridge.nativeBeginModalOp(opKind)
            val info = if (started) EngineBridge.nativeGetModalInfo() else ""
            viewport.requestRender()
            runOnUiThread {
                if (!started) {
                    val msgRes = when (opKind) {
                        EngineBridge.MODAL_BEVEL -> R.string.modal_need_edge_or_face
                        EngineBridge.MODAL_LOOP_CUT -> R.string.modal_need_quad
                        else -> R.string.modal_need_face
                    }
                    Toast.makeText(this, msgRes, Toast.LENGTH_SHORT).show()
                    modalHudBar.visibility = View.GONE
                    activeModalOpKind = EngineBridge.MODAL_NONE
                } else {
                    activeModalOpKind = opKind
                    updateModalHud(info)
                }
                refreshStateFromEngine()
            }
        }
    }

    private fun showSelectionMenu(anchor: View) {
        val popup = PopupMenu(this, anchor)
        popup.menu.add(0, 0, 0, getString(R.string.sel_loop))
        popup.menu.add(0, 1, 1, getString(R.string.sel_ring))
        popup.menu.add(0, 2, 2, getString(R.string.sel_linked))
        popup.menu.add(0, 3, 3, getString(R.string.sel_grow))
        popup.menu.add(0, 4, 4, getString(R.string.sel_shrink))
        popup.menu.add(0, 5, 5, getString(R.string.sel_all))
        popup.menu.add(0, 6, 6, getString(R.string.sel_invert))
        popup.menu.add(0, 7, 7, getString(R.string.sel_clear))
        popup.setOnMenuItemClickListener { item ->
            when (item.itemId) {
                0 -> runSelectionAction { EngineBridge.nativeSelectLoop() }
                1 -> runSelectionAction { EngineBridge.nativeSelectEdgeRing() }
                2 -> runSelectionAction { EngineBridge.nativeSelectLinked() }
                3 -> runSelectionAction { EngineBridge.nativeGrowSelection() }
                4 -> runSelectionAction { EngineBridge.nativeShrinkSelection() }
                5 -> viewport.postEngineAction({ EngineBridge.nativeSelectAll() })
                6 -> viewport.postEngineAction({ EngineBridge.nativeInvertSelection() })
                7 -> viewport.postEngineAction({ EngineBridge.nativeClearSelection() })
            }
            true
        }
        popup.show()
    }

    private fun runSelectionAction(action: () -> Boolean) {
        viewport.queueEvent {
            val ok = action()
            viewport.requestRender()
            runOnUiThread {
                if (!ok) {
                    Toast.makeText(this, R.string.msg_select_need_elem, Toast.LENGTH_SHORT).show()
                }
                refreshStateFromEngine()
            }
        }
    }

    private fun performFill() {
        viewport.queueEvent {
            val ok = EngineBridge.nativeFillSelected()
            viewport.requestRender()
            runOnUiThread {
                if (!ok) {
                    Toast.makeText(this, R.string.msg_fill_failed, Toast.LENGTH_SHORT).show()
                }
                refreshStateFromEngine()
            }
        }
    }

    private fun runMergeByDistance(threshold: Float) {
        viewport.queueEvent {
            val removed = EngineBridge.nativeMergeByDistance(threshold)
            viewport.requestRender()
            runOnUiThread {
                val msg = if (removed > 0) {
                    getString(R.string.msg_merged_count, removed)
                } else {
                    getString(R.string.msg_merged_none)
                }
                Toast.makeText(this, msg, Toast.LENGTH_SHORT).show()
                refreshStateFromEngine()
            }
        }
    }

    private fun showMergeByDistanceDialog() {
        val density = resources.displayMetrics.density
        val pad = (18f * density).toInt()
        var currentThreshold = 0.025f

        val container = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, (14f * density).toInt(), pad, (10f * density).toInt())
        }

        val scrub = ScrubNumberView(this).apply {
            configure(
                label = getString(R.string.param_distance),
                min = 0.001f,
                max = 0.500f,
                step = 0.005f,
                current = currentThreshold,
                isInteger = false,
                format = "%.3f"
            )
            onValueChanged = { value, _ -> currentThreshold = value }
        }
        container.addView(
            scrub,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                (42f * density).toInt()
            )
        )

        scrub.applyTheme(currentThemeTokens)
        val dlg = AlertDialog.Builder(this, R.style.KorbeloDialogTheme)
            .setTitle(R.string.merge_distance_title)
            .setView(container)
            .setPositiveButton(R.string.merge_apply) { _, _ ->
                runMergeByDistance(currentThreshold)
            }
            .setNegativeButton(R.string.dialog_cancel, null)
            .create()
        dlg.show()
        StudioTheme.styleAlertDialog(dlg, currentThemeTokens, density)
    }

    private fun updateGizmoHud(info: String) {
        if (info.isBlank()) {
            gizmoHudBar.visibility = View.GONE
            return
        }
        val parts = info.split("|")
        val op = parts.getOrNull(0) ?: ""
        val axis = parts.getOrNull(1) ?: ""
        val value = parts.getOrNull(2) ?: ""
        val opLabel = when (op) {
            "ROTATE" -> getString(R.string.tool_rotate)
            "MOVE" -> getString(R.string.tool_move)
            "SCALE" -> getString(R.string.tool_scale)
            else -> op
        }
        val snapTag = if (snapToggleOn || ctrlKeyHeld) " (${getString(R.string.mod_snap)})" else ""
        tvGizmoHud.text = "$opLabel $axis: $value$snapTag"
        gizmoHudBar.visibility = View.VISIBLE
    }

    private fun updateModalHud(info: String) {
        if (info.isBlank()) {
            val wasActive = modalActive
            modalActive = false
            modalLoopCutBarActive = false
            modalInsetBarActive = false
            viewport.modalActive = false
            syncBoxSelectAllowed()
            modalHudBar.visibility = View.GONE
            modalActionBar.visibility = View.GONE
            modalLoopCutBar.visibility = View.GONE
            modalInsetBar.visibility = View.GONE
            updateActiveEditToolUI(null, knifeCutActive)
            if (wasActive) {
                syncLastOpPanel()
            }
            return
        }
        modalActive = true
        viewport.modalActive = true
        syncBoxSelectAllowed()
        adjustLastOpPanel.visibility = View.GONE
        val parts = info.split("|")
        val op = parts.getOrNull(0)
        updateActiveEditToolUI(op, false)
        if (op == "LOOP_CUT_PICK") {
            modalLoopCutBarActive = false
            modalInsetBarActive = false
            modalLoopCutBar.visibility = View.GONE
            modalInsetBar.visibility = View.GONE
            btnModalDefault.visibility = View.GONE
            btnModalConfirm.visibility = View.GONE
            tvModalStatus.text = getString(R.string.modal_loop_cut_pick)
            modalHudBar.visibility = View.VISIBLE
            modalActionBar.visibility = View.VISIBLE
            return
        }
        btnModalDefault.visibility = View.VISIBLE
        btnModalConfirm.visibility = View.VISIBLE
        btnModalDefault.setText(
            when (op) {
                "LOOP_CUT" -> R.string.modal_default_center
                "EXTRUDE", "EXTRUDE_NORMALS", "EXTRUDE_INDIVIDUAL" -> R.string.modal_default_zero
                else -> R.string.modal_default_reset
            }
        )
        if (op == "LOOP_CUT") {
            if (!modalLoopCutBarActive) {
                modalLoopCutBarActive = true
                scrubModalLoopSpread.setValue(0f)
                scrubModalLoopSegs.setValue(1f)
                scrubModalLoopSegs.visibility = View.GONE
            }
            modalLoopCutBar.visibility = View.VISIBLE
        } else {
            modalLoopCutBarActive = false
            modalLoopCutBar.visibility = View.GONE
        }
        val value = parts.getOrNull(1) ?: "0.00"
        if (op == "INSET") {
            suppressModalInsetCallback = true
            if (!modalInsetBarActive) {
                modalInsetBarActive = true
                modalInsetIndividual = false
                btnModalInsetIndividual.isSelected = false
                scrubModalInsetDepth.setValue(0f)
            }
            val parsedThickness = value.toFloatOrNull()
            if (parsedThickness != null) {
                scrubModalInsetThickness.setValue(parsedThickness.coerceIn(0.01f, 0.95f))
            }
            suppressModalInsetCallback = false
            modalInsetBar.visibility = View.VISIBLE
        } else {
            modalInsetBarActive = false
            modalInsetBar.visibility = View.GONE
        }
        val label = when (op) {
            "EXTRUDE" -> getString(R.string.ctx_extrude)
            "EXTRUDE_NORMALS" -> getString(R.string.ctx_extrude_normals)
            "EXTRUDE_INDIVIDUAL" -> getString(R.string.ctx_extrude_ind)
            "EXTRUDE_SCALE" -> getString(R.string.ctx_extrude_scale)
            "INSET" -> getString(R.string.op_inset)
            "BEVEL" -> getString(R.string.op_bevel)
            "LOOP_CUT" -> getString(R.string.op_loop_cut)
            else -> op ?: ""
        }
        tvModalStatus.text = getString(R.string.modal_drag_hint, label, value)
        modalHudBar.visibility = View.VISIBLE
        modalActionBar.visibility = View.VISIBLE
    }

    private fun syncModifiersToEngine() {
        val effectiveSnap = snapToggleOn || ctrlKeyHeld
        val effectivePrec = precisionToggleOn || knifeShiftHeld
        btnModSnap.isSelected = effectiveSnap
        btnModSnap.setTypeface(null, if (effectiveSnap) Typeface.BOLD else Typeface.NORMAL)
        btnModPrecision.isSelected = effectivePrec
        btnModPrecision.setTypeface(null, if (effectivePrec) Typeface.BOLD else Typeface.NORMAL)
        viewport.queueEvent {
            EngineBridge.nativeSetSnapIncrement(effectiveSnap)
            EngineBridge.nativeSetPrecisionMod(effectivePrec)
        }
    }

    private fun setLeftDrawerVisible(visible: Boolean) {
        if (isPhone && visible) {
            if (rightDrawer.visibility == View.VISIBLE) {
                setRightDrawerVisible(false)
            }
            if (transformPanelExpanded) {
                setTransformPanelExpanded(false)
            }
        }
        leftToolbarScroll.visibility = if (visible) View.VISIBLE else View.GONE
        btnToggleTools.isSelected = visible
        btnToggleTools.setTypeface(null, if (visible) Typeface.BOLD else Typeface.NORMAL)
        val density = resources.displayMetrics.density
        val startMargin = if (isPhone) {
            if (visible) (184f * density).toInt() else (6f * density).toInt()
        } else {
            if (visible) (194f * density).toInt() else (8f * density).toInt()
        }
        (tvPerfHud.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.marginStart = startMargin
            tvPerfHud.layoutParams = lp
        }
        (modalHudBar.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.marginStart = startMargin
            modalHudBar.layoutParams = lp
        }
        (adjustLastOpPanel.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.marginStart = startMargin
            adjustLastOpPanel.layoutParams = lp
        }
    }

    private fun setRightDrawerVisible(visible: Boolean) {
        if (isPhone && visible) {
            if (leftToolbarScroll.visibility == View.VISIBLE) {
                setLeftDrawerVisible(false)
            }
            if (transformPanelExpanded) {
                setTransformPanelExpanded(false)
            }
        }
        rightDrawer.visibility = if (visible) View.VISIBLE else View.GONE
        btnTogglePanel.isSelected = visible
        btnTogglePanel.setTypeface(null, if (visible) Typeface.BOLD else Typeface.NORMAL)
        val density = resources.displayMetrics.density
        val openEnd = if (isPhone) (200f * density).toInt() else (260f * density).toInt()
        val closedBarEnd = if (isPhone) (6f * density).toInt() else (8f * density).toInt()
        val closedPanelEnd = if (isPhone) (6f * density).toInt() else (10f * density).toInt()
        (cameraQuickBar.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.marginEnd = if (visible) openEnd else closedBarEnd
            cameraQuickBar.layoutParams = lp
        }
        (orientationGizmo.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.marginEnd = if (visible) openEnd else closedBarEnd
            orientationGizmo.layoutParams = lp
        }
        (transformFloatingPanel.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.marginEnd = if (visible) openEnd else closedPanelEnd
            transformFloatingPanel.layoutParams = lp
        }
        (transformToolsFloatingBar.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.marginEnd = if (visible) openEnd else closedPanelEnd
            transformToolsFloatingBar.layoutParams = lp
        }
    }

    private fun setTransformPanelExpanded(expanded: Boolean) {
        if (isPhone && expanded) {
            if (leftToolbarScroll.visibility == View.VISIBLE) {
                setLeftDrawerVisible(false)
            }
            if (rightDrawer.visibility == View.VISIBLE) {
                setRightDrawerVisible(false)
            }
        }
        transformPanelExpanded = expanded
        val drawerVisible = rightDrawer.visibility == View.VISIBLE
        val density = resources.displayMetrics.density
        val openEnd = if (isPhone) (200f * density).toInt() else (260f * density).toInt()
        val closedEnd = if (isPhone) (6f * density).toInt() else (10f * density).toInt()
        (transformFloatingPanel.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.marginEnd = if (drawerVisible) openEnd else closedEnd
            transformFloatingPanel.layoutParams = lp
        }
        transformFloatingPanel.visibility = if (expanded) View.VISIBLE else View.GONE
        btnToggleTransform.isSelected = expanded
        btnToggleTransform.setTypeface(null, if (expanded) Typeface.BOLD else Typeface.NORMAL)
    }

    private fun setFocusMode(enabled: Boolean) {
        if (enabled == focusModeActive) return
        focusModeActive = enabled
        if (enabled) {
            savedLeftVisible = leftToolbarScroll.visibility == View.VISIBLE
            savedRightVisible = rightDrawer.visibility == View.VISIBLE
            savedTransformVisible = transformFloatingPanel.visibility == View.VISIBLE
            savedCameraBarVisible = cameraQuickBar.visibility == View.VISIBLE
            savedGizmoVisible = orientationGizmo.visibility == View.VISIBLE
            savedTransformToolsVisible = transformToolsFloatingBar.visibility == View.VISIBLE
            savedPerfHudVisible = tvPerfHud.visibility == View.VISIBLE

            topHeaderBar.visibility = View.GONE
            leftToolbarScroll.visibility = View.GONE
            rightDrawer.visibility = View.GONE
            transformFloatingPanel.visibility = View.GONE
            cameraQuickBar.visibility = View.GONE
            orientationGizmo.visibility = View.GONE
            transformToolsFloatingBar.visibility = View.GONE
            tvPerfHud.visibility = View.GONE
            btnExitFocus.visibility = View.VISIBLE
        } else {
            btnExitFocus.visibility = View.GONE
            topHeaderBar.visibility = View.VISIBLE
            leftToolbarScroll.visibility = if (savedLeftVisible) View.VISIBLE else View.GONE
            rightDrawer.visibility = if (savedRightVisible) View.VISIBLE else View.GONE
            transformFloatingPanel.visibility = if (savedTransformVisible) View.VISIBLE else View.GONE
            cameraQuickBar.visibility = if (savedCameraBarVisible) View.VISIBLE else View.GONE
            orientationGizmo.visibility = if (savedGizmoVisible) View.VISIBLE else View.GONE
            transformToolsFloatingBar.visibility = if (savedTransformToolsVisible) View.VISIBLE else View.GONE
            tvPerfHud.visibility = if (savedPerfHudVisible) View.VISIBLE else View.GONE
        }
    }

    private fun applyPhoneResponsiveLayout() {
        val d = resources.displayMetrics.density
        fun px(dp: Float): Int = (dp * d).toInt()

        btnToggleTools.visibility = View.VISIBLE

        // Compact top bar (~40dp height, ~34dp buttons, ~2dp margins, 11sp text)
        topHeaderBar.layoutParams = topHeaderBar.layoutParams.apply { height = px(40f) }
        topHeaderBar.setPadding(px(2f), 0, px(2f), 0)
        fun compactTopTree(v: View) {
            when (v) {
                is Button -> {
                    v.layoutParams = (v.layoutParams as? ViewGroup.MarginLayoutParams)?.apply {
                        height = px(34f)
                        marginStart = px(2f)
                        marginEnd = px(2f)
                    } ?: v.layoutParams
                    v.minHeight = px(34f)
                    v.minWidth = px(34f)
                    v.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f)
                    v.setPadding(px(6f), 0, px(6f), 0)
                }
                is ImageButton -> {
                    v.layoutParams = (v.layoutParams as? ViewGroup.MarginLayoutParams)?.apply {
                        width = px(34f)
                        height = px(34f)
                        marginStart = px(2f)
                        marginEnd = px(2f)
                    } ?: v.layoutParams
                    v.setPadding(px(8f), px(8f), px(8f), px(8f))
                }
                is ViewGroup -> {
                    for (i in 0 until v.childCount) compactTopTree(v.getChildAt(i))
                }
                else -> {
                    val lp = v.layoutParams as? ViewGroup.MarginLayoutParams
                    if (lp != null && lp.width <= px(2f)) {
                        lp.height = px(18f)
                        lp.marginStart = px(2f)
                        lp.marginEnd = px(2f)
                        v.layoutParams = lp
                    }
                }
            }
        }
        compactTopTree(topHeaderBar)

        fun compactPanelButtons(v: View, btnH: Float, textSp: Float) {
            when (v) {
                is Button -> {
                    v.layoutParams = (v.layoutParams as? ViewGroup.MarginLayoutParams)?.apply {
                        height = px(btnH)
                        marginStart = px(2f)
                        marginEnd = px(2f)
                        topMargin = minOf(topMargin, px(2f))
                        bottomMargin = minOf(bottomMargin, px(2f))
                    } ?: v.layoutParams
                    v.minHeight = px(btnH)
                    v.minWidth = px(30f)
                    v.setTextSize(TypedValue.COMPLEX_UNIT_SP, textSp)
                    v.setPadding(px(5f), 0, px(5f), 0)
                }
                is ViewGroup -> {
                    for (i in 0 until v.childCount) compactPanelButtons(v.getChildAt(i), btnH, textSp)
                }
            }
        }

        // Compact Left Tool Drawer (180dp, starts closed)
        (leftToolbarScroll.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.width = px(180f)
            lp.topMargin = px(40f)
            leftToolbarScroll.layoutParams = lp
        }
        (leftToolbarScroll as? ViewGroup)?.getChildAt(0)?.setPadding(px(4f), px(4f), px(4f), px(4f))
        compactPanelButtons(leftToolbarScroll, 34f, 10.5f)

        // Compact Right Inspector Drawer (196dp, starts closed)
        (rightDrawer.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.width = px(196f)
            lp.topMargin = px(40f)
            rightDrawer.layoutParams = lp
        }
        (rightDrawer as? ViewGroup)?.getChildAt(0)?.setPadding(px(6f), px(6f), px(6f), px(6f))
        compactPanelButtons(rightDrawer, 34f, 10.5f)

        // Compact Camera Quick Bar
        (cameraQuickBar.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.height = px(34f)
            lp.topMargin = px(44f)
            cameraQuickBar.layoutParams = lp
        }
        compactPanelButtons(cameraQuickBar, 30f, 10.5f)

        // Compact Orientation Gizmo (below cameraQuickBar, no overlap)
        (orientationGizmo.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.width = px(60f)
            lp.height = px(60f)
            lp.topMargin = px(82f)
            orientationGizmo.layoutParams = lp
        }

        // Compact Perf HUD & Modal / Gizmo HUDs (no collision on phone)
        (tvPerfHud.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.topMargin = px(44f)
            tvPerfHud.layoutParams = lp
        }
        tvPerfHud.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10.5f)
        tvPerfHud.setPadding(px(6f), px(2f), px(6f), px(2f))

        (gizmoHudBar.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.height = px(32f)
            lp.topMargin = px(44f)
            gizmoHudBar.layoutParams = lp
        }
        tvGizmoHud.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f)

        (modalHudBar.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.height = px(36f)
            lp.topMargin = px(70f)
            modalHudBar.layoutParams = lp
        }

        // Compact Adjust Last Op Panel
        (adjustLastOpPanel.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.width = px(240f)
            lp.bottomMargin = px(6f)
            adjustLastOpPanel.layoutParams = lp
        }

        // Compact Floating Transform Panel & Tools Bar
        (transformFloatingPanel.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.width = px(196f)
            lp.topMargin = px(44f)
            lp.bottomMargin = px(86f)
            transformFloatingPanel.layoutParams = lp
        }
        (transformToolsFloatingBar.layoutParams as ViewGroup.MarginLayoutParams).let { lp ->
            lp.width = px(152f)
            lp.bottomMargin = px(6f)
            transformToolsFloatingBar.layoutParams = lp
        }
        transformToolsFloatingBar.setPadding(px(4f), px(4f), px(4f), px(4f))
        compactPanelButtons(transformToolsFloatingBar, 32f, 10.5f)

        // Start with all drawers closed on phone for unobstructed 3D viewport
        setLeftDrawerVisible(false)
        setRightDrawerVisible(false)
        setTransformPanelExpanded(false)
    }

    private fun setupTransformPanel() {
        setTransformPanelExpanded(false)
        btnToggleTransform.setOnClickListener {
            setTransformPanelExpanded(!transformPanelExpanded)
        }
        btnTransformClose.setOnClickListener {
            setTransformPanelExpanded(false)
        }
        btnTransformReset.setOnClickListener {
            suppressTransformScrub = true
            scrubLocX.setValue(0f); scrubLocY.setValue(0f); scrubLocZ.setValue(0f)
            scrubRotX.setValue(0f); scrubRotY.setValue(0f); scrubRotZ.setValue(0f)
            scrubScaleX.setValue(1f); scrubScaleY.setValue(1f); scrubScaleZ.setValue(1f)
            suppressTransformScrub = false
            viewport.postEngineAction({
                EngineBridge.nativeSetActiveTransform(0f, 0f, 0f, 0f, 0f, 0f, 1f, 1f, 1f, true)
            }, true)
        }

        val locScrubs = listOf("X" to scrubLocX, "Y" to scrubLocY, "Z" to scrubLocZ)
        for ((axis, sc) in locScrubs) {
            sc.configure(axis, -100f, 100f, 0.05f, 0f, isInteger = false, format = "%.2f", default = 0f, scrubSpan = 4f)
        }
        val rotScrubs = listOf("X" to scrubRotX, "Y" to scrubRotY, "Z" to scrubRotZ)
        for ((axis, sc) in rotScrubs) {
            sc.configure(axis, -360f, 360f, 1f, 0f, isInteger = false, format = "%.0f", suffix = "°", default = 0f, scrubSpan = 180f)
        }
        val scaleScrubs = listOf("X" to scrubScaleX, "Y" to scrubScaleY, "Z" to scrubScaleZ)
        for ((axis, sc) in scaleScrubs) {
            sc.configure(axis, 0.05f, 50f, 0.05f, 1f, isInteger = false, format = "%.2f", default = 1f, scrubSpan = 2f)
        }

        val onAnyChanged: (Float, Boolean) -> Unit = { _, isFinal ->
            if (!suppressTransformScrub) {
                val pushUndo = !transformUndoPushed
                if (pushUndo) transformUndoPushed = true
                if (isFinal) transformUndoPushed = false
                val px = scrubLocX.getValue()
                val py = scrubLocY.getValue()
                val pz = scrubLocZ.getValue()
                val rx = scrubRotX.getValue()
                val ry = scrubRotY.getValue()
                val rz = scrubRotZ.getValue()
                val sx = scrubScaleX.getValue()
                val sy = scrubScaleY.getValue()
                val sz = scrubScaleZ.getValue()
                viewport.queueEvent {
                    EngineBridge.nativeSetActiveTransform(px, py, pz, rx, ry, rz, sx, sy, sz, pushUndo)
                    viewport.requestRender()
                }
            }
        }
        for (sc in listOf(scrubLocX, scrubLocY, scrubLocZ, scrubRotX, scrubRotY, scrubRotZ, scrubScaleX, scrubScaleY, scrubScaleZ)) {
            sc.onValueChanged = onAnyChanged
        }
    }

    private fun applyStateJson(jsonStr: String) {
        try {
            val root = JSONObject(jsonStr)
            val stats = root.optJSONObject("stats")
            val objCount = stats?.optInt("objectCount", 0) ?: root.optJSONArray("objects")?.length() ?: 0
            val vertCount = stats?.optInt("totalVertices", 0) ?: 0
            val faceCount = stats?.optInt("totalFaces", 0) ?: 0
            val triCount = stats?.optInt("totalTriangles", 0) ?: 0
            tvStats.text = getString(R.string.stats_format, objCount, vertCount, faceCount, triCount)

            activeObjectId = root.optInt("activeObjectId", root.optInt("activeId", -1))

            root.optJSONObject("activeTransform")?.let { tf ->
                if (!transformUndoPushed) {
                    suppressTransformScrub = true
                    tf.optJSONArray("pos")?.let { a ->
                        if (a.length() >= 3) {
                            scrubLocX.setValue(a.optDouble(0, 0.0).toFloat())
                            scrubLocY.setValue(a.optDouble(1, 0.0).toFloat())
                            scrubLocZ.setValue(a.optDouble(2, 0.0).toFloat())
                        }
                    }
                    tf.optJSONArray("rot")?.let { a ->
                        if (a.length() >= 3) {
                            scrubRotX.setValue(a.optDouble(0, 0.0).toFloat())
                            scrubRotY.setValue(a.optDouble(1, 0.0).toFloat())
                            scrubRotZ.setValue(a.optDouble(2, 0.0).toFloat())
                        }
                    }
                    tf.optJSONArray("scale")?.let { a ->
                        if (a.length() >= 3) {
                            scrubScaleX.setValue(a.optDouble(0, 1.0).toFloat())
                            scrubScaleY.setValue(a.optDouble(1, 1.0).toFloat())
                            scrubScaleZ.setValue(a.optDouble(2, 1.0).toFloat())
                        }
                    }
                    suppressTransformScrub = false
                }
            }

            suppressSwitchCallbacks = true
            if (root.has("wireframe")) {
                val wf = root.optBoolean("wireframe", false)
                wireframeEnabled = wf
                btnWireframeTop.isSelected = wf
            }
            if (root.has("orthographic")) {
                updateOrthoButtonUI(root.optBoolean("orthographic", false))
            }

            if (root.has("selectionMode")) {
                val mode = root.optInt("selectionMode", currentMode)
                if (mode != currentMode) {
                    currentMode = mode
                    updateModeChipUI(mode)
                }
            }

            if (root.has("selectedEdgeCrease")) {
                val crease = root.optDouble("selectedEdgeCrease", 0.0).toFloat().coerceIn(0f, 1f)
                scrubEdgeCrease.setValue(crease)
            }

            val objects = root.optJSONArray("objects") ?: JSONArray()
            rebuildOutliner(objects)
            suppressSwitchCallbacks = false
        } catch (_: Throwable) {
            suppressSwitchCallbacks = false
        }
    }

    private fun rebuildOutliner(objects: JSONArray) {
        outlinerContainer.removeAllViews()
        val exportList = mutableListOf<ExportSceneObject>()
        val density = resources.displayMetrics.density
        val rowHeight = (42f * density).toInt()
        val btnSize = (40f * density).toInt()
        val padH = (2f * density).toInt()
        val iconPad = (11f * density).toInt()
        val tokens = currentThemeTokens
        val textPrimary = tokens.text
        val textSecondary = tokens.textMuted
        val accentText = tokens.accentText
        val iconTint = ColorStateList.valueOf(tokens.text)

        for (i in 0 until objects.length()) {
            val obj = objects.optJSONObject(i) ?: continue
            val id = obj.optInt("id", -1)
            val name = obj.optString("name", "Obje $id")
            val visible = obj.optBoolean("visible", true)
            val selected = obj.optBoolean("active", id == activeObjectId)
            exportList.add(ExportSceneObject(id, name, visible, selected))
            val mirrorX = obj.optBoolean("mirrorX", false)
            val smooth = obj.optBoolean("smooth", obj.optBoolean("smoothShading", false))
            val autoSmoothAngle = obj.optDouble("autoSmoothAngle", 35.0).toFloat().coerceIn(0f, 180f)
            val solEnabled = obj.optBoolean("solidifyEnabled", false)
            val solThickness = obj.optDouble("solidifyThickness", 0.08).toFloat().coerceIn(0.005f, 2.0f)
            val ssEnabled = obj.optBoolean("subsurfEnabled", false)
            val ssLevels = obj.optInt("subsurfLevels", 1).coerceIn(0, 4)
            val ssSimple = obj.optBoolean("subsurfSimple", false)
            val arrEnabled = obj.optBoolean("arrayEnabled", false)
            val arrCount = obj.optInt("arrayCount", 3).coerceIn(1, 20)
            val arrOff = obj.optJSONArray("arrayOffset")
            val arrOx = arrOff?.optDouble(0, 1.5)?.toFloat() ?: 1.5f
            val arrOy = arrOff?.optDouble(1, 0.0)?.toFloat() ?: 0f
            val arrOz = arrOff?.optDouble(2, 0.0)?.toFloat() ?: 0f

            if (selected) {
                switchMirrorX.isChecked = mirrorX
                switchSmooth.isChecked = smooth
                activeAutoSmoothAngle = autoSmoothAngle
                scrubAutoSmoothAngle.visibility = if (smooth) View.VISIBLE else View.GONE
                scrubAutoSmoothAngle.setValue(autoSmoothAngle)
                activeSolidifyEnabled = solEnabled
                activeSolidifyThickness = solThickness
                switchSolidify.isChecked = solEnabled
                solidifyControlsGroup.visibility = if (solEnabled) View.VISIBLE else View.GONE
                scrubSolidifyThickness.setValue(solThickness)
                activeSubsurfEnabled = ssEnabled
                activeSubsurfLevels = ssLevels
                activeSubsurfSimple = ssSimple
                switchSubsurf.isChecked = ssEnabled
                subsurfControlsGroup.visibility = if (ssEnabled) View.VISIBLE else View.GONE
                btnSubsurfCatmull.isSelected = !ssSimple
                btnSubsurfSimple.isSelected = ssSimple
                scrubSubsurfLevels.setValue(ssLevels.toFloat())
                activeArrayEnabled = arrEnabled
                activeArrayCount = arrCount
                activeArrayOffsetX = arrOx
                activeArrayOffsetY = arrOy
                activeArrayOffsetZ = arrOz
                switchArray.isChecked = arrEnabled
                arrayControlsGroup.visibility = if (arrEnabled) View.VISIBLE else View.GONE
                scrubArrayCount.setValue(arrCount.toFloat())
                scrubArrayOffsetX.setValue(arrOx)
                scrubArrayOffsetY.setValue(arrOy)
                scrubArrayOffsetZ.setValue(arrOz)
            }

            val row = LinearLayout(this).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                layoutParams = LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    rowHeight
                ).apply {
                    bottomMargin = (2f * density).toInt()
                }
                setPadding(padH, 0, padH, 0)
                background = StudioTheme.createRowDrawable(tokens, density, selected)
                setOnClickListener {
                    viewport.postEngineAction({ EngineBridge.nativeSelectObject(id) })
                }
                setOnLongClickListener {
                    showRenameDialog(id, name)
                    true
                }
            }

            val eyeBtn = ImageView(this).apply {
                setImageResource(if (visible) R.drawable.ic_lucide_eye else R.drawable.ic_lucide_eye_off)
                background = StudioTheme.createGhostButtonDrawable(tokens, density)
                imageTintList = if (visible) iconTint else ColorStateList.valueOf(tokens.textMuted)
                scaleType = ImageView.ScaleType.CENTER_INSIDE
                setPadding(iconPad, iconPad, iconPad, iconPad)
                contentDescription = getString(R.string.cd_toggle_visibility)
                layoutParams = LinearLayout.LayoutParams(btnSize, btnSize)
                setOnClickListener {
                    viewport.postEngineAction({ EngineBridge.nativeSetObjectVisible(id, !visible) })
                }
            }

            val title = TextView(this).apply {
                text = name
                textSize = 13f
                maxLines = 1
                ellipsize = TextUtils.TruncateAt.END
                setTextColor(if (selected) accentText else if (visible) textPrimary else textSecondary)
                layoutParams = LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f).apply {
                    marginStart = (4f * density).toInt()
                    marginEnd = (4f * density).toInt()
                }
            }

            val menuBtn = TextView(this).apply {
                text = "⋮"
                textSize = 18f
                gravity = Gravity.CENTER
                setTextColor(tokens.textMuted)
                background = StudioTheme.createGhostButtonDrawable(tokens, density)
                contentDescription = getString(R.string.cd_object_menu)
                layoutParams = LinearLayout.LayoutParams(btnSize, btnSize)
                setOnClickListener { anchor ->
                    val popup = PopupMenu(this@MainActivity, anchor)
                    popup.menu.add(0, 0, 0, getString(R.string.outliner_rename))
                    popup.menu.add(0, 1, 1, getString(R.string.outliner_duplicate))
                    popup.menu.add(0, 2, 2, getString(R.string.outliner_isolate))
                    popup.menu.add(0, 3, 3, getString(R.string.outliner_delete))
                    popup.setOnMenuItemClickListener { item ->
                        when (item.itemId) {
                            0 -> showRenameDialog(id, name)
                            1 -> viewport.postEngineAction({
                                EngineBridge.nativeSelectObject(id)
                                EngineBridge.nativeDuplicateActive()
                            })
                            2 -> viewport.postEngineAction({ EngineBridge.nativeIsolateObject(id) })
                            3 -> viewport.postEngineAction({ EngineBridge.nativeDeleteObject(id) })
                        }
                        true
                    }
                    popup.show()
                }
            }

            row.addView(eyeBtn)
            row.addView(title)
            row.addView(menuBtn)
            outlinerContainer.addView(row)
        }
        cachedSceneObjects = exportList
    }

    private fun showRenameDialog(objectId: Int, currentName: String) {
        val density = resources.displayMetrics.density
        val tokens = currentThemeTokens
        val input = EditText(this).apply {
            setText(currentName)
            setSelection(currentName.length)
            hint = getString(R.string.rename_hint)
            setTextColor(tokens.text)
            setHintTextColor(tokens.textMuted)
            backgroundTintList = ColorStateList.valueOf(tokens.accent)
        }
        val dlg = AlertDialog.Builder(this, R.style.KorbeloDialogTheme)
            .setTitle(R.string.rename_title)
            .setView(input)
            .setPositiveButton(R.string.dialog_ok) { _, _ ->
                val newName = input.text.toString().trim()
                if (newName.isNotEmpty()) {
                    viewport.postEngineAction({ EngineBridge.nativeRenameObject(objectId, newName) })
                }
            }
            .setNegativeButton(R.string.dialog_cancel, null)
            .create()
        dlg.show()
        StudioTheme.styleAlertDialog(dlg, tokens, density)
    }

    private fun showExportDialog() {
        val density = resources.displayMetrics.density
        val pad = (18f * density).toInt()
        val tokens = currentThemeTokens
        val objects = cachedSceneObjects
        val accentTint = ColorStateList.valueOf(tokens.accent)
        val thumbTint = StudioTheme.createSwitchThumbTint(tokens)
        val trackTint = StudioTheme.createSwitchTrackTint(tokens)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, (10f * density).toInt(), pad, (6f * density).toInt())
        }

        fun makeSectionLabel(textRes: Int): TextView = TextView(this).apply {
            text = getString(textRes)
            setTextColor(tokens.accentText)
            textSize = 13f
            setTypeface(typeface, Typeface.BOLD)
            layoutParams = LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply {
                bottomMargin = (4f * density).toInt()
            }
        }

        fun makeDivider(): View = View(this).apply {
            setBackgroundColor(tokens.border)
            layoutParams = LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                (1f * density).toInt().coerceAtLeast(1)
            ).apply {
                topMargin = (10f * density).toInt()
                bottomMargin = (10f * density).toInt()
            }
        }

        // 1. Format section
        root.addView(makeSectionLabel(R.string.export_section_format))
        val formatGroup = RadioGroup(this).apply {
            orientation = RadioGroup.VERTICAL
        }
        val formatLabels = listOf(
            R.string.export_glb_atlas,
            R.string.export_glb_vertex,
            R.string.export_obj
        )
        val formatRadios = formatLabels.mapIndexed { idx, resId ->
            RadioButton(this).apply {
                id = View.generateViewId()
                text = getString(resId)
                setTextColor(tokens.text)
                textSize = 13.5f
                minHeight = (42f * density).toInt()
                buttonTintList = accentTint
                isChecked = (idx == lastExportFormat)
                formatGroup.addView(this)
            }
        }
        root.addView(formatGroup)
        root.addView(makeDivider())

        // 2. Objects (Include) section
        val headerRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            layoutParams = LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply {
                bottomMargin = (6f * density).toInt()
            }
        }
        val objectsLabel = makeSectionLabel(R.string.export_section_include).apply {
            layoutParams = LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f)
        }
        val tvCount = TextView(this).apply {
            setTextColor(tokens.textMuted)
            textSize = 12.5f
        }
        headerRow.addView(objectsLabel)
        headerRow.addView(tvCount)
        root.addView(headerRow)

        val scopeRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply {
                bottomMargin = (8f * density).toInt()
            }
        }

        val btnScopeActive: AppCompatButton
        val btnScopeVisible: AppCompatButton
        val btnScopeAll: AppCompatButton

        fun makeScopeButton(labelRes: Int, marginEndDp: Int): AppCompatButton {
            return AppCompatButton(this).apply {
                text = getString(labelRes)
                isAllCaps = false
                textSize = 13f
                minHeight = (40f * density).toInt()
                minimumHeight = (40f * density).toInt()
                minWidth = 0
                minimumWidth = 0
                setPadding((8f * density).toInt(), 0, (8f * density).toInt(), 0)
                background = StudioTheme.createGhostButtonDrawable(tokens, density)
                setTextColor(StudioTheme.createButtonTextColors(tokens))
                StudioTheme.attachPressScale(this)
                layoutParams = LinearLayout.LayoutParams(
                    0,
                    (40f * density).toInt(),
                    1f
                ).apply {
                    marginEnd = (marginEndDp * density).toInt()
                }
            }
        }

        btnScopeActive = makeScopeButton(R.string.export_scope_active, 6)
        btnScopeVisible = makeScopeButton(R.string.export_scope_visible, 6)
        btnScopeAll = makeScopeButton(R.string.export_scope_all, 0)
        scopeRow.addView(btnScopeActive)
        scopeRow.addView(btnScopeVisible)
        scopeRow.addView(btnScopeAll)
        root.addView(scopeRow)

        val checkedIds = linkedSetOf<Int>()
        when {
            objects.size <= 1 -> objects.forEach { checkedIds.add(it.id) }
            lastExportScope == 0 -> {
                val activeObj = objects.firstOrNull { it.active } ?: objects.firstOrNull()
                if (activeObj != null) checkedIds.add(activeObj.id)
            }
            lastExportScope == 2 -> objects.forEach { checkedIds.add(it.id) }
            else -> {
                val visibleObjs = objects.filter { it.visible }
                if (visibleObjs.isNotEmpty()) {
                    visibleObjs.forEach { checkedIds.add(it.id) }
                } else {
                    objects.firstOrNull { it.active }?.let { checkedIds.add(it.id) }
                }
            }
        }

        val checkRows = mutableListOf<Pair<ExportSceneObject, CheckBox>>()
        var dlgRef: AlertDialog? = null
        var suppressCheck = false
        var currentScope = lastExportScope

        fun syncScopeUI() {
            val activeId = objects.firstOrNull { it.active }?.id
            val isOnlyActive = activeId != null && checkedIds.size == 1 && checkedIds.contains(activeId)
            val visibleSet = objects.filter { it.visible }.map { it.id }.toSet()
            val isVisiblePreset = visibleSet.isNotEmpty() && checkedIds == visibleSet
            val allSet = objects.map { it.id }.toSet()
            val isAllPreset = allSet.isNotEmpty() && checkedIds == allSet

            btnScopeActive.isSelected = isOnlyActive && !isAllPreset
            btnScopeVisible.isSelected = isVisiblePreset && !isOnlyActive
            btnScopeAll.isSelected = isAllPreset

            currentScope = when {
                isAllPreset && objects.size > 1 -> 2
                isOnlyActive -> 0
                isVisiblePreset -> 1
                else -> 3
            }

            tvCount.text = getString(R.string.export_objects_count, checkedIds.size, objects.size)
            dlgRef?.getButton(AlertDialog.BUTTON_POSITIVE)?.isEnabled = checkedIds.isNotEmpty()
        }

        val listContainer = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding((8f * density).toInt(), (4f * density).toInt(), (8f * density).toInt(), (4f * density).toInt())
        }

        val activeBadge = getString(R.string.export_badge_active)
        val hiddenBadge = getString(R.string.export_badge_hidden)

        for (obj in objects) {
            val badges = mutableListOf<String>()
            if (obj.active) badges.add(activeBadge)
            if (!obj.visible) badges.add(hiddenBadge)
            val displayLabel = if (badges.isNotEmpty()) {
                "${obj.name} (${badges.joinToString(", ")})"
            } else {
                obj.name
            }

            val cb = CheckBox(this).apply {
                text = displayLabel
                setTextColor(if (obj.visible) tokens.text else tokens.textMuted)
                textSize = 13.5f
                minHeight = (44f * density).toInt()
                buttonTintList = accentTint
                isChecked = checkedIds.contains(obj.id)
                setOnCheckedChangeListener { _, isChecked ->
                    if (suppressCheck) return@setOnCheckedChangeListener
                    if (isChecked) checkedIds.add(obj.id) else checkedIds.remove(obj.id)
                    syncScopeUI()
                }
            }
            checkRows.add(obj to cb)
            listContainer.addView(cb)
        }

        fun applyCheckSet(targetIds: Set<Int>) {
            suppressCheck = true
            checkedIds.clear()
            checkedIds.addAll(targetIds)
            for ((obj, cb) in checkRows) {
                cb.isChecked = checkedIds.contains(obj.id)
            }
            suppressCheck = false
            syncScopeUI()
        }

        btnScopeActive.setOnClickListener {
            val activeObj = objects.firstOrNull { it.active } ?: objects.firstOrNull()
            applyCheckSet(if (activeObj != null) setOf(activeObj.id) else emptySet())
        }
        btnScopeVisible.setOnClickListener {
            applyCheckSet(objects.filter { it.visible }.map { it.id }.toSet())
        }
        btnScopeAll.setOnClickListener {
            applyCheckSet(objects.map { it.id }.toSet())
        }

        val listBoxBg = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = 6f * density
            setColor(tokens.surface)
            setStroke((1f * density).toInt().coerceAtLeast(1), tokens.border)
        }
        val listHeight = if (objects.size > 4) (200f * density).toInt() else ViewGroup.LayoutParams.WRAP_CONTENT
        val listScroll = ScrollView(this).apply {
            background = listBoxBg
            layoutParams = LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                listHeight
            )
            addView(listContainer)
        }
        root.addView(listScroll)
        root.addView(makeDivider())

        // 3. Options section
        root.addView(makeSectionLabel(R.string.export_section_options))
        val scrubScale = ScrubNumberView(this).apply {
            configure(
                label = getString(R.string.export_scale),
                min = 0.01f,
                max = 100.0f,
                step = 0.1f,
                current = pendingExportScale,
                isInteger = false,
                format = "%.2f",
                default = 1.0f
            )
            applyTheme(tokens)
            layoutParams = LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply {
                topMargin = (4f * density).toInt()
                bottomMargin = (6f * density).toInt()
            }
        }
        root.addView(scrubScale)

        val switchMirror = SwitchMaterial(this).apply {
            text = getString(R.string.export_apply_mirror)
            setTextColor(tokens.text)
            textSize = 13.5f
            minHeight = (44f * density).toInt()
            isChecked = pendingExportApplyMirror
            thumbTintList = thumbTint
            trackTintList = trackTint
        }
        root.addView(switchMirror)

        val dialogScroll = ScrollView(this).apply {
            addView(root)
        }

        val dlg = AlertDialog.Builder(this, R.style.KorbeloDialogTheme)
            .setTitle(R.string.export_dialog_title)
            .setView(dialogScroll)
            .setPositiveButton(R.string.action_export) { _, _ ->
                if (checkedIds.isEmpty()) {
                    Toast.makeText(this, R.string.msg_export_no_objects, Toast.LENGTH_SHORT).show()
                    return@setPositiveButton
                }
                val selectedFormat = formatRadios.indexOfFirst { it.isChecked }.coerceAtLeast(0)
                lastExportFormat = selectedFormat
                lastExportScope = currentScope
                pendingExportObjectIds = checkedIds.toIntArray()
                pendingExportScale = scrubScale.getValue()
                pendingExportApplyMirror = switchMirror.isChecked
                pendingGlbUseAtlas = (selectedFormat == 0)

                val ext = if (selectedFormat == 2) "obj" else "glb"
                val baseName = if (checkedIds.size == 1) {
                    val onlyId = checkedIds.first()
                    val rawName = objects.firstOrNull { it.id == onlyId }?.name.orEmpty()
                    val safe = rawName.replace(Regex("[^A-Za-z0-9_\\-]"), "_").trim('_')
                    if (safe.isNotEmpty()) safe else "model"
                } else {
                    "model"
                }
                val fileName = "$baseName.$ext"
                if (selectedFormat == 2) {
                    exportObjLauncher.launch(fileName)
                } else {
                    exportGlbLauncher.launch(fileName)
                }
            }
            .setNegativeButton(R.string.dialog_cancel, null)
            .create()

        dlgRef = dlg
        dlg.show()
        StudioTheme.styleAlertDialog(dlg, tokens, density)
        syncScopeUI()
    }

    private fun exportGlbToUri(uri: Uri) {
        val useAtlas = pendingGlbUseAtlas
        val objectIds = pendingExportObjectIds
        val scale = pendingExportScale
        val applyMirror = pendingExportApplyMirror
        viewport.queueEvent {
            val bytes = try {
                EngineBridge.nativeExportGLBFiltered(useAtlas, objectIds, scale, applyMirror)
            } catch (_: Throwable) {
                ByteArray(0)
            }
            var ok = false
            if (bytes.isNotEmpty()) {
                ok = writeBytesToUri(uri, bytes)
            }
            runOnUiThread {
                val msg = if (ok) R.string.msg_exported_glb else R.string.msg_export_failed
                Toast.makeText(this, msg, Toast.LENGTH_SHORT).show()
            }
        }
    }

    private fun exportObjToUri(uri: Uri) {
        val objectIds = pendingExportObjectIds
        val scale = pendingExportScale
        val applyMirror = pendingExportApplyMirror
        viewport.queueEvent {
            val text = try {
                EngineBridge.nativeExportOBJFiltered(objectIds, scale, applyMirror)
            } catch (_: Throwable) {
                ""
            }
            var ok = false
            if (text.isNotEmpty()) {
                ok = writeBytesToUri(uri, text.toByteArray(Charsets.UTF_8))
            }
            runOnUiThread {
                val msg = if (ok) R.string.msg_exported_obj else R.string.msg_export_failed
                Toast.makeText(this, msg, Toast.LENGTH_SHORT).show()
            }
        }
    }

    private fun saveProjectToUri(uri: Uri) {
        viewport.queueEvent {
            val bytes = try {
                EngineBridge.nativeSaveProject()
            } catch (_: Throwable) {
                ByteArray(0)
            }
            var ok = false
            if (bytes.isNotEmpty()) {
                ok = writeBytesToUri(uri, bytes)
            }
            runOnUiThread {
                val msg = if (ok) R.string.msg_saved else R.string.msg_save_failed
                Toast.makeText(this, msg, Toast.LENGTH_SHORT).show()
            }
        }
    }

    private fun loadProjectFromUri(uri: Uri) {
        Thread {
            val bytes = try {
                contentResolver.openInputStream(uri)?.use { it.readBytes() }
            } catch (_: Throwable) {
                null
            }
            if (bytes == null || bytes.isEmpty()) {
                runOnUiThread {
                    Toast.makeText(this, R.string.msg_load_failed, Toast.LENGTH_SHORT).show()
                }
                return@Thread
            }
            viewport.queueEvent {
                val ok = try {
                    EngineBridge.nativeLoadProject(bytes)
                } catch (_: Throwable) {
                    false
                }
                viewport.requestRender()
                runOnUiThread {
                    val msg = if (ok) R.string.msg_loaded else R.string.msg_load_failed
                    Toast.makeText(this, msg, Toast.LENGTH_SHORT).show()
                    if (ok) refreshStateFromEngine()
                }
            }
        }.start()
    }

    private fun queryDisplayName(uri: Uri): String {
        return try {
            contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { cursor ->
                if (cursor.moveToFirst()) {
                    val idx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                    if (idx >= 0) cursor.getString(idx) else null
                } else null
            } ?: "imported"
        } catch (_: Throwable) {
            "imported"
        }
    }

    private fun importModelFromUri(uri: Uri, replaceScene: Boolean) {
        val maxBytes = 64 * 1024 * 1024 // 64 MB cap matching Importer::kMaxFileBytes
        Thread {
            val filenameHint = queryDisplayName(uri)
            var exceededLimit = false
            val bytes = try {
                contentResolver.openInputStream(uri)?.use { input ->
                    val out = ByteArrayOutputStream()
                    val buf = ByteArray(16 * 1024)
                    var total = 0
                    while (true) {
                        val read = input.read(buf)
                        if (read <= 0) break
                        total += read
                        if (total > maxBytes) {
                            exceededLimit = true
                            break
                        }
                        out.write(buf, 0, read)
                    }
                    if (exceededLimit) null else out.toByteArray()
                }
            } catch (_: Throwable) {
                null
            }
            if (exceededLimit) {
                runOnUiThread {
                    Toast.makeText(this, R.string.msg_import_too_large, Toast.LENGTH_LONG).show()
                }
                return@Thread
            }
            if (bytes == null || bytes.isEmpty()) {
                runOnUiThread {
                    Toast.makeText(this, R.string.msg_import_read_failed, Toast.LENGTH_SHORT).show()
                }
                return@Thread
            }
            val baseTex = extractGlbBaseColorTexture(bytes)
            viewport.queueEvent {
                val rc = try {
                    EngineBridge.nativeImportModel(
                        bytes,
                        filenameHint,
                        replaceScene,
                        baseTex?.first,
                        baseTex?.second ?: 0,
                        baseTex?.third ?: 0
                    )
                } catch (_: Throwable) {
                    EngineBridge.IMPORT_ERR_INVALID
                }
                viewport.requestRender()
                runOnUiThread {
                    val msgRes = when (rc) {
                        EngineBridge.IMPORT_OK -> R.string.msg_imported
                        EngineBridge.IMPORT_ERR_EMPTY -> R.string.msg_import_empty
                        EngineBridge.IMPORT_ERR_TOO_HIGH_POLY -> R.string.msg_import_too_large
                        EngineBridge.IMPORT_ERR_EXTERNAL_BUFFER -> R.string.msg_import_external_buf
                        else -> R.string.msg_import_invalid
                    }
                    Toast.makeText(this, msgRes, Toast.LENGTH_LONG).show()
                    if (rc == EngineBridge.IMPORT_OK) refreshStateFromEngine()
                }
            }
        }.start()
    }

    private fun showReferenceImageDialog() {
        val axes = arrayOf(
            getString(R.string.ref_img_axis_front),
            getString(R.string.ref_img_axis_right),
            getString(R.string.ref_img_axis_top)
        )
        val dlg = AlertDialog.Builder(this, R.style.KorbeloDialogTheme)
            .setTitle(R.string.ref_img_title)
            .setSingleChoiceItems(axes, pendingRefImageAxis) { _, which ->
                pendingRefImageAxis = which
            }
            .setPositiveButton(R.string.ref_img_pick) { _, _ ->
                pickRefImageLauncher.launch(arrayOf("image/*"))
            }
            .setNeutralButton(R.string.ref_img_clear) { _, _ ->
                viewport.postEngineAction({ EngineBridge.nativeClearReferenceImage() }, false)
            }
            .setNegativeButton(R.string.dialog_cancel, null)
            .create()
        dlg.show()
        StudioTheme.styleAlertDialog(dlg, currentThemeTokens, resources.displayMetrics.density)
    }

    private fun loadReferenceImageFromUri(uri: Uri) {
        val axis = pendingRefImageAxis
        val opacity = pendingRefImageOpacity
        val scale = pendingRefImageScale
        Thread {
            val decoded = try {
                contentResolver.openInputStream(uri)?.use { stream ->
                    BitmapFactory.decodeStream(stream)
                }
            } catch (_: Throwable) {
                null
            }
            if (decoded == null) {
                runOnUiThread {
                    Toast.makeText(this, R.string.msg_ref_img_failed, Toast.LENGTH_SHORT).show()
                }
                return@Thread
            }
            val maxDim = 1024
            val w0 = decoded.width
            val h0 = decoded.height
            val factor = if (maxOf(w0, h0) > maxDim) maxDim.toFloat() / maxOf(w0, h0).toFloat() else 1f
            val tw = (w0 * factor).toInt().coerceAtLeast(1)
            val th = (h0 * factor).toInt().coerceAtLeast(1)
            val scaled = if (tw != w0 || th != h0) Bitmap.createScaledBitmap(decoded, tw, th, true) else decoded
            val pixels = IntArray(tw * th)
            scaled.getPixels(pixels, 0, tw, 0, 0, tw, th)
            val rgba = ByteArray(tw * th * 4)
            for (i in pixels.indices) {
                val c = pixels[i]
                rgba[i * 4 + 0] = ((c shr 16) and 0xFF).toByte()
                rgba[i * 4 + 1] = ((c shr 8) and 0xFF).toByte()
                rgba[i * 4 + 2] = (c and 0xFF).toByte()
                rgba[i * 4 + 3] = ((c ushr 24) and 0xFF).toByte()
            }
            if (scaled !== decoded) scaled.recycle()
            decoded.recycle()

            viewport.queueEvent {
                EngineBridge.nativeSetReferenceImage(rgba, tw, th, axis, opacity, scale)
                viewport.requestRender()
                runOnUiThread {
                    Toast.makeText(this, R.string.msg_ref_img_loaded, Toast.LENGTH_SHORT).show()
                }
            }
        }.start()
    }

    private fun extractGlbBaseColorTexture(bytes: ByteArray): Triple<ByteArray, Int, Int>? {
        return try {
            if (bytes.size < 20) return null
            fun readU32(off: Int): Int =
                (bytes[off].toInt() and 0xFF) or
                    ((bytes[off + 1].toInt() and 0xFF) shl 8) or
                    ((bytes[off + 2].toInt() and 0xFF) shl 16) or
                    ((bytes[off + 3].toInt() and 0xFF) shl 24)
            if (readU32(0) != 0x46546C67 || readU32(4) != 2) return null
            val totalLen = readU32(8).coerceAtMost(bytes.size)
            var jsonStr: String? = null
            var binStart = -1
            var binLen = 0
            var off = 12
            while (off + 8 <= totalLen) {
                val cLen = readU32(off)
                val cType = readU32(off + 4)
                off += 8
                if (cLen < 0 || off + cLen > totalLen) break
                if (cType == 0x4E4F534A && jsonStr == null) {
                    jsonStr = String(bytes, off, cLen, Charsets.UTF_8)
                } else if (cType == 0x004E4942 && binStart < 0) {
                    binStart = off
                    binLen = cLen
                }
                off += cLen
            }
            val root = JSONObject(jsonStr ?: return null)
            val mats = root.optJSONArray("materials") ?: return null
            val textures = root.optJSONArray("textures") ?: return null
            val images = root.optJSONArray("images") ?: return null
            var texIdx = -1
            for (i in 0 until mats.length()) {
                val pbr = mats.optJSONObject(i)?.optJSONObject("pbrMetallicRoughness") ?: continue
                val bct = pbr.optJSONObject("baseColorTexture") ?: continue
                texIdx = bct.optInt("index", -1)
                if (texIdx >= 0) break
            }
            if (texIdx < 0 || texIdx >= textures.length()) return null
            val imgIdx = textures.optJSONObject(texIdx)?.optInt("source", -1) ?: -1
            if (imgIdx < 0 || imgIdx >= images.length()) return null
            val imgObj = images.optJSONObject(imgIdx) ?: return null
            val imgBytes: ByteArray = if (imgObj.has("bufferView") && binStart >= 0) {
                val bvs = root.optJSONArray("bufferViews") ?: return null
                val bv = bvs.optJSONObject(imgObj.optInt("bufferView", -1)) ?: return null
                val bvOff = bv.optInt("byteOffset", 0)
                val bvLen = bv.optInt("byteLength", 0)
                if (bvOff < 0 || bvLen <= 0 || bvOff + bvLen > binLen) return null
                bytes.copyOfRange(binStart + bvOff, binStart + bvOff + bvLen)
            } else {
                val uri = imgObj.optString("uri", "")
                val comma = uri.indexOf("base64,")
                if (uri.startsWith("data:") && comma >= 0) {
                    android.util.Base64.decode(uri.substring(comma + 7), android.util.Base64.DEFAULT)
                } else return null
            }
            val decoded = BitmapFactory.decodeByteArray(imgBytes, 0, imgBytes.size) ?: return null
            val maxDim = 1024
            val w0 = decoded.width
            val h0 = decoded.height
            val factor = if (maxOf(w0, h0) > maxDim) maxDim.toFloat() / maxOf(w0, h0).toFloat() else 1f
            val tw = (w0 * factor).toInt().coerceAtLeast(1)
            val th = (h0 * factor).toInt().coerceAtLeast(1)
            val scaled = if (tw != w0 || th != h0) Bitmap.createScaledBitmap(decoded, tw, th, true) else decoded
            val pixels = IntArray(tw * th)
            scaled.getPixels(pixels, 0, tw, 0, 0, tw, th)
            val rgba = ByteArray(tw * th * 4)
            for (i in pixels.indices) {
                val c = pixels[i]
                rgba[i * 4 + 0] = ((c shr 16) and 0xFF).toByte()
                rgba[i * 4 + 1] = ((c shr 8) and 0xFF).toByte()
                rgba[i * 4 + 2] = (c and 0xFF).toByte()
                rgba[i * 4 + 3] = ((c ushr 24) and 0xFF).toByte()
            }
            if (scaled !== decoded) scaled.recycle()
            decoded.recycle()
            Triple(rgba, tw, th)
        } catch (_: Throwable) {
            null
        }
    }

    private fun saveAutosave() {
        val target = File(filesDir, AUTOSAVE_FILE)
        viewport.queueEvent {
            try {
                val data = EngineBridge.nativeSaveProject()
                if (data.isNotEmpty()) {
                    target.writeBytes(data)
                }
            } catch (_: Throwable) {
                // Best-effort autosave
            }
        }
    }

    private fun writeBytesToUri(uri: Uri, bytes: ByteArray): Boolean {
        return try {
            contentResolver.openOutputStream(uri)?.use { out ->
                out.write(bytes)
                out.flush()
            }
            true
        } catch (_: Throwable) {
            false
        }
    }

    private fun applyPreferencesToEngine() {
        val undoLimit = prefs.maxUndoSteps
        val autoPersp = prefs.autoPerspective
        val orbitSens = prefs.orbitSensitivity
        val invertY = prefs.invertOrbitY
        val showGrid = prefs.showGrid

        tvStats.visibility = if (prefs.showStats) View.VISIBLE else View.GONE
        viewport.perfHudEnabled = prefs.showPerfHud
        tvPerfHud.visibility = if (prefs.showPerfHud) View.VISIBLE else View.GONE

        if (prefs.defaultBrushSelect && !brushSelectEnabled) {
            brushSelectEnabled = true
            btnBrushSelect.isSelected = true
        }
        val brush = brushSelectEnabled
        viewport.postEngineAction({
            EngineBridge.nativeSetMaxUndoSteps(undoLimit)
            EngineBridge.nativeSetAutoPerspective(autoPersp)
            EngineBridge.nativeSetOrbitSensitivity(orbitSens)
            EngineBridge.nativeSetInvertOrbitY(invertY)
            EngineBridge.nativeSetShowGrid(showGrid)
            EngineBridge.nativeSetBrushSelect(brush)
        }, false)
        syncBoxSelectAllowed()
    }

    private fun showStylusMenu(x: Float, y: Float) {
        if (prefs.menuStyle == AppPreferences.MENU_PIE) {
            contextMenu.dismiss()
            pieMenu.showAt(x, y)
            return
        }
        pieMenu.dismiss()

        val items = mutableListOf<ContextMenuOverlayView.MenuItemSpec>()
        val title: String
        when (currentMode) {
            EngineBridge.MODE_OBJECT -> {
                title = getString(R.string.ctx_title_object)
                items.add(ContextMenuOverlayView.MenuItemSpec("mode_edit", getString(R.string.ctx_mode_edit), isAccent = true))
                items.add(ContextMenuOverlayView.MenuItemSpec("mode_sculpt", getString(R.string.ctx_mode_sculpt)))
                items.add(ContextMenuOverlayView.MenuItemSpec("div1", "", isDivider = true))
                items.add(ContextMenuOverlayView.MenuItemSpec("dup", getString(R.string.ctx_duplicate)))
                items.add(ContextMenuOverlayView.MenuItemSpec("join", getString(R.string.ctx_join)))
                items.add(
                    ContextMenuOverlayView.MenuItemSpec(
                        "cat_topology", getString(R.string.ctx_cat_topology),
                        children = listOf(
                            ContextMenuOverlayView.MenuItemSpec("subdiv", getString(R.string.ctx_subdiv)),
                            ContextMenuOverlayView.MenuItemSpec("tris_to_quads", getString(R.string.ctx_tris_to_quads)),
                            ContextMenuOverlayView.MenuItemSpec("triangulate", getString(R.string.ctx_triangulate)),
                            ContextMenuOverlayView.MenuItemSpec("decimate", getString(R.string.ctx_decimate)),
                            ContextMenuOverlayView.MenuItemSpec("flip_normals", getString(R.string.ctx_flip_normals))
                        )
                    )
                )
                items.add(
                    ContextMenuOverlayView.MenuItemSpec(
                        "cat_deform", getString(R.string.ctx_cat_deform),
                        children = listOf(
                            ContextMenuOverlayView.MenuItemSpec("smooth", getString(R.string.ctx_smooth)),
                            ContextMenuOverlayView.MenuItemSpec("to_sphere", getString(R.string.ctx_to_sphere))
                        )
                    )
                )
                items.add(
                    ContextMenuOverlayView.MenuItemSpec(
                        "cat_shading", getString(R.string.ctx_cat_shading),
                        children = listOf(
                            ContextMenuOverlayView.MenuItemSpec("mirror_toggle", getString(R.string.ctx_mirror_toggle)),
                            ContextMenuOverlayView.MenuItemSpec("smooth_shade", getString(R.string.ctx_smooth_shade)),
                            ContextMenuOverlayView.MenuItemSpec("face_orientation", getString(R.string.ctx_face_orientation))
                        )
                    )
                )
                items.add(ContextMenuOverlayView.MenuItemSpec("div2", "", isDivider = true))
                items.add(ContextMenuOverlayView.MenuItemSpec("delete", getString(R.string.ctx_delete), isDanger = true))
            }
            EngineBridge.MODE_SCULPT -> {
                title = getString(R.string.ctx_title_sculpt)
                items.add(
                    ContextMenuOverlayView.MenuItemSpec(
                        "cat_brushes", getString(R.string.ctx_sculpt_brushes), isAccent = true,
                        children = listOf(
                            ContextMenuOverlayView.MenuItemSpec("sculpt_brush_0", getString(R.string.sculpt_draw)),
                            ContextMenuOverlayView.MenuItemSpec("sculpt_brush_1", getString(R.string.sculpt_grab)),
                            ContextMenuOverlayView.MenuItemSpec("sculpt_brush_2", getString(R.string.sculpt_smooth)),
                            ContextMenuOverlayView.MenuItemSpec("sculpt_brush_3", getString(R.string.sculpt_inflate)),
                            ContextMenuOverlayView.MenuItemSpec("sculpt_brush_4", getString(R.string.sculpt_flatten)),
                            ContextMenuOverlayView.MenuItemSpec("sculpt_brush_5", getString(R.string.sculpt_crease)),
                            ContextMenuOverlayView.MenuItemSpec("sculpt_brush_6", getString(R.string.sculpt_clay_strips)),
                            ContextMenuOverlayView.MenuItemSpec("sculpt_brush_7", getString(R.string.sculpt_pinch)),
                            ContextMenuOverlayView.MenuItemSpec("sculpt_brush_8", getString(R.string.sculpt_mask))
                        )
                    )
                )
                items.add(ContextMenuOverlayView.MenuItemSpec("sculpt_invert", getString(if (sculptInvert) R.string.sculpt_add else R.string.sculpt_sub)))
                items.add(ContextMenuOverlayView.MenuItemSpec("sculpt_sym_x", getString(R.string.sculpt_sym_x)))
                items.add(ContextMenuOverlayView.MenuItemSpec("div1", "", isDivider = true))
                items.add(ContextMenuOverlayView.MenuItemSpec("sculpt_remesh", getString(R.string.sculpt_remesh)))
                items.add(ContextMenuOverlayView.MenuItemSpec("sculpt_clear_mask", getString(R.string.sculpt_clear_mask)))
                items.add(ContextMenuOverlayView.MenuItemSpec("div2", "", isDivider = true))
                items.add(ContextMenuOverlayView.MenuItemSpec("mode_object", getString(R.string.ctx_mode_object)))
                items.add(ContextMenuOverlayView.MenuItemSpec("mode_edit", getString(R.string.ctx_mode_edit)))
            }
            EngineBridge.MODE_PAINT -> {
                title = getString(R.string.ctx_title_paint)
                items.add(ContextMenuOverlayView.MenuItemSpec("fill_color", getString(R.string.action_fill_faces), isAccent = true))
                items.add(ContextMenuOverlayView.MenuItemSpec("div1", "", isDivider = true))
                items.add(ContextMenuOverlayView.MenuItemSpec("mode_edit", getString(R.string.ctx_mode_edit)))
                items.add(ContextMenuOverlayView.MenuItemSpec("mode_object", getString(R.string.ctx_mode_object)))
            }
            else -> {
                title = getString(R.string.ctx_title_mesh)
                val delRes = when (currentMode) {
                    EngineBridge.MODE_VERTEX -> R.string.delete_vertices
                    EngineBridge.MODE_EDGE -> R.string.delete_edges
                    else -> R.string.delete_faces
                }
                val disRes = when (currentMode) {
                    EngineBridge.MODE_VERTEX -> R.string.dissolve_vertices
                    EngineBridge.MODE_EDGE -> R.string.dissolve_edges
                    else -> R.string.dissolve_faces
                }

                // 1-tap primary modeling actions at top
                items.add(
                    ContextMenuOverlayView.MenuItemSpec(
                        "cat_extrude", getString(R.string.ctx_cat_extrude), isAccent = true,
                        children = listOf(
                            ContextMenuOverlayView.MenuItemSpec("extrude", getString(R.string.ctx_extrude)),
                            ContextMenuOverlayView.MenuItemSpec("extrude_normals", getString(R.string.ctx_extrude_normals)),
                            ContextMenuOverlayView.MenuItemSpec("extrude_ind", getString(R.string.ctx_extrude_ind)),
                            ContextMenuOverlayView.MenuItemSpec("extrude_scale", getString(R.string.ctx_extrude_scale))
                        )
                    )
                )
                items.add(ContextMenuOverlayView.MenuItemSpec("inset", getString(R.string.ctx_inset)))
                items.add(ContextMenuOverlayView.MenuItemSpec("bevel", getString(R.string.ctx_bevel)))
                items.add(ContextMenuOverlayView.MenuItemSpec("loop_cut", getString(R.string.ctx_loop_cut)))
                items.add(ContextMenuOverlayView.MenuItemSpec("connect_cut", getString(R.string.ctx_connect_cut)))
                items.add(ContextMenuOverlayView.MenuItemSpec("div1", "", isDivider = true))
                items.add(
                    ContextMenuOverlayView.MenuItemSpec(
                        "cat_topology", getString(R.string.ctx_cat_topology),
                        children = listOf(
                            ContextMenuOverlayView.MenuItemSpec("subdiv", getString(R.string.ctx_subdiv)),
                            ContextMenuOverlayView.MenuItemSpec("bridge", getString(R.string.ctx_bridge)),
                            ContextMenuOverlayView.MenuItemSpec("fill", getString(R.string.ctx_fill)),
                            ContextMenuOverlayView.MenuItemSpec("grid_fill", getString(R.string.ctx_grid_fill)),
                            ContextMenuOverlayView.MenuItemSpec("tris_to_quads", getString(R.string.ctx_tris_to_quads), isAccent = true),
                            ContextMenuOverlayView.MenuItemSpec("triangulate", getString(R.string.ctx_triangulate)),
                            ContextMenuOverlayView.MenuItemSpec("flip_normals", getString(R.string.ctx_flip_normals)),
                            ContextMenuOverlayView.MenuItemSpec("merge_center", getString(R.string.ctx_merge_center)),
                            ContextMenuOverlayView.MenuItemSpec("merge_dist", getString(R.string.ctx_merge_dist))
                        )
                    )
                )
                items.add(
                    ContextMenuOverlayView.MenuItemSpec(
                        "cat_deform", getString(R.string.ctx_cat_deform),
                        children = listOf(
                            ContextMenuOverlayView.MenuItemSpec("circle", getString(R.string.ctx_circle), isAccent = true),
                            ContextMenuOverlayView.MenuItemSpec("to_sphere", getString(R.string.ctx_to_sphere)),
                            ContextMenuOverlayView.MenuItemSpec("smooth", getString(R.string.ctx_smooth)),
                            ContextMenuOverlayView.MenuItemSpec("decimate", getString(R.string.ctx_decimate))
                        )
                    )
                )
                items.add(ContextMenuOverlayView.MenuItemSpec("dup", getString(R.string.ctx_duplicate)))
                items.add(
                    ContextMenuOverlayView.MenuItemSpec(
                        "cat_delete", getString(R.string.ctx_cat_delete), isDanger = true,
                        children = listOf(
                            ContextMenuOverlayView.MenuItemSpec("delete", getString(delRes), isDanger = true),
                            ContextMenuOverlayView.MenuItemSpec("dissolve", getString(disRes))
                        )
                    )
                )
                items.add(ContextMenuOverlayView.MenuItemSpec("div2", "", isDivider = true))
                items.add(ContextMenuOverlayView.MenuItemSpec("mode_object", getString(R.string.ctx_mode_object)))
            }
        }
        contextMenu.showAt(x, y, title, items)
    }

    private fun handleContextMenuAction(id: String) {
        when (id) {
            "extrude" -> startModalOp(EngineBridge.MODAL_EXTRUDE)
            "extrude_normals" -> startModalOp(EngineBridge.MODAL_EXTRUDE_ALONG_NORMALS)
            "extrude_ind" -> startModalOp(EngineBridge.MODAL_EXTRUDE_INDIVIDUAL)
            "extrude_scale" -> startModalOp(EngineBridge.MODAL_EXTRUDE_SCALE)
            "inset" -> startModalOp(EngineBridge.MODAL_INSET)
            "bevel" -> startModalOp(EngineBridge.MODAL_BEVEL)
            "connect_cut" -> runConnectCut()
            "loop_cut" -> startModalOp(EngineBridge.MODAL_LOOP_CUT)
            "subdiv" -> runLastOpAction { EngineBridge.nativeSubdivideEx(1, 0f) }
            "bridge" -> runBridgeEdgeLoops()
            "circle" -> runCircleSelected()
            "fill" -> performFill()
            "grid_fill" -> performGridFill()
            "to_sphere" -> runLastOpAction { EngineBridge.nativeToSphere(1.0f) }
            "smooth" -> runLastOpAction { EngineBridge.nativeSmoothVertices(0.5f, 1) }
            "decimate" -> runDecimate(0.5f)
            "triangulate" -> runSimpleOp { EngineBridge.nativeTriangulate() }
            "tris_to_quads" -> {
                viewport.queueEvent {
                    val ok = EngineBridge.nativeTrisToQuads()
                    viewport.requestRender()
                    runOnUiThread {
                        if (!ok) Toast.makeText(this, R.string.msg_quads_failed, Toast.LENGTH_SHORT).show()
                        else refreshStateFromEngine()
                    }
                }
            }
            "face_orientation" -> {
                currentShadingMode = if (currentShadingMode == EngineBridge.SHADING_FACE_ORIENTATION) {
                    EngineBridge.SHADING_CLAY
                } else {
                    EngineBridge.SHADING_FACE_ORIENTATION
                }
                btnShading.isSelected = (currentShadingMode != EngineBridge.SHADING_CLAY)
                viewport.postEngineAction({ EngineBridge.nativeSetShadingMode(currentShadingMode) }, false)
            }
            "sculpt_invert" -> {
                sculptInvert = !sculptInvert
                updateSculptUI()
                syncSculptParamsToEngine()
            }
            "sculpt_sym_x" -> {
                sculptSymX = !sculptSymX
                updateSculptUI()
                syncSculptParamsToEngine()
            }
            "sculpt_clear_mask" -> {
                viewport.postEngineAction({ EngineBridge.nativeClearSculptMask() }, true)
                Toast.makeText(this, R.string.msg_mask_cleared, Toast.LENGTH_SHORT).show()
            }
            "sculpt_remesh" -> {
                viewport.queueEvent {
                    val ok = EngineBridge.nativeRemeshActive(0f)
                    viewport.requestRender()
                    runOnUiThread {
                        val msg = if (ok) R.string.msg_remesh_done else R.string.msg_remesh_failed
                        Toast.makeText(this, msg, Toast.LENGTH_SHORT).show()
                        if (ok) refreshStateFromEngine()
                    }
                }
            }
            "mode_sculpt" -> setSelectionMode(EngineBridge.MODE_SCULPT)
            "flip_normals" -> runSimpleOp { EngineBridge.nativeFlipNormals() }
            "merge_center" -> viewport.postEngineAction({ EngineBridge.nativeMergeSelectedVertices() })
            "merge_dist" -> showMergeByDistanceDialog()
            "dup" -> {
                viewport.queueEvent {
                    val res = EngineBridge.nativeDuplicateActive()
                    viewport.requestRender()
                    runOnUiThread {
                        if (res < 0) {
                            Toast.makeText(this, R.string.msg_dup_failed, Toast.LENGTH_SHORT).show()
                        } else if (currentMode != EngineBridge.MODE_OBJECT && currentMode != EngineBridge.MODE_PAINT) {
                            currentTool = EngineBridge.TOOL_MOVE
                            updateToolButtonUI(currentTool)
                            syncBoxSelectAllowed()
                        }
                        refreshStateFromEngine()
                    }
                }
            }
            "join" -> viewport.postEngineAction({ EngineBridge.nativeJoinAllVisible() })
            "mirror_toggle" -> {
                val next = !switchMirrorX.isChecked
                viewport.postEngineAction({ EngineBridge.nativeSetActiveMirrorX(next) })
            }
            "smooth_shade" -> {
                val next = !switchSmooth.isChecked
                viewport.postEngineAction({ EngineBridge.nativeSetActiveSmoothShading(next) })
            }
            "fill_color" -> {
                val color = selectedColorRgba
                viewport.postEngineAction({ EngineBridge.nativeFillSelectedFacesColor(color) })
            }
            "delete" -> viewport.postEngineAction({ EngineBridge.nativeDeleteSelected() })
            "dissolve" -> runDissolve()
            "mode_object" -> setSelectionMode(EngineBridge.MODE_OBJECT)
            "mode_edit" -> setSelectionMode(lastEditSubMode)
            else -> {
                if (id.startsWith("sculpt_brush_")) {
                    val b = id.removePrefix("sculpt_brush_").toIntOrNull()
                    if (b != null) {
                        sculptBrush = b
                        updateSculptUI()
                        viewport.queueEvent { EngineBridge.nativeSetSculptBrush(b) }
                    }
                }
            }
        }
    }

    private fun runLastOpAction(action: () -> Boolean) {
        viewport.queueEvent {
            val ok = action()
            viewport.requestRender()
            runOnUiThread {
                if (!ok) {
                    Toast.makeText(this, R.string.msg_op_failed, Toast.LENGTH_SHORT).show()
                } else {
                    syncLastOpPanel()
                }
                refreshStateFromEngine()
            }
        }
    }

    private fun runConnectCut() {
        viewport.queueEvent {
            val hasPair = EngineBridge.nativeHasSelectedVertexPair()
            if (hasPair) {
                val ok = EngineBridge.nativeConnectVertices()
                viewport.requestRender()
                runOnUiThread {
                    if (!ok) {
                        Toast.makeText(this, R.string.msg_connect_failed, Toast.LENGTH_LONG).show()
                    } else {
                        adjustLastOpPanel.visibility = View.GONE
                        currentLastOpKind = EngineBridge.LAST_OP_NONE
                    }
                    refreshStateFromEngine()
                }
            } else {
                runOnUiThread { enterKnifeCutMode() }
            }
        }
    }

    private fun performGridFill() {
        viewport.queueEvent {
            val ok = EngineBridge.nativeGridFillSelected()
            viewport.requestRender()
            runOnUiThread {
                if (!ok) {
                    Toast.makeText(this, R.string.msg_grid_fill_failed, Toast.LENGTH_LONG).show()
                } else {
                    refreshStateFromEngine()
                }
            }
        }
    }

    private fun runBridgeEdgeLoops() {
        viewport.queueEvent {
            val ok = EngineBridge.nativeBridgeEdgeLoops(0, 0)
            viewport.requestRender()
            runOnUiThread {
                if (!ok) {
                    Toast.makeText(this, R.string.msg_bridge_failed, Toast.LENGTH_LONG).show()
                } else {
                    syncLastOpPanel()
                }
                refreshStateFromEngine()
            }
        }
    }

    private fun runDecimate(ratio: Float) {
        viewport.queueEvent {
            val ok = EngineBridge.nativeDecimate(ratio)
            viewport.requestRender()
            runOnUiThread {
                if (!ok) {
                    Toast.makeText(this, R.string.msg_decimate_failed, Toast.LENGTH_SHORT).show()
                } else {
                    syncLastOpPanel()
                }
                refreshStateFromEngine()
            }
        }
    }

    private fun runSimpleOp(action: () -> Boolean) {
        viewport.queueEvent {
            val ok = action()
            viewport.requestRender()
            runOnUiThread {
                if (!ok) {
                    Toast.makeText(this, R.string.msg_op_failed, Toast.LENGTH_SHORT).show()
                } else {
                    adjustLastOpPanel.visibility = View.GONE
                    currentLastOpKind = EngineBridge.LAST_OP_NONE
                }
                refreshStateFromEngine()
            }
        }
    }

    private fun setupAdjustLastOpPanel() {
        tvLastOpTitle.setOnClickListener {
            lastOpBody.visibility = if (lastOpBody.visibility == View.VISIBLE) View.GONE else View.VISIBLE
        }
        findViewById<View>(R.id.btnLastOpClose).setOnClickListener {
            adjustLastOpPanel.visibility = View.GONE
            currentLastOpKind = EngineBridge.LAST_OP_NONE
            viewport.postEngineAction({ EngineBridge.nativeClearLastOp() }, false)
        }

        scrubLastOpParam1.onValueChanged = { _, isFinal ->
            applyAdjustLastOpFromScrubbers(refreshStats = isFinal)
        }
        scrubLastOpParam2.onValueChanged = { _, isFinal ->
            applyAdjustLastOpFromScrubbers(refreshStats = isFinal)
        }
        scrubLastOpParam3.onValueChanged = { _, isFinal ->
            applyAdjustLastOpFromScrubbers(refreshStats = isFinal)
        }
        btnLastOpSegA.setOnClickListener {
            if (currentLastOpKind == EngineBridge.LAST_OP_BRIDGE) {
                currentLastOpF2 = 0f
                btnLastOpSegA.isSelected = true
                btnLastOpSegB.isSelected = false
                scrubLastOpParam3.visibility = View.GONE
                applyAdjustLastOpFromScrubbers(refreshStats = true)
            } else if (currentLastOpKind == EngineBridge.LAST_OP_CIRCLE) {
                currentLastOpI2 = 1
                btnLastOpSegA.isSelected = true
                btnLastOpSegB.isSelected = false
                applyAdjustLastOpFromScrubbers(refreshStats = true)
            }
        }
        btnLastOpSegB.setOnClickListener {
            if (currentLastOpKind == EngineBridge.LAST_OP_BRIDGE) {
                currentLastOpF2 = 1f
                btnLastOpSegA.isSelected = false
                btnLastOpSegB.isSelected = true
                scrubLastOpParam3.visibility = View.VISIBLE
                if (scrubLastOpParam1.getValue().toInt() == 0) {
                    scrubLastOpParam1.setValue(4f)
                }
                applyAdjustLastOpFromScrubbers(refreshStats = true)
            } else if (currentLastOpKind == EngineBridge.LAST_OP_CIRCLE) {
                currentLastOpI2 = 0
                btnLastOpSegA.isSelected = false
                btnLastOpSegB.isSelected = true
                applyAdjustLastOpFromScrubbers(refreshStats = true)
            }
        }
        btnLastOpToggle.setOnClickListener {
            if (currentLastOpKind == EngineBridge.LAST_OP_BEVEL) {
                currentLastOpI2 = if (currentLastOpI2 != 0) 0 else 1
                updateBevelClampButtonUI(currentLastOpI2 != 0)
                applyAdjustLastOpFromScrubbers(refreshStats = true)
            } else if (currentLastOpKind == EngineBridge.LAST_OP_INSET) {
                currentLastOpI1 = if (currentLastOpI1 != 0) 0 else 1
                updateInsetIndividualButtonUI(currentLastOpI1 != 0)
                applyAdjustLastOpFromScrubbers(refreshStats = true)
            } else if (currentLastOpKind == EngineBridge.LAST_OP_CIRCLE) {
                currentLastOpI1 = if (currentLastOpI1 != 0) 0 else 1
                updateCircleFlattenButtonUI(currentLastOpI1 != 0)
                applyAdjustLastOpFromScrubbers(refreshStats = true)
            }
        }
    }

    private fun updateCircleFlattenButtonUI(flatten: Boolean) {
        val stateLabel = getString(if (flatten) R.string.toggle_on else R.string.toggle_off)
        btnLastOpToggle.text = "${getString(R.string.circle_flatten)}: $stateLabel"
        btnLastOpToggle.isSelected = flatten
    }

    private fun runCircleSelected() {
        viewport.queueEvent {
            val ok = EngineBridge.nativeCircleSelected(1.0f, 1.0f, true, true)
            viewport.requestRender()
            runOnUiThread {
                if (!ok) {
                    Toast.makeText(this, R.string.msg_circle_failed, Toast.LENGTH_SHORT).show()
                } else {
                    syncLastOpPanel()
                }
                refreshStateFromEngine()
            }
        }
    }

    private fun updateBevelClampButtonUI(clamped: Boolean) {
        val stateLabel = getString(if (clamped) R.string.toggle_on else R.string.toggle_off)
        btnLastOpToggle.text = "${getString(R.string.bevel_clamp_overlap)}: $stateLabel"
        btnLastOpToggle.isSelected = clamped
    }

    private fun updateInsetIndividualButtonUI(individual: Boolean) {
        val stateLabel = getString(if (individual) R.string.toggle_on else R.string.toggle_off)
        btnLastOpToggle.text = "${getString(R.string.inset_individual)}: $stateLabel"
        btnLastOpToggle.isSelected = individual
    }

    private fun syncLastOpPanel() {
        viewport.queueEvent {
            val jsonStr = try {
                EngineBridge.nativeGetLastOpJson()
            } catch (_: Throwable) {
                ""
            }
            runOnUiThread {
                if (jsonStr.isBlank()) {
                    currentLastOpKind = EngineBridge.LAST_OP_NONE
                    adjustLastOpPanel.visibility = View.GONE
                    return@runOnUiThread
                }
                try {
                    val obj = JSONObject(jsonStr)
                    val kind = obj.optInt("kind", EngineBridge.LAST_OP_NONE)
                    val f1 = obj.optDouble("f1", 0.0).toFloat()
                    val f2 = obj.optDouble("f2", 0.0).toFloat()
                    val i1 = obj.optInt("i1", 1)
                    val i2 = obj.optInt("i2", 0)
                    showAdjustLastOpUI(kind, f1, f2, i1, i2)
                } catch (_: Throwable) {
                    adjustLastOpPanel.visibility = View.GONE
                }
            }
        }
    }

    private fun showAdjustLastOpUI(kind: Int, f1: Float, f2: Float, i1: Int, i2: Int) {
        currentLastOpKind = kind
        currentLastOpF1 = f1
        currentLastOpF2 = f2
        currentLastOpI1 = i1
        currentLastOpI2 = i2

        lastOpSegmentedRow.visibility = View.GONE
        scrubLastOpParam1.visibility = View.VISIBLE
        scrubLastOpParam2.visibility = View.GONE
        scrubLastOpParam3.visibility = View.GONE
        btnLastOpToggle.visibility = View.GONE

        when (kind) {
            EngineBridge.LAST_OP_SUBDIVIDE -> {
                tvLastOpTitle.text = getString(R.string.last_op_subdivide)
                scrubLastOpParam1.configure(getString(R.string.param_cuts), 1f, 6f, 1f, i1.toFloat(), isInteger = true, default = 1f)
                scrubLastOpParam2.visibility = View.VISIBLE
                scrubLastOpParam2.configure(getString(R.string.param_smoothness), 0f, 1f, 0.05f, f1, isInteger = false, format = "%.2f", default = 0f)
            }
            EngineBridge.LAST_OP_TO_SPHERE -> {
                tvLastOpTitle.text = getString(R.string.last_op_to_sphere)
                scrubLastOpParam1.configure(getString(R.string.param_factor), 0f, 1f, 0.05f, f1, isInteger = false, format = "%.2f", default = 1f)
            }
            EngineBridge.LAST_OP_CIRCLE -> {
                val isRegular = (i2 != 0)
                tvLastOpTitle.text = getString(R.string.last_op_circle)
                lastOpSegmentedRow.visibility = View.VISIBLE
                btnLastOpSegA.text = getString(R.string.circle_regular)
                btnLastOpSegB.text = getString(R.string.circle_free)
                btnLastOpSegA.isSelected = isRegular
                btnLastOpSegB.isSelected = !isRegular
                scrubLastOpParam1.configure(getString(R.string.param_influence), 0f, 1f, 0.05f, f1, isInteger = false, format = "%.2f", default = 1f)
                scrubLastOpParam2.visibility = View.VISIBLE
                scrubLastOpParam2.configure(getString(R.string.param_radius), 0.25f, 2.0f, 0.05f, f2, isInteger = false, format = "%.2f", default = 1f)
                btnLastOpToggle.visibility = View.VISIBLE
                updateCircleFlattenButtonUI(i1 != 0)
            }
            EngineBridge.LAST_OP_DECIMATE -> {
                tvLastOpTitle.text = getString(R.string.last_op_decimate)
                scrubLastOpParam1.configure(getString(R.string.param_ratio), 0.05f, 1f, 0.05f, f1, isInteger = false, format = "%.2f", default = 0.5f)
            }
            EngineBridge.LAST_OP_BRIDGE -> {
                val isCubic = f2 >= 0.5f
                tvLastOpTitle.text = getString(R.string.last_op_bridge)
                lastOpSegmentedRow.visibility = View.VISIBLE
                btnLastOpSegA.text = getString(R.string.bridge_linear)
                btnLastOpSegB.text = getString(R.string.bridge_cubic)
                btnLastOpSegA.isSelected = !isCubic
                btnLastOpSegB.isSelected = isCubic
                scrubLastOpParam1.configure(getString(R.string.param_segments), 0f, 12f, 1f, i1.toFloat(), isInteger = true, default = 0f)
                scrubLastOpParam2.visibility = View.VISIBLE
                scrubLastOpParam2.configure(getString(R.string.param_twist), -16f, 16f, 1f, i2.toFloat(), isInteger = true, default = 0f)
                scrubLastOpParam3.visibility = if (isCubic) View.VISIBLE else View.GONE
                scrubLastOpParam3.configure(getString(R.string.param_strength), 0f, 2f, 0.05f, f1, isInteger = false, format = "%.2f", default = 0.5f)
            }
            EngineBridge.LAST_OP_SMOOTH -> {
                tvLastOpTitle.text = getString(R.string.last_op_smooth)
                scrubLastOpParam1.configure(getString(R.string.param_factor), 0f, 1f, 0.05f, f1, isInteger = false, format = "%.2f", default = 0.5f)
                scrubLastOpParam2.visibility = View.VISIBLE
                scrubLastOpParam2.configure(getString(R.string.param_iterations), 1f, 10f, 1f, i1.toFloat(), isInteger = true, default = 1f)
            }
            EngineBridge.LAST_OP_BEVEL -> {
                tvLastOpTitle.text = getString(R.string.last_op_bevel)
                scrubLastOpParam1.configure(getString(R.string.param_width), 0.01f, 1.00f, 0.01f, f1, isInteger = false, format = "%.2f", default = 0.06f)
                scrubLastOpParam2.visibility = View.VISIBLE
                scrubLastOpParam2.configure(getString(R.string.param_segments), 1f, 8f, 1f, i1.coerceIn(1, 8).toFloat(), isInteger = true, default = 1f)
                btnLastOpToggle.visibility = View.VISIBLE
                updateBevelClampButtonUI(i2 != 0)
            }
            EngineBridge.LAST_OP_INSET -> {
                tvLastOpTitle.text = getString(R.string.last_op_inset)
                scrubLastOpParam1.configure(getString(R.string.param_thickness), 0.01f, 0.95f, 0.02f, f1, isInteger = false, format = "%.2f", default = 0.08f)
                scrubLastOpParam2.visibility = View.VISIBLE
                scrubLastOpParam2.configure(getString(R.string.param_depth), -1.0f, 1.0f, 0.05f, f2, isInteger = false, format = "%.2f", default = 0f)
                btnLastOpToggle.visibility = View.VISIBLE
                updateInsetIndividualButtonUI(i1 != 0)
            }
            EngineBridge.LAST_OP_EXTRUDE -> {
                tvLastOpTitle.text = getString(R.string.last_op_extrude)
                scrubLastOpParam1.configure(
                    getString(R.string.param_distance),
                    -100.0f,
                    100.0f,
                    0.05f,
                    f1,
                    isInteger = false,
                    format = "%.2f",
                    default = 0f,
                    scrubSpan = 4.0f
                )
            }
            EngineBridge.LAST_OP_LOOP_CUT -> {
                tvLastOpTitle.text = getString(R.string.last_op_loop_cut)
                scrubLastOpParam1.configure(getString(R.string.param_position), 0.05f, 0.95f, 0.02f, f1, isInteger = false, format = "%.2f", default = 0.5f)
                scrubLastOpParam2.visibility = View.VISIBLE
                scrubLastOpParam2.configure(getString(R.string.param_width), 0f, 0.50f, 0.01f, f2, isInteger = false, format = "%.2f", default = 0f)
                scrubLastOpParam3.visibility = if (f2 > 0.001f) View.VISIBLE else View.GONE
                scrubLastOpParam3.configure(getString(R.string.param_segments), 1f, 6f, 1f, i1.coerceIn(1, 6).toFloat(), isInteger = true, default = 1f)
            }
            EngineBridge.LAST_OP_ADD_PRIMITIVE -> {
                when (kotlin.math.round(f1).toInt()) {
                    EngineBridge.PRIM_CYLINDER -> {
                        tvLastOpTitle.text = getString(R.string.last_op_add_cylinder)
                        scrubLastOpParam1.configure(getString(R.string.param_segments), 3f, 64f, 1f, i1.coerceIn(3, 64).toFloat(), isInteger = true, default = 16f)
                    }
                    EngineBridge.PRIM_CONE -> {
                        tvLastOpTitle.text = getString(R.string.last_op_add_cone)
                        scrubLastOpParam1.configure(getString(R.string.param_segments), 3f, 64f, 1f, i1.coerceIn(3, 64).toFloat(), isInteger = true, default = 16f)
                    }
                    EngineBridge.PRIM_SPHERE -> {
                        tvLastOpTitle.text = getString(R.string.last_op_add_sphere)
                        scrubLastOpParam1.configure(getString(R.string.param_segments), 6f, 48f, 1f, i1.coerceIn(6, 48).toFloat(), isInteger = true, default = 16f)
                        scrubLastOpParam2.visibility = View.VISIBLE
                        scrubLastOpParam2.configure(getString(R.string.param_rings), 4f, 32f, 1f, i2.coerceIn(4, 32).toFloat(), isInteger = true, default = 12f)
                    }
                    EngineBridge.PRIM_TORUS -> {
                        tvLastOpTitle.text = getString(R.string.last_op_add_torus)
                        scrubLastOpParam1.configure(getString(R.string.param_major_segs), 6f, 48f, 1f, i1.coerceIn(6, 48).toFloat(), isInteger = true, default = 20f)
                        scrubLastOpParam2.visibility = View.VISIBLE
                        scrubLastOpParam2.configure(getString(R.string.param_minor_segs), 4f, 24f, 1f, i2.coerceIn(4, 24).toFloat(), isInteger = true, default = 12f)
                    }
                    else -> {
                        adjustLastOpPanel.visibility = View.GONE
                        return
                    }
                }
            }
            else -> {
                adjustLastOpPanel.visibility = View.GONE
                return
            }
        }

        lastOpBody.visibility = View.VISIBLE
        adjustLastOpPanel.visibility = View.VISIBLE
    }

    private fun applyAdjustLastOpFromScrubbers(refreshStats: Boolean) {
        var f1 = currentLastOpF1
        var f2 = currentLastOpF2
        var i1 = currentLastOpI1
        var i2 = currentLastOpI2

        when (currentLastOpKind) {
            EngineBridge.LAST_OP_SUBDIVIDE -> {
                i1 = scrubLastOpParam1.getValue().toInt()
                f1 = scrubLastOpParam2.getValue()
            }
            EngineBridge.LAST_OP_TO_SPHERE,
            EngineBridge.LAST_OP_DECIMATE,
            EngineBridge.LAST_OP_EXTRUDE -> {
                f1 = scrubLastOpParam1.getValue()
            }
            EngineBridge.LAST_OP_INSET -> {
                f1 = scrubLastOpParam1.getValue()
                f2 = scrubLastOpParam2.getValue()
            }
            EngineBridge.LAST_OP_CIRCLE -> {
                f1 = scrubLastOpParam1.getValue()
                f2 = scrubLastOpParam2.getValue()
            }
            EngineBridge.LAST_OP_LOOP_CUT -> {
                f1 = scrubLastOpParam1.getValue()
                f2 = scrubLastOpParam2.getValue()
                i1 = scrubLastOpParam3.getValue().toInt().coerceIn(1, 6)
                scrubLastOpParam3.visibility = if (f2 > 0.001f) View.VISIBLE else View.GONE
            }
            EngineBridge.LAST_OP_BEVEL -> {
                f1 = scrubLastOpParam1.getValue()
                i1 = scrubLastOpParam2.getValue().toInt()
            }
            EngineBridge.LAST_OP_BRIDGE -> {
                i1 = scrubLastOpParam1.getValue().toInt()
                i2 = scrubLastOpParam2.getValue().toInt()
                f1 = scrubLastOpParam3.getValue()
            }
            EngineBridge.LAST_OP_SMOOTH -> {
                f1 = scrubLastOpParam1.getValue()
                i1 = scrubLastOpParam2.getValue().toInt()
            }
            EngineBridge.LAST_OP_ADD_PRIMITIVE -> {
                i1 = scrubLastOpParam1.getValue().toInt()
                i2 = if (scrubLastOpParam2.visibility == View.VISIBLE) scrubLastOpParam2.getValue().toInt() else 0
            }
            else -> return
        }

        currentLastOpF1 = f1
        currentLastOpF2 = f2
        currentLastOpI1 = i1
        currentLastOpI2 = i2

        viewport.queueEvent {
            EngineBridge.nativeAdjustLastOp(f1, f2, i1, i2)
            viewport.requestRender()
            if (refreshStats) {
                runOnUiThread { refreshStateFromEngine() }
            }
        }
    }

    private fun applyCurrentTheme() {
        val tokens = StudioTheme.resolve(prefs.themeId, prefs.accentId)
        currentThemeTokens = tokens
        val density = resources.displayMetrics.density

        window.decorView.setBackgroundColor(tokens.bg)
        window.statusBarColor = tokens.panel
        window.navigationBarColor = tokens.panel
        WindowInsetsControllerCompat(window, window.decorView).apply {
            isAppearanceLightStatusBars = tokens.isLight
            isAppearanceLightNavigationBars = tokens.isLight
        }
        findViewById<View>(R.id.topHeaderBar).background = StudioTheme.createDockedBgDrawable(tokens, density, DockEdge.BOTTOM)
        findViewById<View>(R.id.leftToolbarScroll).background = StudioTheme.createDockedBgDrawable(tokens, density, DockEdge.RIGHT)
        rightDrawer.background = StudioTheme.createDockedBgDrawable(tokens, density, DockEdge.LEFT)

        for (panelId in listOf(
            R.id.cameraQuickBar,
            R.id.modalHudBar,
            R.id.gizmoHudBar,
            R.id.modalActionBar,
            R.id.modalLoopCutBar,
            R.id.modalInsetBar,
            R.id.adjustLastOpPanel,
            R.id.transformFloatingPanel,
            R.id.transformToolsFloatingBar
        )) {
            findViewById<View>(panelId).background = StudioTheme.createFloatingPanelDrawable(tokens, density)
        }

        val textColors = StudioTheme.createButtonTextColors(tokens)
        val iconTints = StudioTheme.createIconTintColors(tokens)
        val thumbTint = StudioTheme.createSwitchThumbTint(tokens)
        val trackTint = StudioTheme.createSwitchTrackTint(tokens)

        val rootView = findViewById<View>(android.R.id.content)
        (rootView as? ViewGroup)?.getChildAt(0)?.setBackgroundColor(tokens.bg)
        applyThemeToViewTree(rootView, tokens, density, textColors, iconTints, thumbTint, trackTint)

        // Preserve semantic text colors on special labels/buttons
        tvStats.setTextColor(tokens.textMuted)
        tvLastOpTitle.setTextColor(tokens.accentText)
        tvTransformPanelTitle.setTextColor(tokens.accentText)
        tvModalStatus.setTextColor(tokens.accentText)
        tvGizmoHud.setTextColor(tokens.accentText)
        findViewById<Button>(R.id.btnModalCancel).setTextColor(tokens.danger)
        findViewById<Button>(R.id.btnObjDelete).setTextColor(tokens.danger)
        findViewById<Button>(R.id.btnOpDelete).setTextColor(tokens.danger)
        findViewById<Button>(R.id.btnFillFaces).setTextColor(tokens.accentText)
        findViewById<Button>(R.id.btnApplySubsurf).setTextColor(tokens.accentText)
        findViewById<Button>(R.id.btnApplySolidify).setTextColor(tokens.accentText)
        btnModalDefault.setTextColor(tokens.text)
        btnModalConfirm.setTextColor(tokens.accentText)
        updateSwatchSelectionUI()

        // Tokenize custom views
        for (scrubId in listOf(
            R.id.scrubLastOpParam1,
            R.id.scrubLastOpParam2,
            R.id.scrubLastOpParam3,
            R.id.scrubAutoSmoothAngle,
            R.id.scrubSolidifyThickness,
            R.id.scrubSculptRadius,
            R.id.scrubSculptStrength,
            R.id.scrubSubsurfLevels,
            R.id.scrubEdgeCrease,
            R.id.scrubArrayCount,
            R.id.scrubArrayOffsetX,
            R.id.scrubArrayOffsetY,
            R.id.scrubArrayOffsetZ,
            R.id.scrubModalLoopSpread,
            R.id.scrubModalLoopSegs,
            R.id.scrubModalInsetThickness,
            R.id.scrubModalInsetDepth,
            R.id.scrubLocX,
            R.id.scrubLocY,
            R.id.scrubLocZ,
            R.id.scrubRotX,
            R.id.scrubRotY,
            R.id.scrubRotZ,
            R.id.scrubScaleX,
            R.id.scrubScaleY,
            R.id.scrubScaleZ
        )) {
            findViewById<ScrubNumberView>(scrubId).applyTheme(tokens)
        }
        contextMenu.applyTheme(tokens)
        pieMenu.applyTheme(tokens)
        selectionBoxOverlay.applyTheme(tokens)
        orientationGizmo.applyTheme(tokens)
        btnExitFocus.background = StudioTheme.createFloatingPanelDrawable(tokens, density)

        // Sync OpenGL ES 3.0 viewport canvas & grid luminance
        val r = android.graphics.Color.red(tokens.bg) / 255f
        val g = android.graphics.Color.green(tokens.bg) / 255f
        val b = android.graphics.Color.blue(tokens.bg) / 255f
        viewport.queueEvent {
            EngineBridge.nativeSetViewportBgColor(r, g, b)
            viewport.requestRender()
        }

        // Re-tint outliner rows immediately
        refreshStateFromEngine()
    }

    private fun applyThemeToViewTree(
        view: View,
        tokens: ThemeTokens,
        density: Float,
        textColors: ColorStateList,
        iconTints: ColorStateList,
        thumbTint: ColorStateList,
        trackTint: ColorStateList
    ) {
        if (view.id == R.id.paletteGrid) return
        if (view is ScrubNumberView) return
        if (view is ContextMenuOverlayView || view is PieMenuOverlayView || view is SelectionBoxOverlayView) return

        when (view) {
            is SwitchMaterial -> {
                view.setTextColor(tokens.text)
                view.thumbTintList = thumbTint
                view.trackTintList = trackTint
            }
            is Button -> {
                view.background = StudioTheme.createGhostButtonDrawable(tokens, density)
                view.setTextColor(textColors)
                TextViewCompat.setCompoundDrawableTintList(view, iconTints)
                StudioTheme.attachPressScale(view)
            }
            is ImageButton -> {
                view.background = StudioTheme.createGhostButtonDrawable(tokens, density)
                ImageViewCompat.setImageTintList(view, iconTints)
                StudioTheme.attachPressScale(view)
            }
            is TextView -> {
                if (view.id != R.id.tvStats && view.id != R.id.tvLastOpTitle && view.id != R.id.tvModalStatus) {
                    view.setTextColor(tokens.textMuted)
                }
            }
            else -> {
                val lp = view.layoutParams
                if (lp != null && view !is ViewGroup) {
                    val oneDp = (1.5f * density).toInt().coerceAtLeast(2)
                    if (lp.height in 1..oneDp || lp.width in 1..oneDp) {
                        view.setBackgroundColor(tokens.border)
                    }
                }
            }
        }

        if (view is ViewGroup && view.id != R.id.outlinerContainer) {
            for (i in 0 until view.childCount) {
                applyThemeToViewTree(view.getChildAt(i), tokens, density, textColors, iconTints, thumbTint, trackTint)
            }
        }
    }

    private fun buildThemePickerSection(onChanged: () -> Unit): LinearLayout {
        val density = resources.displayMetrics.density
        val tokens = currentThemeTokens
        val container = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
        }

        val themeLabel = TextView(this).apply {
            text = getString(R.string.settings_theme)
            setTextColor(tokens.accentText)
            textSize = 13f
            setPadding(0, 0, 0, (6f * density).toInt())
        }
        container.addView(themeLabel)

        val themes = listOf(
            AppPreferences.THEME_KORBELO_DARK to getString(R.string.theme_korbelo_dark),
            AppPreferences.THEME_BLENDER_CLASSIC to getString(R.string.theme_blender_classic),
            AppPreferences.THEME_STUDIO_LIGHT to getString(R.string.theme_studio_light),
            AppPreferences.THEME_MIDNIGHT to getString(R.string.theme_midnight)
        )

        val themeButtons = mutableListOf<Pair<String, Button>>()
        val row1 = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        val row2 = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            ).apply { topMargin = (6f * density).toInt() }
        }

        fun refreshPickerColors() {
            val t = currentThemeTokens
            themeLabel.setTextColor(t.accentText)
            val txtColors = StudioTheme.createButtonTextColors(t)
            for ((tid, btn) in themeButtons) {
                btn.isSelected = (prefs.themeId == tid)
                btn.background = StudioTheme.createGhostButtonDrawable(t, density)
                btn.setTextColor(txtColors)
            }
        }

        themes.forEachIndexed { idx, (tid, label) ->
            val btn = androidx.appcompat.widget.AppCompatButton(this).apply {
                text = label
                textSize = 13f
                isAllCaps = false
                minHeight = (42f * density).toInt()
                isSelected = (prefs.themeId == tid)
                background = StudioTheme.createGhostButtonDrawable(tokens, density)
                setTextColor(StudioTheme.createButtonTextColors(tokens))
                layoutParams = LinearLayout.LayoutParams(0, (42f * density).toInt(), 1f).apply {
                    if (idx % 2 == 0) marginEnd = (6f * density).toInt()
                }
                setOnClickListener {
                    prefs.themeId = tid
                    applyCurrentTheme()
                    refreshPickerColors()
                    onChanged()
                }
                StudioTheme.attachPressScale(this)
            }
            themeButtons.add(tid to btn)
            (if (idx < 2) row1 else row2).addView(btn)
        }
        container.addView(row1)
        container.addView(row2)

        val accentLabel = TextView(this).apply {
            text = getString(R.string.settings_accent)
            setTextColor(tokens.textMuted)
            textSize = 12.5f
            setPadding(0, (12f * density).toInt(), 0, (6f * density).toInt())
        }
        container.addView(accentLabel)

        val accentRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        val accents = listOf(
            AppPreferences.ACCENT_TEAL to R.string.accent_teal,
            AppPreferences.ACCENT_INDIGO to R.string.accent_indigo,
            AppPreferences.ACCENT_AMBER to R.string.accent_amber,
            AppPreferences.ACCENT_BLUE to R.string.accent_blue,
            AppPreferences.ACCENT_ROSE to R.string.accent_rose
        )
        val swatchViews = mutableListOf<Pair<String, View>>()

        fun refreshAccentSwatches() {
            val t = currentThemeTokens
            accentLabel.setTextColor(t.textMuted)
            for ((aid, v) in swatchViews) {
                val active = (prefs.accentId == aid) || (prefs.accentId == AppPreferences.ACCENT_AUTO && StudioTheme.accentSwatchColor(aid) == t.accent)
                val bg = android.graphics.drawable.GradientDrawable().apply {
                    shape = android.graphics.drawable.GradientDrawable.RECTANGLE
                    cornerRadius = 6f * density
                    setColor(StudioTheme.accentSwatchColor(aid))
                    if (active) setStroke((2.5f * density).toInt(), t.text)
                }
                v.background = bg
            }
        }

        for ((aid, labelRes) in accents) {
            val sw = View(this).apply {
                contentDescription = getString(labelRes)
                layoutParams = LinearLayout.LayoutParams((42f * density).toInt(), (42f * density).toInt()).apply {
                    marginEnd = (8f * density).toInt()
                }
                setOnClickListener {
                    prefs.accentId = aid
                    applyCurrentTheme()
                    refreshPickerColors()
                    refreshAccentSwatches()
                    onChanged()
                }
            }
            swatchViews.add(aid to sw)
            accentRow.addView(sw)
        }
        refreshAccentSwatches()
        container.addView(accentRow)
        return container
    }

    private fun showThemeQuickDialog() {
        val density = resources.displayMetrics.density
        val pad = (16f * density).toInt()
        val body = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, pad, pad, pad)
        }
        var dlgRef: AlertDialog? = null
        body.addView(buildThemePickerSection {
            dlgRef?.let { StudioTheme.styleAlertDialog(it, currentThemeTokens, density) }
        })

        val dlg = AlertDialog.Builder(this, R.style.KorbeloDialogTheme)
            .setTitle(R.string.settings_theme)
            .setView(body)
            .setPositiveButton(R.string.dialog_ok, null)
            .create()
        dlgRef = dlg
        dlg.show()
        StudioTheme.styleAlertDialog(dlg, currentThemeTokens, density)
    }

    private fun showSettingsDialog() {
        val density = resources.displayMetrics.density
        val pad = (18f * density).toInt()
        val tokens = currentThemeTokens
        val textPrimary = tokens.text
        val textSecondary = tokens.textMuted
        val accent = tokens.accent
        val thumbTint = StudioTheme.createSwitchThumbTint(tokens)
        val trackTint = StudioTheme.createSwitchTrackTint(tokens)

        var draftLang = prefs.language
        var draftMenuStyle = prefs.menuStyle
        var draftUndo = prefs.maxUndoSteps
        var draftAutoPersp = prefs.autoPerspective
        var draftSens = prefs.orbitSensitivity
        var draftInvertY = prefs.invertOrbitY
        var draftShowGrid = prefs.showGrid
        var draftShowStats = prefs.showStats
        var draftShowPerfHud = prefs.showPerfHud
        var draftAutoSave = prefs.autoSave
        var draftDefaultBrush = prefs.defaultBrushSelect

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, (10f * density).toInt(), pad, (10f * density).toInt())
        }

        val dialogSwitches = mutableListOf<SwitchMaterial>()
        val dialogHeaders = mutableListOf<TextView>()
        val dialogRadios = mutableListOf<RadioButton>()
        val dialogDividers = mutableListOf<View>()
        val dialogScrubs = mutableListOf<ScrubNumberView>()
        var dlgRef: AlertDialog? = null

        fun refreshDialogTheme() {
            val t = currentThemeTokens
            val swThumb = StudioTheme.createSwitchThumbTint(t)
            val swTrack = StudioTheme.createSwitchTrackTint(t)
            val rTint = ColorStateList.valueOf(t.accent)
            for (h in dialogHeaders) h.setTextColor(t.accentText)
            for (d in dialogDividers) d.setBackgroundColor(t.border)
            for (sw in dialogSwitches) {
                sw.setTextColor(t.text)
                sw.thumbTintList = swThumb
                sw.trackTintList = swTrack
            }
            for (rb in dialogRadios) {
                rb.setTextColor(t.text)
                rb.buttonTintList = rTint
            }
            for (sc in dialogScrubs) sc.applyTheme(t)
            dlgRef?.let { StudioTheme.styleAlertDialog(it, t, density) }
        }

        // Theme & Accent picker (applies immediately live)
        root.addView(buildThemePickerSection { refreshDialogTheme() })
        val divider = View(this).apply {
            setBackgroundColor(tokens.border)
            layoutParams = LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                (1f * density).toInt().coerceAtLeast(1)
            ).apply {
                topMargin = (12f * density).toInt()
                bottomMargin = (10f * density).toInt()
            }
        }
        dialogDividers.add(divider)
        root.addView(divider)

        fun makeSwitch(titleRes: Int, checked: Boolean, onChanged: (Boolean) -> Unit): SwitchMaterial {
            return SwitchMaterial(this).apply {
                text = getString(titleRes)
                setTextColor(textPrimary)
                textSize = 13.5f
                minHeight = (44f * density).toInt()
                isChecked = checked
                thumbTintList = thumbTint
                trackTintList = trackTint
                setOnCheckedChangeListener { _, isChecked -> onChanged(isChecked) }
                dialogSwitches.add(this)
            }
        }

        // 0. Language selector (TR / EN)
        val langLabel = TextView(this).apply {
            text = getString(R.string.settings_language)
            setTextColor(tokens.accentText)
            textSize = 13f
            dialogHeaders.add(this)
        }
        val langGroup = RadioGroup(this).apply {
            orientation = RadioGroup.HORIZONTAL
        }
        val rbTr = RadioButton(this).apply {
            id = View.generateViewId()
            text = getString(R.string.settings_lang_tr)
            textSize = 13.5f
            minHeight = (44f * density).toInt()
            setTextColor(textPrimary)
            buttonTintList = ColorStateList.valueOf(accent)
            dialogRadios.add(this)
        }
        val rbEn = RadioButton(this).apply {
            id = View.generateViewId()
            text = getString(R.string.settings_lang_en)
            textSize = 13.5f
            minHeight = (44f * density).toInt()
            setPadding((14f * density).toInt(), 0, 0, 0)
            setTextColor(textPrimary)
            buttonTintList = ColorStateList.valueOf(accent)
            dialogRadios.add(this)
        }
        langGroup.addView(rbTr)
        langGroup.addView(rbEn)
        if (draftLang == AppPreferences.LANG_EN) rbEn.isChecked = true else rbTr.isChecked = true
        langGroup.setOnCheckedChangeListener { _, checkedId ->
            draftLang = if (checkedId == rbEn.id) AppPreferences.LANG_EN else AppPreferences.LANG_TR
        }
        root.addView(langLabel)
        root.addView(langGroup)

        // 1. Stylus menu style
        val menuLabel = TextView(this).apply {
            text = getString(R.string.settings_menu_style)
            setTextColor(tokens.accentText)
            textSize = 13f
            dialogHeaders.add(this)
        }
        val radioGroup = RadioGroup(this).apply {
            orientation = RadioGroup.HORIZONTAL
        }
        val rbNormal = RadioButton(this).apply {
            id = View.generateViewId()
            text = getString(R.string.settings_menu_normal)
            textSize = 13.5f
            minHeight = (44f * density).toInt()
            setTextColor(textPrimary)
            buttonTintList = ColorStateList.valueOf(accent)
            dialogRadios.add(this)
        }
        val rbPie = RadioButton(this).apply {
            id = View.generateViewId()
            text = getString(R.string.settings_menu_pie)
            textSize = 13.5f
            minHeight = (44f * density).toInt()
            setPadding((14f * density).toInt(), 0, 0, 0)
            setTextColor(textPrimary)
            buttonTintList = ColorStateList.valueOf(accent)
            dialogRadios.add(this)
        }
        radioGroup.addView(rbNormal)
        radioGroup.addView(rbPie)
        if (draftMenuStyle == AppPreferences.MENU_PIE) rbPie.isChecked = true else rbNormal.isChecked = true
        radioGroup.setOnCheckedChangeListener { _, checkedId ->
            draftMenuStyle = if (checkedId == rbPie.id) AppPreferences.MENU_PIE else AppPreferences.MENU_NORMAL
        }
        root.addView(menuLabel)
        root.addView(radioGroup)

        // 2. Undo limit (10..64) scrub control
        val undoScrub = ScrubNumberView(this).apply {
            configure(
                label = "${getString(R.string.settings_undo_limit)} (${AppPreferences.UNDO_MIN}-${AppPreferences.UNDO_MAX})",
                min = AppPreferences.UNDO_MIN.toFloat(),
                max = AppPreferences.UNDO_MAX.toFloat(),
                step = 1f,
                current = draftUndo.toFloat(),
                isInteger = true,
                default = 32f
            )
            onValueChanged = { value, _ -> draftUndo = value.toInt() }
            applyTheme(tokens)
            dialogScrubs.add(this)
        }
        root.addView(
            undoScrub,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                (42f * density).toInt()
            ).apply {
                topMargin = (8f * density).toInt()
                bottomMargin = (8f * density).toInt()
            }
        )

        // 3. Orbit sensitivity (0.5x..2.0x) scrub control
        val sensScrub = ScrubNumberView(this).apply {
            configure(
                label = getString(R.string.settings_orbit_sens),
                min = 0.5f,
                max = 2.0f,
                step = 0.1f,
                current = draftSens,
                isInteger = false,
                format = "%.1f",
                suffix = "x",
                default = 1.0f
            )
            onValueChanged = { value, _ -> draftSens = value }
            applyTheme(tokens)
            dialogScrubs.add(this)
        }
        root.addView(
            sensScrub,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                (42f * density).toInt()
            ).apply {
                bottomMargin = (8f * density).toInt()
            }
        )

        // 4..9 Blender switches
        root.addView(makeSwitch(R.string.settings_auto_persp, draftAutoPersp) { draftAutoPersp = it })
        root.addView(makeSwitch(R.string.settings_invert_y, draftInvertY) { draftInvertY = it })
        root.addView(makeSwitch(R.string.settings_show_grid, draftShowGrid) { draftShowGrid = it })
        root.addView(makeSwitch(R.string.settings_show_stats, draftShowStats) { draftShowStats = it })
        root.addView(makeSwitch(R.string.settings_show_perf_hud, draftShowPerfHud) { draftShowPerfHud = it })
        root.addView(makeSwitch(R.string.settings_auto_save, draftAutoSave) { draftAutoSave = it })
        root.addView(makeSwitch(R.string.settings_default_brush, draftDefaultBrush) { draftDefaultBrush = it })

        val scroll = ScrollView(this).apply { addView(root) }

        val dlg = AlertDialog.Builder(this, R.style.KorbeloDialogTheme)
            .setTitle(R.string.settings_title)
            .setView(scroll)
            .setPositiveButton(R.string.dialog_ok) { _, _ ->
                val langChanged = draftLang != prefs.language
                prefs.language = draftLang
                prefs.menuStyle = draftMenuStyle
                prefs.maxUndoSteps = draftUndo
                prefs.autoPerspective = draftAutoPersp
                prefs.orbitSensitivity = draftSens
                prefs.invertOrbitY = draftInvertY
                prefs.showGrid = draftShowGrid
                prefs.showStats = draftShowStats
                prefs.showPerfHud = draftShowPerfHud
                prefs.autoSave = draftAutoSave
                prefs.defaultBrushSelect = draftDefaultBrush
                if (langChanged) {
                    val target = File(filesDir, AUTOSAVE_FILE)
                    viewport.queueEvent {
                        try {
                            val data = EngineBridge.nativeSaveProject()
                            if (data.isNotEmpty()) target.writeBytes(data)
                        } catch (_: Throwable) {}
                        runOnUiThread { recreate() }
                    }
                } else {
                    applyPreferencesToEngine()
                }
            }
            .setNeutralButton(R.string.settings_reset) { _, _ ->
                val langChanged = prefs.language != AppPreferences.LANG_TR
                prefs.resetDefaults()
                if (langChanged) {
                    val target = File(filesDir, AUTOSAVE_FILE)
                    viewport.queueEvent {
                        try {
                            val data = EngineBridge.nativeSaveProject()
                            if (data.isNotEmpty()) target.writeBytes(data)
                        } catch (_: Throwable) {}
                        runOnUiThread { recreate() }
                    }
                } else {
                    applyPreferencesToEngine()
                }
            }
            .setNegativeButton(R.string.dialog_cancel, null)
            .create()
        dlgRef = dlg
        dlg.show()
        StudioTheme.styleAlertDialog(dlg, currentThemeTokens, density)
    }

    /**
     * Converts Android ARGB color (0xAARRGGBB) to packed RGBA (0xRRGGBBAA).
     */
    private fun argbToRgbaInt(argb: Int): Int {
        val r = (argb ushr 16) and 0xFF
        val g = (argb ushr 8) and 0xFF
        val b = argb and 0xFF
        val a = (argb ushr 24) and 0xFF
        return (r shl 24) or (g shl 16) or (b shl 8) or a
    }
}
