package com.gta2.android.port.settings

import android.annotation.SuppressLint
import android.app.AlertDialog
import android.content.Context
import android.content.Intent
import android.os.Handler
import android.os.Looper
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
import android.widget.Toast
import androidx.annotation.DrawableRes
import androidx.annotation.StringRes
import androidx.appcompat.widget.SwitchCompat
import androidx.core.content.ContextCompat
import androidx.core.net.toUri
import com.google.android.material.button.MaterialButton
import com.gta2.android.R
import com.gta2.android.common.Feature
import com.gta2.android.common.Orientation
import com.gta2.android.port.controls.ControlScheme
import com.gta2.android.port.power.PowerSavingMode
import com.gta2.android.port.update.UpdateCheck

internal object SettingsDialog {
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
     * Shows [settings] (already normalised) for editing, on [initialTab], with [mods]' rows on the Mods tab and the
     * [languages] the game data holds on the Game tab. The Game tab's "Change game data" runs with this dialog still
     * open.
     */
    @Suppress("LongParameterList") // the dialog's inputs, each from a different slice
    fun show(
        context: Context,
        settings: GameSettings,
        mods: List<ModSlice<*>>,
        languages: Set<GameLanguage>,
        initialTab: Tab,
        actions: Actions,
    ) {
        val form = SettingsForm(context, settings)
        // A build without mods has no Mods tab.
        val shown = Tab.entries.filter { it != Tab.MODS || mods.isNotEmpty() }
        val first = initialTab.takeIf { it in shown } ?: Tab.DISPLAY
        val tabs = form.addTabBar(form.root, shown, Tab::label, first, TabBarPads(0, form.pad / 2))
        form.fillDisplay(tabs.getValue(Tab.DISPLAY))
        form.fillControls(tabs.getValue(Tab.CONTROLS))
        form.fillGame(tabs.getValue(Tab.GAME), languages, actions.onChangeGameData)
        tabs[Tab.MODS]?.let { form.fillMods(it, mods) }
        val content =
            LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                tabs.values.forEach(::addView)
            }
        form.root.addView(ScrollView(context).apply { addView(content) })

        AlertDialog.Builder(context)
            .setTitle(R.string.settings_title)
            .setView(form.root)
            .setPositiveButton(R.string.settings_apply) { _, _ -> actions.onApply(form.draft) }
            .setNegativeButton(R.string.close, null)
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

