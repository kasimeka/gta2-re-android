package com.gta2.android

import android.app.AlertDialog
import android.content.Context
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.Switch
import android.widget.TextView

data class GameSettings(
    var widescreen: Boolean = true,
    var modernCamera: Boolean = true,
    var interpolation: Boolean = true,
    var hudEdges: Boolean = true,
    var showTouchControls: Boolean = true,
    var modern8WayWalk: Boolean = true,
    var cameraBias: Float = 0.0f,
    var masterVolume: Int = 100,
    var touchOpacity: Int = 65,
    var touchScale: Int = 72,
    var hudScale: Int = 100,
    // GTA2 Manager settings
    var duskLighting: Boolean = true,
    var explodingScores: Boolean = true,
    var maxFrameRate: Boolean = true,
    var showPlayerNames: Boolean = true,
    var do3dSound: Boolean = false,
    var playIntroMovie: Boolean = false,
    var textSpeed: Int = 3,
    var gamma: Int = 10,
    var sfxVolume: Int = 127,
    var musicVolume: Int = 100
)

object SettingsDialog {
    fun show(
        context: Context,
        settings: GameSettings,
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
        val btnAndroid = Button(context).apply { text = "Android" }
        val btnManager = Button(context).apply { text = "GTA2 Manager" }
        val lp = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        tabBar.addView(btnAndroid, lp)
        tabBar.addView(btnManager, lp)
        root.addView(tabBar)

        val androidTab = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
        val managerTab = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            visibility = View.GONE
        }

        fun addSwitch(parent: LinearLayout, title: String, initial: Boolean, onChange: (Boolean) -> Unit) {
            val sw = Switch(context).apply {
                text = title
                isChecked = initial
                setPadding(0, pad / 2, 0, pad / 2)
                setOnCheckedChangeListener { _, checked -> onChange(checked) }
            }
            parent.addView(sw)
        }

        fun addSlider(parent: LinearLayout, title: String, max: Int, initial: Int, onChange: (Int) -> Unit) {
            val label = TextView(context).apply {
                text = "$title: $initial"
                setPadding(0, pad / 2, 0, 4)
            }
            val bar = SeekBar(context).apply {
                this.max = max
                progress = initial
                setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                    override fun onProgressChanged(sb: SeekBar?, p: Int, fromUser: Boolean) {
                        label.text = "$title: $p"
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
        addSwitch(androidTab, "Modern Camera (Smooth Zoom)", settings.modernCamera) { settings.modernCamera = it }
        addSwitch(androidTab, "60/120 FPS Frame Interpolation", settings.interpolation) { settings.interpolation = it }
        addSwitch(androidTab, "Anchor HUD to Screen Edges", settings.hudEdges) { settings.hudEdges = it }
        addSwitch(androidTab, "Show Touch Controls", settings.showTouchControls) { settings.showTouchControls = it }
        addSwitch(androidTab, "Modern 8-Way Walk Stick", settings.modern8WayWalk) { settings.modern8WayWalk = it }
        addSlider(androidTab, "Master Volume", 127, settings.masterVolume) { settings.masterVolume = it }
        addSlider(androidTab, "Touch Opacity (%)", 100, settings.touchOpacity) { settings.touchOpacity = it }
        addSlider(androidTab, "Touch Controls Scale (%)", 130, settings.touchScale) { settings.touchScale = it.coerceAtLeast(40) }
        addSlider(androidTab, "In-Game HUD Scale (%)", 150, settings.hudScale) { settings.hudScale = it.coerceAtLeast(50) }

        // GTA2 Manager tab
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
            managerTab.visibility = View.GONE
        }
        btnManager.setOnClickListener {
            androidTab.visibility = View.GONE
            managerTab.visibility = View.VISIBLE
        }

        val content = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            addView(androidTab)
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
