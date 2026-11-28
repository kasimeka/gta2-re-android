package com.gta2.android

import android.app.AlertDialog
import android.content.Context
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
    var hudScale: Int = 100
)

object SettingsDialog {
    fun show(context: Context, settings: GameSettings, onApply: (GameSettings) -> Unit) {
        val pad = (16 * context.resources.displayMetrics.density).toInt()
        val container = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, pad, pad, pad)
        }

        fun addSwitch(title: String, initial: Boolean, onChange: (Boolean) -> Unit) {
            val sw = Switch(context).apply {
                text = title
                isChecked = initial
                setPadding(0, pad / 2, 0, pad / 2)
                setOnCheckedChangeListener { _, checked -> onChange(checked) }
            }
            container.addView(sw)
        }

        fun addSlider(title: String, max: Int, initial: Int, onChange: (Int) -> Unit) {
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
            container.addView(label)
            container.addView(bar)
        }

        addSwitch("Widescreen Fill", settings.widescreen) { settings.widescreen = it }
        addSwitch("Modern Camera (Smooth Zoom)", settings.modernCamera) { settings.modernCamera = it }
        addSwitch("60/120 FPS Frame Interpolation", settings.interpolation) { settings.interpolation = it }
        addSwitch("Anchor HUD to Screen Edges", settings.hudEdges) { settings.hudEdges = it }
        addSwitch("Show Touch Controls", settings.showTouchControls) { settings.showTouchControls = it }
        addSwitch("Modern 8-Way Walk Stick", settings.modern8WayWalk) { settings.modern8WayWalk = it }
        addSlider("Master Volume", 127, settings.masterVolume) { settings.masterVolume = it }
        addSlider("Touch Opacity (%)", 100, settings.touchOpacity) { settings.touchOpacity = it }
        addSlider("Touch Controls Scale (%)", 130, settings.touchScale) { settings.touchScale = it.coerceAtLeast(40) }
        addSlider("In-Game HUD Scale (%)", 150, settings.hudScale) { settings.hudScale = it.coerceAtLeast(50) }

        val scroll = ScrollView(context).apply { addView(container) }
        AlertDialog.Builder(context)
            .setTitle("GTA2 Native Settings")
            .setView(scroll)
            .setPositiveButton("Apply") { _, _ -> onApply(settings) }
            .setNegativeButton("Close", null)
            .show()
    }
}
