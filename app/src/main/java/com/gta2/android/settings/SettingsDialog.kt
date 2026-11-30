package com.gta2.android.settings

import android.app.AlertDialog
import android.content.Context
import android.text.SpannableStringBuilder
import android.text.Spanned
import android.text.style.RelativeSizeSpan
import android.util.TypedValue
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.RadioButton
import android.widget.RadioGroup
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.TextView
import androidx.annotation.StringRes
import androidx.appcompat.widget.SwitchCompat
import androidx.core.content.ContextCompat
import com.gta2.android.R
import com.gta2.android.birdseyecamera.CameraHeight
import com.gta2.android.common.Feature
import com.gta2.android.common.Orientation
import com.gta2.android.controls.ControlScheme
import com.gta2.android.power.PowerSavingMode

object SettingsDialog {
    enum class Tab(@field:StringRes val label: Int) {
        DISPLAY(R.string.tab_display),
        CONTROLS(R.string.tab_controls),
        GAME(R.string.tab_game),
    }

    @StringRes
    private fun labelOf(orientation: Orientation): Int =
        when (orientation) {
            Orientation.PORTRAIT -> R.string.tab_portrait
            Orientation.LANDSCAPE -> R.string.tab_landscape
        }

    private class TabPage(val button: Button, val body: LinearLayout)

    /**
     * Shows [settings] (already normalised) for editing, on [initialTab]; Apply hands the edited copy to [onApply]. The
     * Game tab's "Change game data" calls [onChangeGameData] with this dialog still open.
     */
    fun show(
        context: Context,
        settings: GameSettings,
        initialTab: Tab,
        onChangeGameData: () -> Unit,
        onDismiss: () -> Unit = {},
        onApply: (GameSettings) -> Unit,
    ) {
        var draft = settings
        val pad = (16 * context.resources.displayMetrics.density).toInt()
        val root =
            LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                setPadding(pad, pad / 2, pad, pad)
            }