    fun str(@StringRes id: Int): String = context.getString(id)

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
    fun addSwitch(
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
    fun setUsable(row: View, usable: Boolean) {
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
    fun <T> addChoice(
        parent: LinearLayout,
        title: String,
        choices: List<Triple<T, String, String?>>,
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
                        if (summary == null) {
                            label
                        } else {
                            SpannableStringBuilder(label)
                                .append('\n')
                                .append(
                                    summary,
                                    RelativeSizeSpan(CHOICE_SUMMARY_SIZE),
                                    Spanned.SPAN_EXCLUSIVE_EXCLUSIVE,
                                )
                        }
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
    fun addSlider(parent: LinearLayout, slider: Slider, initial: Int, onChange: (Int) -> Unit): View {
        val title = str(slider.title)
        fun labelText(value: Int) = context.getString(R.string.slider_value, title, value, slider.unit)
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
                addView(stepButton(bar, -1, R.drawable.ic_remove, R.string.slider_decrease, title))
                addView(bar, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
                addView(stepButton(bar, 1, R.drawable.ic_add, R.string.slider_increase, title))
            }
        val container =
            LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                addView(label)
                addView(summaryView(str(slider.summary)))
                addView(row)
            }
        parent.addView(container)
        return container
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
            str(R.string.power_saving),
            listOf(
                Triple(
                    PowerSavingMode.WITH_BATTERY_SAVER,
                    str(R.string.power_saving_battery_saver),
                    str(R.string.power_saving_battery_saver_summary),
                ),
                Triple(
                    PowerSavingMode.ALWAYS,
                    str(R.string.power_saving_always),
                    str(R.string.power_saving_always_summary),
                ),
                Triple(PowerSavingMode.OFF, str(R.string.power_saving_off), str(R.string.power_saving_off_summary)),
            ),
            draft.powerSaving,
        ) {
            draft = draft.copy(powerSaving = it)
        }
        addSwitch(
            tab,
            str(R.string.widescreen),
            str(R.string.widescreen_summary),
            draft.widescreen,
        ) {
            draft = draft.copy(widescreen = it)
        }
        if (Feature.INTERPOLATION in Feature.BUILT) {
            addSwitch(
                tab,
                str(R.string.interpolation),
                str(R.string.interpolation_summary),
                draft.interpolation,
            ) {
                draft = draft.copy(interpolation = it)
            }
        }
        addView(tab)
    }

    fun fillMods(tab: LinearLayout, mods: List<ModSlice<*>>) {
        // The rows of mods that need the game's arrows, greyed out while another mod hides them.
        val arrowRows = mutableListOf<View>()
        fun refreshArrowRows() {
            val hidden = mods.any { hidesHudArrows(it, draft.mods) }
            arrowRows.forEach { setUsable(it, !hidden) }
        }
        mods.forEach { mod ->
            val rows = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
            tab.addView(rows)
            addModRows(mod, rows, ::refreshArrowRows)
            if (mod.needsHudArrows) arrowRows += rows
        }
        refreshArrowRows()
    }

    private fun <S : Any> hidesHudArrows(mod: ModSlice<S>, all: ModSettings) = mod.hidesHudArrows(all[mod])

    private fun <S : Any> addModRows(mod: ModSlice<S>, parent: LinearLayout, changed: () -> Unit) {
        val rows =
            object : ModRows {
                override fun addSwitch(title: Int, summary: Int, initial: Boolean, onChange: (Boolean) -> Unit) =
                    this@SettingsForm.addSwitch(parent, str(title), str(summary), initial, onChange).let { row ->
                        RowHandle { setUsable(row, it) }
                    }

                override fun addSlider(slider: Slider, initial: Int, onChange: (Int) -> Unit) =
                    this@SettingsForm.addSlider(parent, slider, initial, onChange).let { row ->
                        RowHandle { setUsable(row, it) }
                    }

                override fun <T> addChoice(title: Int, choices: List<Choice<T>>, initial: T, onChange: (T) -> Unit) =
                    this@SettingsForm.addChoice(
                        parent,
                        str(title),
                        choices.map { Triple(it.value, str(it.label), str(it.summary)) },
                        initial,
                        onChange,
                    )
            }
        mod.addRows(rows, draft.mods[mod]) { change ->
            draft = draft.copy(mods = draft.mods.with(mod, change(draft.mods[mod])))
            changed()
        }
    }

    private fun addView(tab: LinearLayout) {
        addSlider(
            tab,
            Slider(R.string.gamma, R.string.gamma_summary, "", SettingLimits.GAMMA),
            draft.gamma,
        ) {
            draft = draft.copy(gamma = it)
        }

        addOrientationTabs(tab).forEach { (o, body) ->
            addSlider(body, Slider(R.string.zoom, R.string.zoom_summary, "%", SettingLimits.ZOOM), draft.of(o).zoom) {
                draft = draft.with(o) { s -> s.copy(zoom = it) }
            }
        }
    }

    fun fillControls(tab: LinearLayout) {
        addSwitch(tab, str(R.string.touch_controls), str(R.string.touch_controls_summary), draft.showTouchControls) {
            draft = draft.copy(showTouchControls = it)
        }
        addSwitch(
            tab,
            str(R.string.walk_8_way),
            str(R.string.walk_8_way_summary),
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
            str(R.string.compact_controls),
            str(R.string.compact_controls_summary),
            draft.of(o).scheme == ControlScheme.COMPACT,
        ) {
            draft = draft.with(o) { s -> s.copy(scheme = if (it) ControlScheme.COMPACT else ControlScheme.CLASSIC) }
        }
        if (dualScreenRows) {
            addSwitch(
                body,
                str(R.string.dual_screen_hud),
                str(R.string.dual_screen_hud_summary),
                draft.portraitDualScreen,
            ) {
                draft = draft.copy(portraitDualScreen = it)
            }
        }
        addSlider(
            body,
            Slider(R.string.hud_scale, R.string.hud_scale_summary, "%", SettingLimits.HUD_SCALE),
            draft.of(o).hudScale,
        ) {
            draft = draft.with(o) { s -> s.copy(hudScale = it) }
        }
        if (dualScreenRows) {
            addSlider(
                body,
                Slider(
                    R.string.viewport_hud_scale,
                    R.string.viewport_hud_scale_summary,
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
                R.string.touch_opacity,
                R.string.touch_opacity_summary,
                "%",
                SettingLimits.TOUCH_OPACITY,
            ),
            draft.of(o).touchOpacity,
        ) {
            draft = draft.with(o) { s -> s.copy(touchOpacity = it) }
        }
        addSlider(
            body,
            Slider(R.string.touch_size, R.string.touch_size_summary, "%", SettingLimits.TOUCH_SCALE),
            draft.of(o).touchScale,
        ) {
            draft = draft.with(o) { s -> s.copy(touchScale = it) }
        }
    }

    fun fillGame(tab: LinearLayout, languages: Set<GameLanguage>, onChangeGameData: () -> Unit) {
        addLanguage(tab, languages)
        addSlider(
            tab,
            Slider(R.string.master_volume, R.string.master_volume_summary, "", SettingLimits.VOLUME),
            draft.masterVolume,
        ) {
            draft = draft.copy(masterVolume = it)
        }
        addSlider(
            tab,
            Slider(R.string.sfx_volume, R.string.sfx_volume_summary, "", SettingLimits.VOLUME),
            draft.sfxVolume,
        ) {
            draft = draft.copy(sfxVolume = it)
        }
        addSlider(
            tab,
            Slider(R.string.music_volume, R.string.music_volume_summary, "", SettingLimits.VOLUME),
            draft.musicVolume,
        ) {
            draft = draft.copy(musicVolume = it)
        }
        if (Feature.SOUND_3D in Feature.BUILT) {
            addSwitch(
                tab,
                str(R.string.sound_3d),
                str(R.string.sound_3d_summary),
                draft.do3dSound,
            ) {
                draft = draft.copy(do3dSound = it)
            }
        }
        addGameplay(tab, onChangeGameData)
        addUpdateCheck(tab)
    }

    // Match phone, then each language the game data holds (and the one picked, even if its files have gone), by its
    // own name.
    private fun addLanguage(tab: LinearLayout, languages: Set<GameLanguage>) {
        val picked = (draft.language as? LanguageChoice.Fixed)?.language
        val listed = GameLanguage.entries.filter { it in languages || it == picked }
        val choices =
            listOf(
                Triple<LanguageChoice, String, String?>(
                    LanguageChoice.MatchPhone,
                    str(R.string.language_match_phone),
                    str(R.string.language_match_phone_summary),
                )
            ) + listed.map { Triple(LanguageChoice.Fixed(it), it.ownName, null) }
        addChoice(tab, str(R.string.language_title), choices, draft.language) {
            draft = draft.copy(language = it)
        }
    }

    private fun addGameplay(tab: LinearLayout, onChangeGameData: () -> Unit) {
        addSwitch(
            tab,
            str(R.string.exploding_scores),
            str(R.string.exploding_scores_summary),
            draft.explodingScores,
        ) {
            draft = draft.copy(explodingScores = it)
        }
        addSwitch(
            tab,
            str(R.string.frame_limiter),
            str(R.string.frame_limiter_summary),
            draft.maxFrameRate,
        ) {
            draft = draft.copy(maxFrameRate = it)
        }
        addSwitch(
            tab,
            str(R.string.player_names),
            str(R.string.player_names_summary),
            draft.showPlayerNames,
        ) {
            draft = draft.copy(showPlayerNames = it)
        }
        addSlider(
            tab,
            Slider(R.string.text_speed, R.string.text_speed_summary, "", SettingLimits.TEXT_SPEED),
            draft.textSpeed,
        ) {
            draft = draft.copy(textSpeed = it)
        }
        tab.addView(
            LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                setPadding(0, pad, 0, 0)
                addView(titleView(str(R.string.game_data)))
                addView(summaryView(str(R.string.game_data_summary)))
                addView(
                    Button(context).apply {
                        setText(R.string.swap_title)
                        setOnClickListener { onChangeGameData() }
                    }
                )
            }
        )
    }

    private fun addUpdateCheck(tab: LinearLayout) {
        val versionName = UpdateCheck.currentVersionName(context)
        tab.addView(
            LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                setPadding(0, pad, 0, 0)
                addView(titleView(str(R.string.check_for_updates)))
                addView(summaryView(context.getString(R.string.check_for_updates_summary, versionName)))
                addView(
                    Button(context).apply {
                        setText(R.string.check_for_updates)
                        setOnClickListener { checkForUpdates(this) }
                    }
                )
            }
        )
    }

