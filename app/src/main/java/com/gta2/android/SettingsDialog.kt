package com.gta2.android

import android.app.AlertDialog
import android.content.Context
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.TextView
import androidx.appcompat.widget.SwitchCompat
import java.io.File
import java.util.Properties

enum class ControlScheme(val id: Int) {
    CLASSIC(0),
    COMPACT(1);

    companion object {
        fun fromId(id: Int): ControlScheme? = entries.firstOrNull { it.id == id }
    }
}

enum class ControlMode(val id: Int) {
    MENU(0),
    ON_FOOT(1),
    IN_CAR(2);

    companion object {
        fun fromId(id: Int): ControlMode? = entries.firstOrNull { it.id == id }
    }
}

data class GameSettings(
    var widescreen: Boolean = true,
    var modernCamera: Boolean = true,
    var interpolation: Boolean = true,
    var hudEdges: Boolean = true,
    var showTouchControls: Boolean = true,
    var modern8WayWalk: Boolean = true,
    var portraitScheme: ControlScheme = ControlScheme.CLASSIC,
    var landscapeScheme: ControlScheme = ControlScheme.CLASSIC,
    var portraitDualScreen: Boolean = true,
    var cameraBias: Float = 0.0f,
    var masterVolume: Int = 100,
    var portraitTouchOpacity: Int = 65,
    var landscapeTouchOpacity: Int = 30,
    var portraitTouchScale: Int = 75,
    var landscapeTouchScale: Int = 75,
    var portraitHudScale: Int = 180,
    var portraitViewportHudScale: Int = 85,
    var landscapeHudScale: Int = 90,
    var portraitZoom: Int = 200,
    var landscapeZoom: Int = 100,
    // Game Settings
    var fancyLighting: Boolean = true,
    var dayNightCycle: Boolean = true,
    var duskLighting: Boolean = true,
    var explodingScores: Boolean = true,
    var maxFrameRate: Boolean = true,
    var showPlayerNames: Boolean = true,
    var do3dSound: Boolean = true,
    var playIntroMovie: Boolean = true,
    var textSpeed: Int = 3,
    var gamma: Int = 10,
    var sfxVolume: Int = 127,
    var musicVolume: Int = 100
)

