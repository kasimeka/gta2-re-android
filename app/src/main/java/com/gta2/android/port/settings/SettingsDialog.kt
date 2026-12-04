package com.gta2.android.port.settings

import android.annotation.SuppressLint
import android.app.AlertDialog
import android.content.Context
import android.text.SpannableStringBuilder
import android.text.Spanned
import android.text.style.RelativeSizeSpan
import android.util.TypedValue
import android.view.Gravity
import android.view.MotionEvent
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.RadioButton
import android.widget.RadioGroup
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.TextView
import androidx.annotation.DrawableRes
import androidx.annotation.StringRes
import androidx.appcompat.widget.SwitchCompat
import androidx.core.content.ContextCompat
import com.google.android.material.button.MaterialButton
import com.gta2.android.R
import com.gta2.android.common.Feature
import com.gta2.android.common.Orientation
import com.gta2.android.mods.birdseyecamera.CameraHeight
import com.gta2.android.mods.churcharrow.ChurchArrowMode
import com.gta2.android.mods.radar.HudArrows
import com.gta2.android.mods.radar.RadarMode
import com.gta2.android.port.controls.ControlScheme
import com.gta2.android.port.power.PowerSavingMode

object SettingsDialog {
    enum class Tab(@field:StringRes val label: Int) {
        DISPLAY(R.string.tab_display),
        CONTROLS(R.string.tab_controls),
        GAME(R.string.tab_game),
        MODS(R.string.tab_mods),
    }

    /** What the dialog's buttons do: Apply hands over the edited copy. */
    class Actions(
        val onApply: (GameSettings) -> Unit,
        val onChangeGameData: () -> Unit,
        val onDismiss: () -> Unit = {},
    )

    /**
     * Shows [settings] (already normalised) for editing, on [initialTab]. The Game tab's "Change game data" runs with
     * this dialog still open.
     */
    fun show(context: Context, settings: GameSettings, initialTab: Tab, actions: Actions) {
        val form = SettingsForm(context, settings)
        val tabs = form.addTabBar(form.root, Tab.entries, Tab::label, initialTab, TabBarPads(0, form.pad / 2))
        form.fillDisplay(tabs.getValue(Tab.DISPLAY))
        form.fillControls(tabs.getValue(Tab.CONTROLS))
        form.fillGame(tabs.getValue(Tab.GAME), actions.onChangeGameData)
        form.fillMods(tabs.getValue(Tab.MODS))
        val content =
            LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                tabs.values.forEach(::addView)
            }
        form.root.addView(ScrollView(context).apply { addView(content) })

        AlertDialog.Builder(context)
            .setTitle("GTA2 Settings")
            .setView(form.root)
            .setPositiveButton("Apply") { _, _ -> actions.onApply(form.draft) }
            .setNegativeButton("Close", null)
            .setOnDismissListener { actions.onDismiss() }
            .show()
    }
}

@StringRes
private fun labelOf(orientation: Orientation): Int =
    when (orientation) {
        Orientation.PORTRAIT -> R.string.tab_portrait
        Orientation.LANDSCAPE -> R.string.tab_landscape
    }

private class TabPage(val button: Button, val body: LinearLayout)

/** The padding above and below a tab bar, in pixels. */
private class TabBarPads(val top: Int, val bottom: Int)

/** A slider's title, its description, the unit shown after its value, and its range. */
private class Slider(val title: String, val summary: String, val unit: String, val range: IntRange)