    private fun checkForUpdates(button: Button) {
        button.isEnabled = false
        Toast.makeText(context, R.string.update_checking, Toast.LENGTH_SHORT).show()
        val appContext = context.applicationContext
        val main = Handler(Looper.getMainLooper())
        Thread {
                val result = UpdateCheck.check(appContext)
                main.post {
                    val activity = context as? android.app.Activity
                    if (activity?.isFinishing == true || activity?.isDestroyed == true) return@post
                    button.isEnabled = true
                    showUpdateResult(result)
                }
            }
            .start()
    }

    private fun showUpdateResult(result: UpdateCheck.Result) {
        when (result) {
            is UpdateCheck.Result.UpToDate ->
                Toast.makeText(context, R.string.update_up_to_date, Toast.LENGTH_SHORT).show()
            is UpdateCheck.Result.Failed -> Toast.makeText(context, result.message, Toast.LENGTH_LONG).show()
            is UpdateCheck.Result.Available -> showUpdateAvailable(result.release)
        }
    }

    private fun showUpdateAvailable(release: UpdateCheck.Release) {
        val notes =
            release.changes
                .mapNotNull { it.notes.takeIf(String::isNotBlank) }
                .joinToString("\n\n")
                .ifBlank { release.pageUrl }
        AlertDialog.Builder(context)
            .setTitle(context.getString(R.string.update_available_title, release.version.toString()))
            .setMessage(notes)
            .setPositiveButton(R.string.update_download) { _, _ -> openUrl(release.downloadUrl) }
            .setNeutralButton(R.string.update_release_page) { _, _ -> openUrl(release.pageUrl) }
            .setNegativeButton(R.string.close, null)
            .show()
    }

    private fun openUrl(url: String) {
        runCatching {
                context.startActivity(Intent(Intent.ACTION_VIEW, url.toUri()))
            }
            .onFailure {
                Toast.makeText(context, R.string.update_check_failed, Toast.LENGTH_SHORT).show()
            }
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
