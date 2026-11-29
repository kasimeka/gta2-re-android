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
    var cameraBias: Float = 0.0f,
    var masterVolume: Int = 100,
    var touchOpacity: Int = 30,
    var touchScale: Int = 75,
    var hudScale: Int = 90,
    var portraitZoom: Int = 200,
    var landscapeZoom: Int = 150,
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
        val btnAndroid = Button(context).apply { text = context.getString(R.string.tab_android) }
        val btnControls = Button(context).apply { text = "Controls" }
        val btnManager = Button(context).apply { text = context.getString(R.string.tab_manager) }
        val lp = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        tabBar.addView(btnAndroid, lp)
        tabBar.addView(btnControls, lp)
        tabBar.addView(btnManager, lp)
        root.addView(tabBar)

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

        // Android tab
        addSwitch(androidTab, "Widescreen Fill", settings.widescreen) { settings.widescreen = it }
        addSwitch(androidTab, "Smooth Zoom", settings.modernCamera) { settings.modernCamera = it }
        addSwitch(androidTab, "60/120 FPS Frame Interpolation", settings.interpolation) { settings.interpolation = it }
        addSlider(androidTab, "Master Volume", 127, settings.masterVolume) { settings.masterVolume = it }
        addSlider(androidTab, "In-Game HUD Scale (%)", 150, settings.hudScale) { settings.hudScale = it.coerceAtLeast(50) }
        addSlider(androidTab, "Portrait Zoom (%)", 300, settings.portraitZoom) { settings.portraitZoom = it.coerceAtLeast(100) }
        addSlider(androidTab, "Landscape Zoom (%)", 300, settings.landscapeZoom) { settings.landscapeZoom = it.coerceAtLeast(100) }

        // Controls tab
        addSwitch(controlsTab, "Show Touch Controls", settings.showTouchControls) { settings.showTouchControls = it }
        addSwitch(controlsTab, "Portrait: Compact Scheme (Off = Classic)", settings.portraitScheme == ControlScheme.COMPACT) {
            settings.portraitScheme = if (it) ControlScheme.COMPACT else ControlScheme.CLASSIC
        }
        addSwitch(controlsTab, "Landscape: Compact Scheme (Off = Classic)", settings.landscapeScheme == ControlScheme.COMPACT) {
            settings.landscapeScheme = if (it) ControlScheme.COMPACT else ControlScheme.CLASSIC
        }
        addSwitch(controlsTab, "8-Way Walk Stick", settings.modern8WayWalk) { settings.modern8WayWalk = it }
        addSlider(controlsTab, "Touch Opacity (%)", 100, settings.touchOpacity) { settings.touchOpacity = it }
        addSlider(controlsTab, "Touch Controls Scale (%)", 130, settings.touchScale) { settings.touchScale = it.coerceAtLeast(40) }

        // Game Settings tab
        addSwitch(managerTab, "Dynamic Lighting", settings.fancyLighting) { settings.fancyLighting = it }
        addSwitch(managerTab, "Day / Night Cycle", settings.dayNightCycle) { settings.dayNightCycle = it }
        addSwitch(managerTab, "Dusk Lighting (Off = Noon)", settings.duskLighting) { settings.duskLighting = it }
        addSwitch(managerTab, "Exploding Scores", settings.explodingScores) { settings.explodingScores = it }
        addSwitch(managerTab, "Frame Rate Limiter", settings.maxFrameRate) { settings.maxFrameRate = it }
        addSwitch(managerTab, "Show Player Names", settings.showPlayerNames) { settings.showPlayerNames = it }
        addSwitch(managerTab, "3D Sound", settings.do3dSound) { settings.do3dSound = it }
        addSwitch(managerTab, "Play Intro Movie", settings.playIntroMovie) { settings.playIntroMovie = it }
        addSlider(managerTab, "Text Speed", 5, settings.textSpeed) { settings.textSpeed = it.coerceAtLeast(1) }
        addSlider(managerTab, "Gamma", 20, settings.gamma) { settings.gamma = it }
        addSlider(managerTab, "SFX Volume", 127, settings.sfxVolume) { settings.sfxVolume = it }
        addSlider(managerTab, "Music / CD Volume", 127, settings.musicVolume) { settings.musicVolume = it }

        btnAndroid.setOnClickListener {
            androidTab.visibility = View.VISIBLE
            controlsTab.visibility = View.GONE
            managerTab.visibility = View.GONE
        }
        btnControls.setOnClickListener {
            androidTab.visibility = View.GONE
            controlsTab.visibility = View.VISIBLE
            managerTab.visibility = View.GONE
        }
        btnManager.setOnClickListener {
            androidTab.visibility = View.GONE
            controlsTab.visibility = View.GONE
            managerTab.visibility = View.VISIBLE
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