        /**
         * Adds a bar to [parent] with a button per tab in [tabs], labelled by [label], and returns a body per tab for
         * the caller to place; tapping a button shows its body only, [initial]'s at first.
         */
        fun <T> addTabBar(
            parent: LinearLayout,
            tabs: List<T>,
            label: (T) -> Int,
            initial: T,
            topPad: Int,
            bottomPad: Int,
        ): Map<T, LinearLayout> {
            val bar =
                LinearLayout(context).apply {
                    orientation = LinearLayout.HORIZONTAL
                    setPadding(0, topPad, 0, bottomPad)
                }
            val pages = tabs.associateWith { tab ->
                TabPage(
                    Button(context).apply { setText(label(tab)) },
                    LinearLayout(context).apply { orientation = LinearLayout.VERTICAL },
                )
            }
            fun select(selected: T) = pages.forEach { (tab, page) ->
                page.body.visibility = if (tab == selected) View.VISIBLE else View.GONE
                page.button.alpha = if (tab == selected) 1.0f else 0.45f
            }
            pages.forEach { (tab, page) ->
                page.button.setOnClickListener { select(tab) }
                bar.addView(page.button, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
            }
            select(initial)
            parent.addView(bar)
            return pages.mapValues { it.value.body }
        }

        val tabs = addTabBar(root, Tab.entries, Tab::label, initialTab, topPad = 0, bottomPad = pad / 2)

        // A setting's title, in the theme's primary text colour (plain TextViews default to a dimmer one).
        val primaryText =
            TypedValue().let { value ->
                context.theme.resolveAttribute(android.R.attr.textColorPrimary, value, true)
                ContextCompat.getColorStateList(context, value.resourceId)
            }
        fun titleView(title: String) =
            TextView(context).apply {
                text = title
                primaryText?.let(::setTextColor)
            }

        // A setting's description, in the secondary text style under its title.
        fun summaryView(summary: String) =
            TextView(context).apply {
                text = summary
                textSize = 12f
                alpha = 0.7f
            }

        /** A title over a description, with the switch beside them; tapping anywhere on the row toggles it. */
        fun addSwitch(
            parent: LinearLayout,
            title: String,
            summary: String,
            initial: Boolean,
            onChange: (Boolean) -> Unit,
        ) {
            val sw =
                SwitchCompat(context).apply {
                    isChecked = initial
                    setOnCheckedChangeListener { _, checked -> onChange(checked) }
                }
            val texts =
                LinearLayout(context).apply {
                    orientation = LinearLayout.VERTICAL
                    addView(titleView(title))
                    addView(summaryView(summary))
                }
            val row =
                LinearLayout(context).apply {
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
        fun <T> addChoice(
            parent: LinearLayout,
            title: String,
            choices: List<Triple<T, String, String>>,
            initial: T,
            onChange: (T) -> Unit,
        ) {
            check(choices.any { it.first == initial }) { "$title: $initial is not among the choices" }
            parent.addView(titleView(title).apply { setPadding(0, pad / 2, 0, 0) })
            val group = RadioGroup(context)
            choices.forEach { (value, label, summary) ->
                val button =
                    RadioButton(context).apply {
                        id = View.generateViewId()
                        text =
                            SpannableStringBuilder(label)
                                .append('\n')
                                .append(
                                    summary,
                                    RelativeSizeSpan(0.85f),
                                    Spanned.SPAN_EXCLUSIVE_EXCLUSIVE,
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

        /** A title with its current value ([unit] after it), a description, then a slider over [range]. */
        fun addSlider(
            parent: LinearLayout,
            title: String,
            summary: String,
            unit: String,
            range: IntRange,
            initial: Int,
            onChange: (Int) -> Unit,
        ) {
            val label =
                titleView(context.getString(R.string.slider_value, title, initial, unit)).apply {
                    setPadding(0, pad / 2, 0, 0)
                }
            val bar =
                SeekBar(context).apply {
                    min = range.first
                    max = range.last
                    progress = initial
                    setOnSeekBarChangeListener(
                        object : SeekBar.OnSeekBarChangeListener {
                            override fun onProgressChanged(sb: SeekBar?, p: Int, fromUser: Boolean) {
                                label.text = context.getString(R.string.slider_value, title, p, unit)
                                onChange(p)
                            }

                            override fun onStartTrackingTouch(sb: SeekBar?) {}

                            override fun onStopTrackingTouch(sb: SeekBar?) {}
                        }
                    )
                }
            parent.addView(label)
            parent.addView(summaryView(summary))
            parent.addView(bar)
        }

        /** Portrait and Landscape sub-tabs under [parent]; returns their bodies, already placed. */
        fun addOrientationTabs(parent: LinearLayout): Map<Orientation, LinearLayout> =
            addTabBar(
                    parent,
                    Orientation.entries,
                    ::labelOf,
                    Orientation.PORTRAIT,
                    topPad = pad / 2,
                    bottomPad = pad / 4,
                )
                .onEach { (_, body) -> parent.addView(body) }

        val displayTab = tabs.getValue(Tab.DISPLAY)
        addChoice(
            displayTab,
            "Power saving",
            listOf(
                Triple(
                    PowerSavingMode.WITH_BATTERY_SAVER,
                    "With battery saver",
                    "Saves power while Android's battery saver is on",
                ),
                Triple(
                    PowerSavingMode.ALWAYS,
                    "Always",
                    "30 fps at 60 Hz, without frame interpolation or dynamic lighting",
                ),
                Triple(PowerSavingMode.OFF, "Off", "Every frame the screen can show, with all effects"),
            ),
            draft.powerSaving,
        ) {
            draft = draft.copy(powerSaving = it)
        }
        addSwitch(
            displayTab,
            "Widescreen",
            "In landscape, fill the screen's width instead of the original 4:3 frame",
            draft.widescreen,
        ) {
            draft = draft.copy(widescreen = it)
        }
        if (Feature.BIRDS_EYE_CAMERA in Feature.BUILT) {
            addSwitch(
                displayTab,
                "Bird's-eye camera",
                "Stay zoomed out instead of zooming in and out with driving speed",
                draft.cameraHeight == CameraHeight.BIRDS_EYE,
            ) {
                draft = draft.copy(cameraHeight = CameraHeight.of(birdsEye = it))
            }
        }
        addSwitch(
            displayTab,
            "Frame interpolation",
            "Draw a frame on every screen refresh, moving everything smoothly between game steps",
            draft.interpolation,
        ) {
            draft = draft.copy(interpolation = it)
        }
        if (Feature.FANCY_LIGHTING in Feature.BUILT) {
            addSwitch(
                displayTab,
                "Dynamic lighting",
                "Headlights, brake lights, gunfire, fires and explosions light up their surroundings",
                draft.fancyLighting,
            ) {
                draft = draft.copy(fancyLighting = it)
            }
        }
        val timeChoices =
            listOfNotNull(
                Triple(TimeOfDay.CYCLE, "Day and night", "The light changes through a 12-minute day").takeIf {
                    Feature.FANCY_LIGHTING in Feature.BUILT
                },
                Triple(TimeOfDay.DUSK, "Always dusk", "Dim light, with the street and building lights on"),
                Triple(TimeOfDay.NOON, "Always noon", "Full daylight"),
            )
        addChoice(displayTab, "Time of day", timeChoices, draft.timeOfDay) { draft = draft.copy(timeOfDay = it) }
        addSlider(
            displayTab,
            "Gamma",
            "Brightness of the mid-tones; 10 is the original",
            "",
            SettingLimits.GAMMA,
            draft.gamma,
        ) {
            draft = draft.copy(gamma = it)
        }

        val zoomSummary = "How far out the camera sees; 100% is the original"
        addOrientationTabs(displayTab).forEach { (o, body) ->
            addSlider(body, "Camera zoom", zoomSummary, "%", SettingLimits.ZOOM, draft.of(o).zoom) {
                draft = draft.with(o) { s -> s.copy(zoom = it) }
            }
        }

        val controlsTab = tabs.getValue(Tab.CONTROLS)
        addSwitch(controlsTab, "Touch controls", "Show the on-screen buttons and stick", draft.showTouchControls) {
            draft = draft.copy(showTouchControls = it)
        }
        addSwitch(
            controlsTab,
            "8-way walking",
            "On foot, the stick walks you the way you push it instead of turning you",
            draft.modern8WayWalk,
        ) {
            draft = draft.copy(modern8WayWalk = it)
        }
        addOrientationTabs(controlsTab).forEach { (o, body) ->
            val dualScreenRows =
                Feature.DUAL_SCREEN in Feature.BUILT &&
                    when (o) {
                        Orientation.PORTRAIT -> true
                        Orientation.LANDSCAPE -> false
                    }
            addSwitch(
                body,
                "Compact controls",
                "The less-used buttons go in a strip above the stick and the main buttons",
                draft.of(o).scheme == ControlScheme.COMPACT,
            ) {
                draft = draft.with(o) { s -> s.copy(scheme = if (it) ControlScheme.COMPACT else ControlScheme.CLASSIC) }
            }
            if (dualScreenRows) {
                addSwitch(
                    body,
                    "Dual-screen HUD",
                    "The game on top, with the HUD and controls in panels below it",
                    draft.portraitDualScreen,
                ) {
                    draft = draft.copy(portraitDualScreen = it)
                }
            }
            addSlider(
                body,
                "HUD scale",
                "Size of the money, lives, health and wanted level",
                "%",
                SettingLimits.HUD_SCALE,
                draft.of(o).hudScale,
            ) {
                draft = draft.with(o) { s -> s.copy(hudScale = it) }
            }
            if (dualScreenRows) {
                addSlider(
                    body,
                    "Game view HUD scale",
                    "Size of zone names, arrows and messages over the game",
                    "%",
                    SettingLimits.VIEWPORT_HUD_SCALE,
                    draft.portraitViewportHudScale,
                ) {
                    draft = draft.copy(portraitViewportHudScale = it)
                }
            }
            addSlider(
                body,
                "Touch controls opacity",
                "How solid the touch controls look; lower shows more of the game through them",
                "%",
                SettingLimits.TOUCH_OPACITY,
                draft.of(o).touchOpacity,
            ) {
                draft = draft.with(o) { s -> s.copy(touchOpacity = it) }
            }
            addSlider(
                body,
                "Touch controls size",
                "Size of the touch controls",
                "%",
                SettingLimits.TOUCH_SCALE,
                draft.of(o).touchScale,
            ) {
                draft = draft.with(o) { s -> s.copy(touchScale = it) }
            }
        }

        val gameTab = tabs.getValue(Tab.GAME)
        addSlider(gameTab, "Master volume", "Everything the game plays", "", SettingLimits.VOLUME, draft.masterVolume) {
            draft = draft.copy(masterVolume = it)
        }
        addSlider(
            gameTab,
            "Sound effects volume",
            "Engines, gunfire, voices and the city",
            "",
            SettingLimits.VOLUME,
            draft.sfxVolume,
        ) {
            draft = draft.copy(sfxVolume = it)
        }
        addSlider(gameTab, "Music volume", "The car radio", "", SettingLimits.VOLUME, draft.musicVolume) {
            draft = draft.copy(musicVolume = it)
        }
        if (Feature.SOUND_3D in Feature.BUILT) {
            addSwitch(
                gameTab,
                "3D sound",
                "Sounds placed around you, in surround on headphones with spatial audio",
                draft.do3dSound,
            ) {
                draft = draft.copy(do3dSound = it)
            }
        }
        addSwitch(
            gameTab,
            "Exploding scores",
            "Points burst out of the entity you score them on",
            draft.explodingScores,
        ) {
            draft = draft.copy(explodingScores = it)
        }
        addSwitch(
            gameTab,
            "Frame rate limiter",
            "Keeps the game at its original speed when frame interpolation is off",
            draft.maxFrameRate,
        ) {
            draft = draft.copy(maxFrameRate = it)
        }
        addSwitch(
            gameTab,
            "Player names",
            "Show names over other players in multiplayer games",
            draft.showPlayerNames,
        ) {
            draft = draft.copy(showPlayerNames = it)
        }
        addSlider(
            gameTab,
            "Message duration",
            "How long messages stay on screen",
            "",
            SettingLimits.TEXT_SPEED,
            draft.textSpeed,
        ) {
            draft = draft.copy(textSpeed = it)
        }
        gameTab.addView(
            LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                setPadding(0, pad, 0, 0)
                addView(titleView("Game data"))
                addView(
                    summaryView("Select another GTA2 folder or download the game again; saves and settings are kept")
                )
                addView(
                    Button(context).apply {
                        setText(R.string.swap_title)
                        setOnClickListener { onChangeGameData() }
                    }
                )
            }
        )

        val content =
            LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                tabs.values.forEach(::addView)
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