object SettingsDialog {
    fun show(
        context: Context,
        settings: GameSettings,
        openManagerTab: Boolean = false,
        onDismiss: () -> Unit = {},
        onApply: (GameSettings) -> Unit
    ) {
        val pad = (16 * context.resources.displayMetrics.density).toInt()
        val root = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, pad / 2, pad, pad)
        }

        val tabBar = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, 0, 0, pad / 2)
        }
        val btnAndroid = Button(context).apply { text = "Display" }
        val btnControls = Button(context).apply { text = "Controls" }
        val btnManager = Button(context).apply { text = "Game" }
        val lp = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        tabBar.addView(btnAndroid, lp)
        tabBar.addView(btnControls, lp)
        tabBar.addView(btnManager, lp)
        root.addView(tabBar)

        fun styleTabs(buttons: List<Button>, activeIndex: Int) {
            buttons.forEachIndexed { idx, btn ->
                btn.alpha = if (idx == activeIndex) 1.0f else 0.45f
            }
        }
        val mainButtons = listOf(btnAndroid, btnControls, btnManager)
        styleTabs(mainButtons, if (openManagerTab) 2 else 0)

        val androidTab = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            visibility = if (openManagerTab) View.GONE else View.VISIBLE
        }
        val controlsTab = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            visibility = View.GONE
        }
        val managerTab = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            visibility = if (openManagerTab) View.VISIBLE else View.GONE
        }

        fun addSwitch(parent: LinearLayout, title: String, initial: Boolean, onChange: (Boolean) -> Unit) {
            val sw = SwitchCompat(context).apply {
                text = title
                isChecked = initial
                setPadding(0, pad / 2, 0, pad / 2)
                setOnCheckedChangeListener { _, checked -> onChange(checked) }
            }
            parent.addView(sw)
        }

        fun addSlider(parent: LinearLayout, title: String, max: Int, initial: Int, onChange: (Int) -> Unit) {
            val label = TextView(context).apply {
                text = context.getString(R.string.slider_value, title, initial)
                setPadding(0, pad / 2, 0, 4)
            }
            val bar = SeekBar(context).apply {
                this.max = max
                progress = initial
                setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                    override fun onProgressChanged(sb: SeekBar?, p: Int, fromUser: Boolean) {
                        label.text = context.getString(R.string.slider_value, title, p)
                        onChange(p)
                    }
                    override fun onStartTrackingTouch(sb: SeekBar?) {}
                    override fun onStopTrackingTouch(sb: SeekBar?) {}
                })
            }
            parent.addView(label)
            parent.addView(bar)
        }

        // Display tab (graphics + Portrait/Landscape subtabs)
        addSwitch(androidTab, "Widescreen Fill", settings.widescreen) { settings.widescreen = it }
        addSwitch(androidTab, "Smooth Zoom", settings.modernCamera) { settings.modernCamera = it }
        addSwitch(androidTab, "60/120 FPS Frame Interpolation", settings.interpolation) { settings.interpolation = it }
        addSwitch(androidTab, "Dynamic Lighting", settings.fancyLighting) { settings.fancyLighting = it }
        addSwitch(androidTab, "Day / Night Cycle", settings.dayNightCycle) { settings.dayNightCycle = it }
        addSwitch(androidTab, "Dusk Lighting (Off = Noon)", settings.duskLighting) { settings.duskLighting = it }
        addSlider(androidTab, "Gamma", 20, settings.gamma) { settings.gamma = it }

        val orientBar = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, pad / 2, 0, pad / 4)
        }
        val btnPortrait = Button(context).apply { text = "Portrait" }
        val btnLandscape = Button(context).apply { text = "Landscape" }
        orientBar.addView(btnPortrait, lp)
        orientBar.addView(btnLandscape, lp)
        androidTab.addView(orientBar)

        val portraitSubTab = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            visibility = View.VISIBLE
        }
        val landscapeSubTab = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            visibility = View.GONE
        }
        addSwitch(portraitSubTab, "Compact Control Scheme (Off = Classic)", settings.portraitScheme == ControlScheme.COMPACT) {
            settings.portraitScheme = if (it) ControlScheme.COMPACT else ControlScheme.CLASSIC
        }
        addSwitch(portraitSubTab, "Dual-Screen HUD", settings.portraitDualScreen) {
            settings.portraitDualScreen = it
        }
        addSlider(portraitSubTab, "Zoom (%)", 300, settings.portraitZoom) { settings.portraitZoom = it.coerceAtLeast(100) }
        addSlider(portraitSubTab, "In-Game HUD Scale (%)", 300, settings.portraitHudScale) { settings.portraitHudScale = it.coerceAtLeast(50) }
        addSlider(portraitSubTab, "Viewport HUD Scale (%)", 150, settings.portraitViewportHudScale) { settings.portraitViewportHudScale = it.coerceAtLeast(50) }
        addSlider(portraitSubTab, "Touch Controls Opacity (%)", 100, settings.portraitTouchOpacity) { settings.portraitTouchOpacity = it }
        addSlider(portraitSubTab, "Touch Controls Scale (%)", 130, settings.portraitTouchScale) { settings.portraitTouchScale = it.coerceAtLeast(40) }

        addSwitch(landscapeSubTab, "Compact Control Scheme (Off = Classic)", settings.landscapeScheme == ControlScheme.COMPACT) {
            settings.landscapeScheme = if (it) ControlScheme.COMPACT else ControlScheme.CLASSIC
        }
        addSlider(landscapeSubTab, "Zoom (%)", 300, settings.landscapeZoom) { settings.landscapeZoom = it.coerceAtLeast(100) }
        addSlider(landscapeSubTab, "In-Game HUD Scale (%)", 300, settings.landscapeHudScale) { settings.landscapeHudScale = it.coerceAtLeast(50) }
        addSlider(landscapeSubTab, "Touch Controls Opacity (%)", 100, settings.landscapeTouchOpacity) { settings.landscapeTouchOpacity = it }
        addSlider(landscapeSubTab, "Touch Controls Scale (%)", 130, settings.landscapeTouchScale) { settings.landscapeTouchScale = it.coerceAtLeast(40) }

        val orientButtons = listOf(btnPortrait, btnLandscape)
        styleTabs(orientButtons, 0)
        btnPortrait.setOnClickListener {
            portraitSubTab.visibility = View.VISIBLE
            landscapeSubTab.visibility = View.GONE
            styleTabs(orientButtons, 0)
        }
        btnLandscape.setOnClickListener {
            portraitSubTab.visibility = View.GONE
            landscapeSubTab.visibility = View.VISIBLE
            styleTabs(orientButtons, 1)
        }
        androidTab.addView(portraitSubTab)
        androidTab.addView(landscapeSubTab)

        // Controls tab
        addSwitch(controlsTab, "Show Touch Controls", settings.showTouchControls) { settings.showTouchControls = it }
        addSwitch(controlsTab, "8-Way Walk Stick", settings.modern8WayWalk) { settings.modern8WayWalk = it }

        // Game tab (audio & gameplay)
        addSlider(managerTab, "Master Volume", 127, settings.masterVolume) { settings.masterVolume = it }
        addSlider(managerTab, "SFX Volume", 127, settings.sfxVolume) { settings.sfxVolume = it }
        addSlider(managerTab, "Music / CD Volume", 127, settings.musicVolume) { settings.musicVolume = it }
        addSwitch(managerTab, "3D Sound", settings.do3dSound) { settings.do3dSound = it }
        addSwitch(managerTab, "Exploding Scores", settings.explodingScores) { settings.explodingScores = it }
        addSwitch(managerTab, "Frame Rate Limiter", settings.maxFrameRate) { settings.maxFrameRate = it }
        addSwitch(managerTab, "Show Player Names", settings.showPlayerNames) { settings.showPlayerNames = it }
        addSwitch(managerTab, "Play Intro Movie", settings.playIntroMovie) { settings.playIntroMovie = it }
        addSlider(managerTab, "Text Speed", 5, settings.textSpeed) { settings.textSpeed = it.coerceAtLeast(1) }

        btnAndroid.setOnClickListener {
            androidTab.visibility = View.VISIBLE
            controlsTab.visibility = View.GONE
            managerTab.visibility = View.GONE
            styleTabs(mainButtons, 0)
        }
        btnControls.setOnClickListener {
            androidTab.visibility = View.GONE
            controlsTab.visibility = View.VISIBLE
            managerTab.visibility = View.GONE
            styleTabs(mainButtons, 1)
        }
        btnManager.setOnClickListener {
            androidTab.visibility = View.GONE
            controlsTab.visibility = View.GONE
            managerTab.visibility = View.VISIBLE
            styleTabs(mainButtons, 2)
        }

        val content = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            addView(androidTab)
            addView(controlsTab)
            addView(managerTab)
        }
        root.addView(ScrollView(context).apply { addView(content) })

        AlertDialog.Builder(context)
            .setTitle("GTA2 Settings")
            .setView(root)
            .setPositiveButton("Apply") { _, _ -> onApply(settings) }
            .setNegativeButton("Close", null)
            .setOnDismissListener { onDismiss() }
            .show()
    }
}
