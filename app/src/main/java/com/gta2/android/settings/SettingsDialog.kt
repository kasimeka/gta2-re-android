package com.gta2.android.settings

import android.app.AlertDialog
import android.content.Context
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.TextView
import androidx.appcompat.widget.SwitchCompat
import com.gta2.android.BuildConfig
import com.gta2.android.R
import com.gta2.android.controls.ControlScheme

object SettingsDialog {
    fun show(
        context: Context,
        settings: GameSettings,
        openManagerTab: Boolean = false,
        onDismiss: () -> Unit = {},
        onApply: (GameSettings) -> Unit
    ) {
        var draft = settings
        val pad = (16 * context.resources.displayMetrics.density).toInt()
        val root = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, pad / 2, pad, pad)
        }

        val tabBar = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, 0, 0, pad / 2)
        }
        val btnAndroid = Button(context).apply { setText(R.string.tab_display) }
        val btnControls = Button(context).apply { setText(R.string.tab_controls) }
        val btnManager = Button(context).apply { setText(R.string.tab_game) }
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

        /** Portrait and Landscape sub-tabs under [parent]; returns their bodies. */
        fun addOrientationTabs(parent: LinearLayout): Pair<LinearLayout, LinearLayout> {
            val orientBar = LinearLayout(context).apply {
                orientation = LinearLayout.HORIZONTAL
                setPadding(0, pad / 2, 0, pad / 4)
            }
            val btnPortrait = Button(context).apply { setText(R.string.tab_portrait) }
            val btnLandscape = Button(context).apply { setText(R.string.tab_landscape) }
            orientBar.addView(btnPortrait, lp)
            orientBar.addView(btnLandscape, lp)
            val portrait = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
            val landscape = LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                visibility = View.GONE
            }
            val orientButtons = listOf(btnPortrait, btnLandscape)
            styleTabs(orientButtons, 0)
            btnPortrait.setOnClickListener {
                portrait.visibility = View.VISIBLE
                landscape.visibility = View.GONE
                styleTabs(orientButtons, 0)
            }
            btnLandscape.setOnClickListener {
                portrait.visibility = View.GONE
                landscape.visibility = View.VISIBLE
                styleTabs(orientButtons, 1)
            }
            parent.addView(orientBar)
            parent.addView(portrait)
            parent.addView(landscape)
            return portrait to landscape
        }

        // Display tab: graphics, and the zoom for each orientation
        addSwitch(androidTab, "Widescreen Fill", draft.widescreen) { draft = draft.copy(widescreen = it) }
        addSwitch(androidTab, "Smooth Zoom", draft.modernCamera) { draft = draft.copy(modernCamera = it) }
        if (BuildConfig.BIRDS_EYE_CAMERA) {
            addSwitch(androidTab, "Bird's-Eye Camera (No Zoom While Driving)", draft.birdsEyeCamera) {
                draft = draft.copy(birdsEyeCamera = it)
            }
        }
        addSwitch(androidTab, "60/120 FPS Frame Interpolation", draft.interpolation) { draft = draft.copy(interpolation = it) }
        if (BuildConfig.FANCY_LIGHTING) {
            addSwitch(androidTab, "Dynamic Lighting", draft.fancyLighting) { draft = draft.copy(fancyLighting = it) }
            addSwitch(androidTab, "Day / Night Cycle", draft.dayNightCycle) { draft = draft.copy(dayNightCycle = it) }
        }
        addSwitch(androidTab, "Dusk Lighting (Off = Noon)", draft.duskLighting) { draft = draft.copy(duskLighting = it) }
        addSlider(androidTab, "Gamma", 20, draft.gamma) { draft = draft.copy(gamma = it) }

        val (displayPortrait, displayLandscape) = addOrientationTabs(androidTab)
        addSlider(displayPortrait, "Camera Zoom (%)", 300, draft.portraitZoom) { draft = draft.copy(portraitZoom = it.coerceAtLeast(100)) }
        addSlider(displayLandscape, "Camera Zoom (%)", 300, draft.landscapeZoom) { draft = draft.copy(landscapeZoom = it.coerceAtLeast(100)) }

        // Controls tab: touch controls and the HUD
        addSwitch(controlsTab, "Show Touch Controls", draft.showTouchControls) { draft = draft.copy(showTouchControls = it) }
        addSwitch(controlsTab, "8-Way Walk Stick", draft.modern8WayWalk) { draft = draft.copy(modern8WayWalk = it) }
        val (controlsPortrait, controlsLandscape) = addOrientationTabs(controlsTab)
        addSwitch(controlsPortrait, "Compact Control Scheme (Off = Classic)", draft.portraitScheme == ControlScheme.COMPACT) {
            draft = draft.copy(portraitScheme = if (it) ControlScheme.COMPACT else ControlScheme.CLASSIC)
        }
        if (BuildConfig.DUAL_SCREEN) {
            addSwitch(controlsPortrait, "Dual-Screen HUD", draft.portraitDualScreen) {
                draft = draft.copy(portraitDualScreen = it)
            }
        }
        addSlider(controlsPortrait, "In-Game HUD Scale (%)", 300, draft.portraitHudScale) { draft = draft.copy(portraitHudScale = it.coerceAtLeast(50)) }
        if (BuildConfig.DUAL_SCREEN) {
            addSlider(controlsPortrait, "Viewport HUD Scale (%)", 150, draft.portraitViewportHudScale) { draft = draft.copy(portraitViewportHudScale = it.coerceAtLeast(50)) }
        }
        addSlider(controlsPortrait, "Touch Controls Opacity (%)", 100, draft.portraitTouchOpacity) { draft = draft.copy(portraitTouchOpacity = it) }
        addSlider(controlsPortrait, "Touch Controls Scale (%)", 130, draft.portraitTouchScale) { draft = draft.copy(portraitTouchScale = it.coerceAtLeast(40)) }

        addSwitch(controlsLandscape, "Compact Control Scheme (Off = Classic)", draft.landscapeScheme == ControlScheme.COMPACT) {
            draft = draft.copy(landscapeScheme = if (it) ControlScheme.COMPACT else ControlScheme.CLASSIC)
        }
        addSlider(controlsLandscape, "In-Game HUD Scale (%)", 300, draft.landscapeHudScale) { draft = draft.copy(landscapeHudScale = it.coerceAtLeast(50)) }
        addSlider(controlsLandscape, "Touch Controls Opacity (%)", 100, draft.landscapeTouchOpacity) { draft = draft.copy(landscapeTouchOpacity = it) }
        addSlider(controlsLandscape, "Touch Controls Scale (%)", 130, draft.landscapeTouchScale) { draft = draft.copy(landscapeTouchScale = it.coerceAtLeast(40)) }

        // Game tab (audio & gameplay)
        addSlider(managerTab, "Master Volume", 127, draft.masterVolume) { draft = draft.copy(masterVolume = it) }
        addSlider(managerTab, "SFX Volume", 127, draft.sfxVolume) { draft = draft.copy(sfxVolume = it) }
        addSlider(managerTab, "Music / CD Volume", 127, draft.musicVolume) { draft = draft.copy(musicVolume = it) }
        addSwitch(managerTab, "3D Sound", draft.do3dSound) { draft = draft.copy(do3dSound = it) }
        addSwitch(managerTab, "Exploding Scores", draft.explodingScores) { draft = draft.copy(explodingScores = it) }
        addSwitch(managerTab, "Frame Rate Limiter", draft.maxFrameRate) { draft = draft.copy(maxFrameRate = it) }
        addSwitch(managerTab, "Show Player Names", draft.showPlayerNames) { draft = draft.copy(showPlayerNames = it) }
        addSwitch(managerTab, "Play Intro Movie", draft.playIntroMovie) { draft = draft.copy(playIntroMovie = it) }
        addSlider(managerTab, "Text Speed", 5, draft.textSpeed) { draft = draft.copy(textSpeed = it.coerceAtLeast(1)) }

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
            .setPositiveButton("Apply") { _, _ -> onApply(draft) }
            .setNegativeButton("Close", null)
            .setOnDismissListener { onDismiss() }
            .show()
    }
}