/** The dialog's rows, and the settings as edited so far. */
private class SettingsForm(private val context: Context, settings: GameSettings) {
    var draft = settings
    val pad = (PAD_DP * context.resources.displayMetrics.density).toInt()
    private val quarterPad = pad / 4
    val root =
        LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, pad / 2, pad, pad)
        }

    // A setting's title, in the theme's primary text colour (plain TextViews default to a dimmer one).
    private val primaryText =
        TypedValue().let { value ->
            context.theme.resolveAttribute(android.R.attr.textColorPrimary, value, true)
            ContextCompat.getColorStateList(context, value.resourceId)
        }

    /**
     * Adds a bar to [parent] with a button per tab in [tabs], labelled by [label], and returns a body per tab for the
     * caller to place; tapping a button shows its body only, [initial]'s at first.
     */
    fun <T> addTabBar(
        parent: LinearLayout,
        tabs: List<T>,
        label: (T) -> Int,
        initial: T,
        pads: TabBarPads,
    ): Map<T, LinearLayout> {
        val bar =
            LinearLayout(context).apply {
                orientation = LinearLayout.HORIZONTAL
                setPadding(0, pads.top, 0, pads.bottom)
            }
        val pages = tabs.associateWith { tab ->
            TabPage(
                Button(context).apply {
                    setText(label(tab))
                    maxLines = 1
                    setPadding(0, paddingTop, 0, paddingBottom)
                    // Narrow screens fit four tabs by shrinking the label rather than wrapping it.
                    val minPx =
                        TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, TAB_MIN_SP, resources.displayMetrics)
                    setAutoSizeTextTypeUniformWithConfiguration(
                        minPx.toInt(),
                        textSize.toInt().coerceAtLeast(minPx.toInt()),
                        1,
                        TypedValue.COMPLEX_UNIT_PX,
                    )
                },
                LinearLayout(context).apply { orientation = LinearLayout.VERTICAL },
            )
        }
        fun select(selected: T) = pages.forEach { (tab, page) ->
            page.body.visibility = if (tab == selected) View.VISIBLE else View.GONE
            page.button.alpha = if (tab == selected) 1.0f else UNSELECTED_TAB_ALPHA
        }
        pages.forEach { (tab, page) ->
            page.button.setOnClickListener { select(tab) }
            bar.addView(page.button, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        }
        select(initial)
        parent.addView(bar)
        return pages.mapValues { it.value.body }
    }

    private fun titleView(title: String) =
        TextView(context).apply {
            text = title
            primaryText?.let(::setTextColor)
        }

    // A setting's description, in the secondary text style under its title.
    private fun summaryView(summary: String) =
        TextView(context).apply {
            text = summary
            textSize = SUMMARY_SP
            alpha = SUMMARY_ALPHA
        }

    /** A title over a description, with the switch beside them; tapping anywhere on the row toggles it. */
    private fun addSwitch(
        parent: LinearLayout,
        title: String,
        summary: String,
        initial: Boolean,
        onChange: (Boolean) -> Unit,
    ): View {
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
        return row
    }

    // A row that does nothing while another setting overrides it: greyed out and taking no taps.
    private fun setUsable(row: View, usable: Boolean) {
        row.alpha = if (usable) 1f else UNUSABLE_ALPHA
        setEnabledWithin(row, usable)
    }

    private fun setEnabledWithin(view: View, enabled: Boolean) {
        view.isEnabled = enabled
        if (view is LinearLayout) {
            for (i in 0 until view.childCount) setEnabledWithin(view.getChildAt(i), enabled)
        }
    }

    /** A title, then one radio button per choice, each with its own description under its label. */
    private fun <T> addChoice(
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
                            .append(summary, RelativeSizeSpan(CHOICE_SUMMARY_SIZE), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE)
                    setPadding(quarterPad, quarterPad, 0, quarterPad)
                    setOnCheckedChangeListener { _, checked -> if (checked) onChange(value) }
                }
            group.addView(button)
            if (value == initial) {
                group.check(button.id)
            }
        }
        parent.addView(group)
    }

    /** [slider]'s title with its current value, its description, then the slider itself. */
    // − and + icon buttons at the slider's ends (Material 3 slider guidelines) step one unit per tap and keep stepping
    // while held: a drag lands on an exact value only by luck.
    private fun addSlider(parent: LinearLayout, slider: Slider, initial: Int, onChange: (Int) -> Unit) {
        fun labelText(value: Int) = context.getString(R.string.slider_value, slider.title, value, slider.unit)
        val label = titleView(labelText(initial)).apply { setPadding(0, pad / 2, 0, 0) }
        val bar =
            SeekBar(context).apply {
                min = slider.range.first
                max = slider.range.last
                progress = initial
                setOnSeekBarChangeListener(
                    object : SeekBar.OnSeekBarChangeListener {
                        override fun onProgressChanged(sb: SeekBar?, p: Int, fromUser: Boolean) {
                            label.text = labelText(p)
                            onChange(p)
                        }

                        override fun onStartTrackingTouch(sb: SeekBar?) {
                            // Only the value matters, not when dragging starts.
                        }

                        override fun onStopTrackingTouch(sb: SeekBar?) {
                            // Every value was already taken in onProgressChanged.
                        }
                    }
                )
            }
        val row =
            LinearLayout(context).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                addView(stepButton(bar, -1, R.drawable.ic_remove, R.string.slider_decrease, slider.title))
                addView(bar, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
                addView(stepButton(bar, 1, R.drawable.ic_add, R.string.slider_increase, slider.title))
            }
        parent.addView(label)
        parent.addView(summaryView(slider.summary))
        parent.addView(row)
    }

    // The touch listener only ends a hold's repeating; taps and accessibility actions go through the click listener.
    @SuppressLint("ClickableViewAccessibility")
    private fun stepButton(
        bar: SeekBar,
        step: Int,
        @DrawableRes icon: Int,
        @StringRes description: Int,
        title: String,
    ): MaterialButton {
        // SeekBar clamps the progress to its range.
        fun stepOnce() {
            bar.progress += step
        }
        return MaterialButton(context, null, com.google.android.material.R.attr.materialIconButtonStyle).apply {
            setIconResource(icon)
            contentDescription = context.getString(description, title)
            val repeat =
                object : Runnable {
                    override fun run() {
                        stepOnce()
                        postDelayed(this, STEP_REPEAT_MS)
                    }
                }
            setOnClickListener { stepOnce() }
            setOnLongClickListener {
                post(repeat)
                true
            }
            setOnTouchListener { view, event ->
                if (event.actionMasked == MotionEvent.ACTION_UP || event.actionMasked == MotionEvent.ACTION_CANCEL) {
                    view.removeCallbacks(repeat)
                }
                false
            }
        }
    }

    /** Portrait and Landscape sub-tabs under [parent]; returns their bodies, already placed. */
    private fun addOrientationTabs(parent: LinearLayout): Map<Orientation, LinearLayout> =
        addTabBar(parent, Orientation.entries, ::labelOf, Orientation.PORTRAIT, TabBarPads(pad / 2, quarterPad))
            .onEach { (_, body) ->
                parent.addView(body)
            }

    fun fillDisplay(tab: LinearLayout) {
        addChoice(
            tab,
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
            tab,
            "Widescreen",
            "In landscape, fill the screen's width instead of the original 4:3 frame",
            draft.widescreen,
        ) {
            draft = draft.copy(widescreen = it)
        }
        addSwitch(
            tab,
            "Frame interpolation",
            "Draw a frame on every screen refresh, moving everything smoothly between game steps",
            draft.interpolation,
        ) {
            draft = draft.copy(interpolation = it)
        }
        addView(tab)
    }

    fun fillMods(tab: LinearLayout) {
        if (Feature.FANCY_LIGHTING in Feature.BUILT) {
            addSwitch(
                tab,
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
        addChoice(tab, "Time of day", timeChoices, draft.timeOfDay) { draft = draft.copy(timeOfDay = it) }
        if (Feature.RADAR in Feature.BUILT) addRadarRows(tab)
        if (Feature.CHURCH_ARROW in Feature.BUILT) addChurchArrowRow(tab)
        addCameraRows(tab)
    }

    // The church arrow's row, greyed out while the game's arrows are disabled.
    private var churchArrowRow: View? = null

    private fun addRadarRows(tab: LinearLayout) {
        addSwitch(
            tab,
            "Radar",
            "A map of the area around you, with the arrows' targets on it",
            draft.radar == RadarMode.SHOWN,
        ) {
            draft = draft.copy(radar = RadarMode.of(shown = it))
        }
        addSlider(
            tab,
            Slider("Radar size", "How big the radar is; 100% is its usual size", "%", SettingLimits.RADAR_SIZE),
            draft.radarSize,
        ) {
            draft = draft.copy(radarSize = it)
        }
        addSwitch(
            tab,
            "Disable arrows",
            "Hide the game's arrows pointing at targets; the radar still shows them",
            draft.hudArrows == HudArrows.HIDDEN,
        ) {
            draft = draft.copy(hudArrows = HudArrows.of(shown = !it))
            churchArrowRow?.let { row -> setUsable(row, !it) }
        }
    }

    private fun addChurchArrowRow(tab: LinearLayout) {
        val row =
            addSwitch(
                tab,
                "Church arrow",
                "An extra arrow pointing at the district's church, where you save the game",
                draft.churchArrow == ChurchArrowMode.SHOWN,
            ) {
                draft = draft.copy(churchArrow = ChurchArrowMode.of(shown = it))
            }
        setUsable(row, draft.hudArrows == HudArrows.SHOWN)
        churchArrowRow = row
    }

    private fun addCameraRows(tab: LinearLayout) {
        if (Feature.BIRDS_EYE_CAMERA in Feature.BUILT) {
            addSwitch(
                tab,
                "Bird's-eye camera",
                "Stay zoomed out instead of zooming in and out with driving speed",
                draft.cameraHeight == CameraHeight.BIRDS_EYE,
            ) {
                draft = draft.copy(cameraHeight = CameraHeight.of(birdsEye = it))
            }
        }
        if (Feature.SPAWN_DISTANCE in Feature.BUILT) {
            addSlider(
                tab,
                Slider(
                    "Spawn distance",
                    "Where cars and people appear and disappear: 100% is just off screen, as in the original; below that, on screen",
                    "%",
                    SettingLimits.SPAWN_DISTANCE,
                ),
                draft.spawnDistance,
            ) {
                draft = draft.copy(spawnDistance = it)
            }
        }
    }

    private fun addView(tab: LinearLayout) {
        addSlider(
            tab,
            Slider("Gamma", "Brightness of the mid-tones; 10 is the original", "", SettingLimits.GAMMA),
            draft.gamma,
        ) {
            draft = draft.copy(gamma = it)
        }

        val zoomSummary = "How far out the camera sees; 100% is the original"
        addOrientationTabs(tab).forEach { (o, body) ->
            addSlider(body, Slider("Camera zoom", zoomSummary, "%", SettingLimits.ZOOM), draft.of(o).zoom) {
                draft = draft.with(o) { s -> s.copy(zoom = it) }
            }
        }
    }

    fun fillControls(tab: LinearLayout) {
        addSwitch(tab, "Touch controls", "Show the on-screen buttons and stick", draft.showTouchControls) {
            draft = draft.copy(showTouchControls = it)
        }
        addSwitch(
            tab,
            "8-way walking",
            "On foot, the stick walks you the way you push it instead of turning you",
            draft.modern8WayWalk,
        ) {
            draft = draft.copy(modern8WayWalk = it)
        }
        addOrientationTabs(tab).forEach { (o, body) -> addOrientedControls(o, body) }
    }

    private fun addOrientedControls(o: Orientation, body: LinearLayout) {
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
            Slider("HUD scale", "Size of the money, lives, health and wanted level", "%", SettingLimits.HUD_SCALE),
            draft.of(o).hudScale,
        ) {
            draft = draft.with(o) { s -> s.copy(hudScale = it) }
        }
        if (dualScreenRows) {
            addSlider(
                body,
                Slider(
                    "Game view HUD scale",
                    "Size of zone names, arrows and messages over the game",
                    "%",
                    SettingLimits.VIEWPORT_HUD_SCALE,
                ),
                draft.portraitViewportHudScale,
            ) {
                draft = draft.copy(portraitViewportHudScale = it)
            }
        }
        addTouchLook(o, body)
    }

    private fun addTouchLook(o: Orientation, body: LinearLayout) {
        addSlider(
            body,
            Slider(
                "Touch controls opacity",
                "How solid the touch controls look; lower shows more of the game through them",
                "%",
                SettingLimits.TOUCH_OPACITY,
            ),
            draft.of(o).touchOpacity,
        ) {
            draft = draft.with(o) { s -> s.copy(touchOpacity = it) }
        }
        addSlider(
            body,
            Slider("Touch controls size", "Size of the touch controls", "%", SettingLimits.TOUCH_SCALE),
            draft.of(o).touchScale,
        ) {
            draft = draft.with(o) { s -> s.copy(touchScale = it) }
        }
    }

    fun fillGame(tab: LinearLayout, onChangeGameData: () -> Unit) {
        addSlider(
            tab,
            Slider("Master volume", "Everything the game plays", "", SettingLimits.VOLUME),
            draft.masterVolume,
        ) {
            draft = draft.copy(masterVolume = it)
        }
        addSlider(
            tab,
            Slider("Sound effects volume", "Engines, gunfire, voices and the city", "", SettingLimits.VOLUME),
            draft.sfxVolume,
        ) {
            draft = draft.copy(sfxVolume = it)
        }
        addSlider(tab, Slider("Music volume", "The car radio", "", SettingLimits.VOLUME), draft.musicVolume) {
            draft = draft.copy(musicVolume = it)
        }
        if (Feature.SOUND_3D in Feature.BUILT) {
            addSwitch(
                tab,
                "3D sound",
                "Sounds placed around you, in surround on headphones with spatial audio",
                draft.do3dSound,
            ) {
                draft = draft.copy(do3dSound = it)
            }
        }
        addGameplay(tab, onChangeGameData)
    }

    private fun addGameplay(tab: LinearLayout, onChangeGameData: () -> Unit) {
        addSwitch(
            tab,
            "Exploding scores",
            "Points burst out of the entity you score them on",
            draft.explodingScores,
        ) {
            draft = draft.copy(explodingScores = it)
        }
        addSwitch(
            tab,
            "Frame rate limiter",
            "Keeps the game at its original speed when frame interpolation is off",
            draft.maxFrameRate,
        ) {
            draft = draft.copy(maxFrameRate = it)
        }
        addSwitch(
            tab,
            "Player names",
            "Show names over other players in multiplayer games",
            draft.showPlayerNames,
        ) {
            draft = draft.copy(showPlayerNames = it)
        }
        addSlider(
            tab,
            Slider("Message duration", "How long messages stay on screen", "", SettingLimits.TEXT_SPEED),
            draft.textSpeed,
        ) {
            draft = draft.copy(textSpeed = it)
        }
        tab.addView(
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
    }
}

private const val PAD_DP = 16
private const val UNSELECTED_TAB_ALPHA = 0.45f
private const val UNUSABLE_ALPHA = 0.4f
private const val TAB_MIN_SP = 9f
private const val SUMMARY_SP = 12f
private const val SUMMARY_ALPHA = 0.7f
private const val CHOICE_SUMMARY_SIZE = 0.85f
// While − or + is held, the slider steps this often.
private const val STEP_REPEAT_MS = 100L
