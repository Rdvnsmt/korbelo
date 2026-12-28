package com.korbelo.app

import android.content.Context
import android.content.SharedPreferences

class AppPreferences(context: Context) {

    companion object {
        private const val PREFS_NAME = "korbelo_prefs"

        const val MENU_NORMAL = "normal"
        const val MENU_PIE = "pie"

        const val LANG_TR = "tr"
        const val LANG_EN = "en"

        const val THEME_KORBELO_DARK = "korbelo_dark"
        const val THEME_BLENDER_CLASSIC = "blender_classic"
        const val THEME_STUDIO_LIGHT = "studio_light"
        const val THEME_MIDNIGHT = "midnight"

        const val ACCENT_AUTO = "auto"
        const val ACCENT_TEAL = "teal"
        const val ACCENT_INDIGO = "indigo"
        const val ACCENT_AMBER = "amber"
        const val ACCENT_BLUE = "blue"
        const val ACCENT_ROSE = "rose"

        const val UNDO_MIN = 10
        const val UNDO_MAX = 64
        const val UNDO_DEFAULT = 32

        private const val KEY_MENU_STYLE = "menu_style"
        private const val KEY_LANGUAGE = "app_language"
        private const val KEY_THEME_ID = "app_theme_id"
        private const val KEY_ACCENT_ID = "app_accent_id"
        private const val KEY_MAX_UNDO = "max_undo_steps"
        private const val KEY_AUTO_PERSP = "auto_perspective"
        private const val KEY_ORBIT_SENS = "orbit_sensitivity"
        private const val KEY_INVERT_Y = "invert_orbit_y"
        private const val KEY_SHOW_GRID = "show_grid"
        private const val KEY_SHOW_STATS = "show_stats"
        private const val KEY_SHOW_PERF_HUD = "show_perf_hud"
        private const val KEY_AUTO_SAVE = "auto_save"
        private const val KEY_DEFAULT_BRUSH = "default_brush_select"
    }

    private val prefs: SharedPreferences =
        context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)

    var menuStyle: String
        get() = prefs.getString(KEY_MENU_STYLE, MENU_NORMAL) ?: MENU_NORMAL
        set(value) {
            val safe = if (value == MENU_PIE) MENU_PIE else MENU_NORMAL
            prefs.edit().putString(KEY_MENU_STYLE, safe).apply()
        }

    var language: String
        get() = prefs.getString(KEY_LANGUAGE, LANG_TR) ?: LANG_TR
        set(value) {
            val safe = if (value == LANG_EN) LANG_EN else LANG_TR
            prefs.edit().putString(KEY_LANGUAGE, safe).apply()
        }

    var themeId: String
        get() = prefs.getString(KEY_THEME_ID, THEME_KORBELO_DARK) ?: THEME_KORBELO_DARK
        set(value) {
            val safe = when (value) {
                THEME_BLENDER_CLASSIC, THEME_STUDIO_LIGHT, THEME_MIDNIGHT -> value
                else -> THEME_KORBELO_DARK
            }
            prefs.edit().putString(KEY_THEME_ID, safe).apply()
        }

    var accentId: String
        get() = prefs.getString(KEY_ACCENT_ID, ACCENT_AUTO) ?: ACCENT_AUTO
        set(value) {
            val safe = when (value) {
                ACCENT_TEAL, ACCENT_INDIGO, ACCENT_AMBER, ACCENT_BLUE, ACCENT_ROSE -> value
                else -> ACCENT_AUTO
            }
            prefs.edit().putString(KEY_ACCENT_ID, safe).apply()
        }

    var maxUndoSteps: Int
        get() = prefs.getInt(KEY_MAX_UNDO, UNDO_DEFAULT).coerceIn(UNDO_MIN, UNDO_MAX)
        set(value) {
            prefs.edit().putInt(KEY_MAX_UNDO, value.coerceIn(UNDO_MIN, UNDO_MAX)).apply()
        }

    var autoPerspective: Boolean
        get() = prefs.getBoolean(KEY_AUTO_PERSP, true)
        set(value) { prefs.edit().putBoolean(KEY_AUTO_PERSP, value).apply() }

    var orbitSensitivity: Float
        get() = prefs.getFloat(KEY_ORBIT_SENS, 1.0f).coerceIn(0.5f, 2.0f)
        set(value) { prefs.edit().putFloat(KEY_ORBIT_SENS, value.coerceIn(0.5f, 2.0f)).apply() }

    var invertOrbitY: Boolean
        get() = prefs.getBoolean(KEY_INVERT_Y, false)
        set(value) { prefs.edit().putBoolean(KEY_INVERT_Y, value).apply() }

    var showGrid: Boolean
        get() = prefs.getBoolean(KEY_SHOW_GRID, true)
        set(value) { prefs.edit().putBoolean(KEY_SHOW_GRID, value).apply() }

    var showStats: Boolean
        get() = prefs.getBoolean(KEY_SHOW_STATS, true)
        set(value) { prefs.edit().putBoolean(KEY_SHOW_STATS, value).apply() }

    var showPerfHud: Boolean
        get() = prefs.getBoolean(KEY_SHOW_PERF_HUD, false)
        set(value) { prefs.edit().putBoolean(KEY_SHOW_PERF_HUD, value).apply() }

    var autoSave: Boolean
        get() = prefs.getBoolean(KEY_AUTO_SAVE, true)
        set(value) { prefs.edit().putBoolean(KEY_AUTO_SAVE, value).apply() }

    var defaultBrushSelect: Boolean
        get() = prefs.getBoolean(KEY_DEFAULT_BRUSH, false)
        set(value) { prefs.edit().putBoolean(KEY_DEFAULT_BRUSH, value).apply() }

    fun resetDefaults() {
        prefs.edit()
            .putString(KEY_MENU_STYLE, MENU_NORMAL)
            .putString(KEY_LANGUAGE, LANG_TR)
            .putString(KEY_THEME_ID, THEME_KORBELO_DARK)
            .putString(KEY_ACCENT_ID, ACCENT_AUTO)
            .putInt(KEY_MAX_UNDO, UNDO_DEFAULT)
            .putBoolean(KEY_AUTO_PERSP, true)
            .putFloat(KEY_ORBIT_SENS, 1.0f)
            .putBoolean(KEY_INVERT_Y, false)
            .putBoolean(KEY_SHOW_GRID, true)
            .putBoolean(KEY_SHOW_STATS, true)
            .putBoolean(KEY_SHOW_PERF_HUD, false)
            .putBoolean(KEY_AUTO_SAVE, true)
            .putBoolean(KEY_DEFAULT_BRUSH, false)
            .apply()
    }
}
