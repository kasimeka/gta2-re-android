package com.gta2.android.settings

import android.app.AlertDialog
import android.content.Context
import android.text.SpannableStringBuilder
import android.util.TypedValue
import android.text.Spanned
import android.text.style.RelativeSizeSpan
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.RadioButton
import android.widget.RadioGroup
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.TextView
import androidx.appcompat.widget.SwitchCompat
import androidx.core.content.ContextCompat
import com.gta2.android.BuildConfig
import com.gta2.android.R
import com.gta2.android.controls.ControlScheme
import com.gta2.android.power.PowerSavingMode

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

        // A setting's title, in the theme's primary text colour (plain TextViews default to a dimmer one).
        val primaryText = TypedValue().let { value ->
            context.theme.resolveAttribute(android.R.attr.textColorPrimary, value, true)
            ContextCompat.getColorStateList(context, value.resourceId)
        }
        fun titleView(title: String) = TextView(context).apply {
            text = title
            primaryText?.let(::setTextColor)
        }

        // A setting's description, in the secondary text style under its title.
        fun summaryView(summary: String) = TextView(context).apply {
            text = summary
            textSize = 12f
            alpha = 0.7f
        }

        /** A title over a description, with the switch beside them; tapping anywhere on the row toggles it. */
        fun addSwitch(parent: LinearLayout, title: String, summary: String, initial: Boolean, onChange: (Boolean) -> Unit) {
            val sw = SwitchCompat(context).apply {
                isChecked = initial
                setOnCheckedChangeListener { _, checked -> onChange(checked) }
            }
            val texts = LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                addView(titleView(title))
                addView(summaryView(summary))
            }
            val row = LinearLayout(context).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = android.view.Gravity.CENTER_VERTICAL
                setPadding(0, pad / 2, 0, pad / 2)
                addView(texts, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
                addView(sw)
                setOnClickListener { sw.toggle() }
            }
            parent.addView(row)
        }

        /** A title, then one radio button per choice, each with its own description under its label. */
        fun <T> addChoice(parent: LinearLayout, title: String, choices: List<Triple<T, String, String>>, initial: T, onChange: (T) -> Unit) {
            parent.addView(titleView(title).apply { setPadding(0, pad / 2, 0, 0) })
            val group = RadioGroup(context)
            choices.forEach { (value, label, summary) ->
                val button = RadioButton(context).apply {
                    id = View.generateViewId()
                    text = SpannableStringBuilder(label).append('\n').append(
                        summary,
                        RelativeSizeSpan(0.85f),
                        Spanned.SPAN_EXCLUSIVE_EXCLUSIVE
                    )
                    setPadding(pad / 4, pad / 4, 0, pad / 4)
                    setOnCheckedChangeListener { _, checked -> if (checked) onChange(value) }
                }
                group.addView(button)
                if (value == initial) {
                    group.check(button.id)
                }
            }
            parent.addView(group)
        }

        /** A title with its current value ([unit] after it), a description, then the slider. */
        fun addSlider(
            parent: LinearLayout,
            title: String,
            summary: String,
            unit: String,
            max: Int,
            initial: Int,
            onChange: (Int) -> Unit
        ) {
            val label = titleView(context.getString(R.string.slider_value, title, initial, unit)).apply {
                setPadding(0, pad / 2, 0, 0)
            }
            val bar = SeekBar(context).apply {
                this.max = max
                progress = initial
                setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                    override fun onProgressChanged(sb: SeekBar?, p: Int, fromUser: Boolean) {
                        label.text = context.getString(R.string.slider_value, title, p, unit)
                        onChange(p)
                    }
                    override fun onStartTrackingTouch(sb: SeekBar?) {}
                    override fun onStopTrackingTouch(sb: SeekBar?) {}
                })
            }
            parent.addView(label)
            parent.addView(summaryView(summary))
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
        addChoice(
            androidTab,
            "Power saving",
            listOf(
                Triple(PowerSavingMode.WITH_BATTERY_SAVER, "With battery saver", "Saves power while Android's battery saver is on"),
                Triple(PowerSavingMode.ALWAYS, "Always", "30 fps at 60 Hz, without frame interpolation or dynamic lighting"),
                Triple(PowerSavingMode.OFF, "Off", "Every frame the screen can show, with all effects")
            ),
            draft.powerSaving
        ) { draft = draft.copy(powerSaving = it) }
        addSwitch(androidTab, "Widescreen", "In landscape, fill the screen's width instead of the original 4:3 frame", draft.widescreen) {
            draft = draft.copy(widescreen = it)
        }
        if (BuildConfig.BIRDS_EYE_CAMERA) {
            addSwitch(androidTab, "Bird's-eye camera", "Stay zoomed out instead of zooming in and out with driving speed", draft.birdsEyeCamera) {
                draft = draft.copy(birdsEyeCamera = it)
            }
        }
        addSwitch(androidTab, "Frame interpolation", "Draw a frame on every screen refresh, moving everything smoothly between game steps", draft.interpolation) {
            draft = draft.copy(interpolation = it)
        }
        if (BuildConfig.FANCY_LIGHTING) {
            addSwitch(androidTab, "Dynamic lighting", "Headlights, brake lights, gunfire, fires and explosions light up their surroundings", draft.fancyLighting) {
                draft = draft.copy(fancyLighting = it)
            }
        }
        val timeChoices = listOfNotNull(
            Triple(TimeOfDay.CYCLE, "Day and night", "The light changes through a 12-minute day").takeIf { BuildConfig.FANCY_LIGHTING },
            Triple(TimeOfDay.DUSK, "Always dusk", "Dim light, with the street and building lights on"),
            Triple(TimeOfDay.NOON, "Always noon", "Full daylight")
        )
        val initialTime = draft.timeOfDay.takeIf { t -> timeChoices.any { it.first == t } } ?: TimeOfDay.DUSK
        addChoice(androidTab, "Time of day", timeChoices, initialTime) { draft = draft.copy(timeOfDay = it) }
        addSlider(androidTab, "Gamma", "Brightness of the mid-tones; 10 is the original", "", 20, draft.gamma) { draft = draft.copy(gamma = it) }

        val (displayPortrait, displayLandscape) = addOrientationTabs(androidTab)
        val zoomSummary = "How far out the camera sees; 100% is the original"
        addSlider(displayPortrait, "Camera zoom", zoomSummary, "%", 300, draft.portraitZoom) { draft = draft.copy(portraitZoom = it.coerceAtLeast(100)) }
        addSlider(displayLandscape, "Camera zoom", zoomSummary, "%", 300, draft.landscapeZoom) { draft = draft.copy(landscapeZoom = it.coerceAtLeast(100)) }

        // Controls tab: touch controls and the HUD
        addSwitch(controlsTab, "Touch controls", "Show the on-screen buttons and stick", draft.showTouchControls) {
            draft = draft.copy(showTouchControls = it)
        }
        addSwitch(controlsTab, "8-way walking", "On foot, the stick walks you the way you push it instead of turning you", draft.modern8WayWalk) {
            draft = draft.copy(modern8WayWalk = it)
        }
        val (controlsPortrait, controlsLandscape) = addOrientationTabs(controlsTab)
        val compactSummary = "The less-used buttons go in a strip above the stick and the main buttons"
        val hudScaleSummary = "Size of the money, lives, health and wanted level"
        val touchOpacitySummary = "How solid the touch controls look; lower shows more of the game through them"
        val touchScaleSummary = "Size of the touch controls"
        addSwitch(controlsPortrait, "Compact controls", compactSummary, draft.portraitScheme == ControlScheme.COMPACT) {
            draft = draft.copy(portraitScheme = if (it) ControlScheme.COMPACT else ControlScheme.CLASSIC)
        }
        if (BuildConfig.DUAL_SCREEN) {
            addSwitch(controlsPortrait, "Dual-screen HUD", "The game on top, with the HUD and controls in panels below it", draft.portraitDualScreen) {
                draft = draft.copy(portraitDualScreen = it)
            }
        }
        addSlider(controlsPortrait, "HUD scale", hudScaleSummary, "%", 300, draft.portraitHudScale) {
            draft = draft.copy(portraitHudScale = it.coerceAtLeast(50))
        }
        if (BuildConfig.DUAL_SCREEN) {
            addSlider(controlsPortrait, "Game view HUD scale", "Size of zone names, arrows and messages over the game", "%", 150, draft.portraitViewportHudScale) {
                draft = draft.copy(portraitViewportHudScale = it.coerceAtLeast(50))
            }
        }
        addSlider(controlsPortrait, "Touch controls opacity", touchOpacitySummary, "%", 100, draft.portraitTouchOpacity) {
            draft = draft.copy(portraitTouchOpacity = it)
        }
        addSlider(controlsPortrait, "Touch controls size", touchScaleSummary, "%", 130, draft.portraitTouchScale) {
            draft = draft.copy(portraitTouchScale = it.coerceAtLeast(40))
        }

        addSwitch(controlsLandscape, "Compact controls", compactSummary, draft.landscapeScheme == ControlScheme.COMPACT) {
            draft = draft.copy(landscapeScheme = if (it) ControlScheme.COMPACT else ControlScheme.CLASSIC)
        }
        addSlider(controlsLandscape, "HUD scale", hudScaleSummary, "%", 300, draft.landscapeHudScale) {
            draft = draft.copy(landscapeHudScale = it.coerceAtLeast(50))
        }
        addSlider(controlsLandscape, "Touch controls opacity", touchOpacitySummary, "%", 100, draft.landscapeTouchOpacity) {
            draft = draft.copy(landscapeTouchOpacity = it)
        }
        addSlider(controlsLandscape, "Touch controls size", touchScaleSummary, "%", 130, draft.landscapeTouchScale) {
            draft = draft.copy(landscapeTouchScale = it.coerceAtLeast(40))
        }

        // Game tab (audio & gameplay)
        addSlider(managerTab, "Master volume", "Everything the game plays", "", 127, draft.masterVolume) { draft = draft.copy(masterVolume = it) }
        addSlider(managerTab, "Sound effects volume", "Engines, gunfire, voices and the city", "", 127, draft.sfxVolume) { draft = draft.copy(sfxVolume = it) }
        addSlider(managerTab, "Music volume", "The car radio", "", 127, draft.musicVolume) { draft = draft.copy(musicVolume = it) }
        if (BuildConfig.SOUND_3D) {
            addSwitch(managerTab, "3D sound", "Sounds placed around you, in surround on headphones with spatial audio", draft.do3dSound) {
                draft = draft.copy(do3dSound = it)
            }
        }
        addSwitch(managerTab, "Exploding scores", "Points burst out of the entity you score them on", draft.explodingScores) {
            draft = draft.copy(explodingScores = it)
        }
        addSwitch(managerTab, "Frame rate limiter", "Keeps the game at its original speed when frame interpolation is off", draft.maxFrameRate) {
            draft = draft.copy(maxFrameRate = it)
        }
        addSwitch(managerTab, "Player names", "Show names over other players in multiplayer games", draft.showPlayerNames) {
            draft = draft.copy(showPlayerNames = it)
        }
        addSwitch(managerTab, "Intro movie", "Play the intro movie when the game starts", draft.playIntroMovie) {
            draft = draft.copy(playIntroMovie = it)
        }
        addSlider(managerTab, "Message duration", "How long messages stay on screen", "", 5, draft.textSpeed) {
            draft = draft.copy(textSpeed = it.coerceAtLeast(1))
        }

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
