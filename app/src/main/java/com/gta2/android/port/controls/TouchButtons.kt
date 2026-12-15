package com.gta2.android.port.controls

/** Which set of touch controls shows: text entry uses the menu's. */
internal enum class Pad {
    MENU,
    ON_FOOT,
    IN_CAR;

    companion object {
        fun of(mode: ControlMode): Pad =
            when (mode) {
                ControlMode.MENU,
                ControlMode.TEXT_ENTRY -> MENU
                ControlMode.ON_FOOT -> ON_FOOT
                ControlMode.IN_CAR -> IN_CAR
            }
    }
}

/** Where an arrow points, in degrees clockwise from up, and the text drawn instead without the game's arrow sprite. */
internal enum class ArrowDirection(val degrees: Float, val glyph: String) {
    UP(0f, "^"),
    RIGHT(90f, ">"),
    DOWN(180f, "v"),
    LEFT(270f, "<"),
}

internal sealed interface ButtonAction {
    data class Key(val key: GameKey) : ButtonAction

    data object OpenSettings : ButtonAction

    data object OpenMultiplayer : ButtonAction

    data object ToggleMultiplayer : ButtonAction
}

internal sealed interface ButtonFace {
    class Label(val text: String, val inCar: String = text) : ButtonFace

    class Arrow(val direction: ArrowDirection) : ButtonFace
}

/** Every touch button; [tint] is the released fill's RGB. */
internal enum class ButtonId(val face: ButtonFace, val action: ButtonAction, val tint: Int = TINT_PLAIN) {
    MENU_UP(ButtonFace.Arrow(ArrowDirection.UP), ButtonAction.Key(GameKey.UP)),
    MENU_DOWN(ButtonFace.Arrow(ArrowDirection.DOWN), ButtonAction.Key(GameKey.DOWN)),
    MENU_LEFT(ButtonFace.Arrow(ArrowDirection.LEFT), ButtonAction.Key(GameKey.LEFT)),
    MENU_RIGHT(ButtonFace.Arrow(ArrowDirection.RIGHT), ButtonAction.Key(GameKey.RIGHT)),
    MENU_OK(ButtonFace.Label("OK"), ButtonAction.Key(GameKey.RETURN), TINT_GO),
    MENU_BACK(ButtonFace.Label("BACK"), ButtonAction.Key(GameKey.ESCAPE), TINT_STOP),
    MENU_OPTIONS(ButtonFace.Label("OPT"), ButtonAction.OpenSettings),
    MENU_MULTIPLAYER(ButtonFace.Label("MP"), ButtonAction.OpenMultiplayer),
    MULTIPLAYER(ButtonFace.Label("MP"), ButtonAction.ToggleMultiplayer),
    GO(ButtonFace.Label("GO", inCar = "GAS"), ButtonAction.Key(GameKey.UP), TINT_GO),
    REVERSE(ButtonFace.Label("REV"), ButtonAction.Key(GameKey.DOWN), TINT_STOP),
    FIRE(ButtonFace.Label("FIRE"), ButtonAction.Key(GameKey.LCONTROL), TINT_FIRE),
    JUMP(ButtonFace.Label("JUMP", inCar = "HBRK"), ButtonAction.Key(GameKey.SPACE)),
    CAR(ButtonFace.Label("CAR", inCar = "EXIT"), ButtonAction.Key(GameKey.RETURN), TINT_CAR),
    HORN(ButtonFace.Label("HORN"), ButtonAction.Key(GameKey.TAB)),
    WEAPON_PREV(ButtonFace.Label("W-"), ButtonAction.Key(GameKey.Z)),
    WEAPON_NEXT(ButtonFace.Label("W+"), ButtonAction.Key(GameKey.X)),
    ESCAPE(ButtonFace.Label("ESC"), ButtonAction.Key(GameKey.ESCAPE)),

    // F6: the game's pause toggle (Player::Hud_Controls).
    PAUSE(ButtonFace.Label("PAUSE"), ButtonAction.Key(GameKey.F6)),
    OPTIONS(ButtonFace.Label("OPT"), ButtonAction.OpenSettings),

    // F1 and F2: the game's next and previous radio station (Player::Hud_Controls).
    RADIO_NEXT(ButtonFace.Label("FM+"), ButtonAction.Key(GameKey.F1)),
    RADIO_PREV(ButtonFace.Label("FM-"), ButtonAction.Key(GameKey.F2));

    val bit: Int
        get() = 1 shl ordinal
}

/** The buttons held down, one bit per [ButtonId]. */
@JvmInline
internal value class HeldButtons private constructor(private val bits: Int) {
    operator fun contains(id: ButtonId): Boolean = bits and id.bit != 0

    operator fun plus(id: ButtonId): HeldButtons = HeldButtons(bits or id.bit)

    operator fun minus(id: ButtonId): HeldButtons = HeldButtons(bits and id.bit.inv())

    companion object {
        init {
            check(ButtonId.entries.size <= Int.SIZE_BITS) {
                "${ButtonId.entries.size} buttons, one Int holds ${Int.SIZE_BITS}"
            }
        }

        val NONE = HeldButtons(0)
    }
}

// The button sets a pad shows, built once (a touch must not allocate).
private val MENU_BUTTONS =
    arrayOf(
        ButtonId.MENU_UP,
        ButtonId.MENU_DOWN,
        ButtonId.MENU_LEFT,
        ButtonId.MENU_RIGHT,
        ButtonId.MENU_OK,
        ButtonId.MENU_BACK,
        ButtonId.MENU_OPTIONS,
    )
private val MENU_BUTTONS_WITH_MP = MENU_BUTTONS + ButtonId.MENU_MULTIPLAYER
internal val GAME_BUTTONS =
    arrayOf(
        ButtonId.GO,
        ButtonId.REVERSE,
        ButtonId.FIRE,
        ButtonId.JUMP,
        ButtonId.CAR,
        ButtonId.HORN,
        ButtonId.WEAPON_PREV,
        ButtonId.WEAPON_NEXT,
        ButtonId.ESCAPE,
        ButtonId.PAUSE,
        ButtonId.OPTIONS,
    )

// In 8-way walk mode the stick handles forward and turning; REV stays to back up.
private val WALK_BUTTONS = GAME_BUTTONS.filter { it != ButtonId.GO }.toTypedArray()
private val COMPACT_BUTTONS = GAME_BUTTONS.filter { it != ButtonId.GO && it != ButtonId.REVERSE }.toTypedArray()
internal val RADIO_BUTTONS = arrayOf(ButtonId.RADIO_NEXT, ButtonId.RADIO_PREV)

/** The classic in-car buttons, every classic on-foot button among them. */
internal val CAR_BUTTONS = GAME_BUTTONS + RADIO_BUTTONS
private val COMPACT_CAR_BUTTONS = COMPACT_BUTTONS + RADIO_BUTTONS

private val GAME_BUTTONS_MP = GAME_BUTTONS.map { if (it == ButtonId.PAUSE) ButtonId.MULTIPLAYER else it }.toTypedArray()
private val WALK_BUTTONS_MP = WALK_BUTTONS.map { if (it == ButtonId.PAUSE) ButtonId.MULTIPLAYER else it }.toTypedArray()
private val COMPACT_BUTTONS_MP =
    COMPACT_BUTTONS.map { if (it == ButtonId.PAUSE) ButtonId.MULTIPLAYER else it }.toTypedArray()
private val CAR_BUTTONS_MP = CAR_BUTTONS.map { if (it == ButtonId.PAUSE) ButtonId.MULTIPLAYER else it }.toTypedArray()
private val COMPACT_CAR_BUTTONS_MP =
    COMPACT_CAR_BUTTONS.map { if (it == ButtonId.PAUSE) ButtonId.MULTIPLAYER else it }.toTypedArray()

// The compact layout's utility strip and thumb panel; compactPlacement orders the strip.
internal val COMPACT_STRIP =
    arrayOf(
        ButtonId.ESCAPE,
        ButtonId.PAUSE,
        ButtonId.OPTIONS,
        ButtonId.HORN,
        ButtonId.WEAPON_PREV,
        ButtonId.WEAPON_NEXT,
    )
internal val COMPACT_THUMBS =
    arrayOf(ButtonId.FIRE, ButtonId.CAR, ButtonId.JUMP, ButtonId.RADIO_NEXT, ButtonId.RADIO_PREV)

internal fun shownButtons(
    pad: Pad,
    walk: WalkStick,
    scheme: ControlScheme,
    showMultiplayerButton: Boolean = false,
    inMultiplayerGame: Boolean = false,
): Array<ButtonId> {
    val (plain, multiplayer) =
        when (pad) {
            Pad.MENU -> MENU_BUTTONS to MENU_BUTTONS_WITH_MP
            Pad.ON_FOOT -> onFootButtons(walk, scheme)
            Pad.IN_CAR ->
                when (scheme) {
                    ControlScheme.COMPACT -> COMPACT_CAR_BUTTONS to COMPACT_CAR_BUTTONS_MP
                    ControlScheme.CLASSIC -> CAR_BUTTONS to CAR_BUTTONS_MP
                }
        }
    val withMultiplayer = if (pad == Pad.MENU) showMultiplayerButton else inMultiplayerGame
    return if (withMultiplayer) multiplayer else plain
}

private fun onFootButtons(walk: WalkStick, scheme: ControlScheme): Pair<Array<ButtonId>, Array<ButtonId>> =
    when (scheme) {
        ControlScheme.COMPACT -> COMPACT_BUTTONS to COMPACT_BUTTONS_MP
        ControlScheme.CLASSIC ->
            when (walk) {
                WalkStick.EIGHT_WAY -> WALK_BUTTONS to WALK_BUTTONS_MP
                WalkStick.STEER_SLIDER -> GAME_BUTTONS to GAME_BUTTONS_MP
            }
    }

/** The first of [buttons] a touch at ([x], [y]) lands on, or null. */
internal fun buttonAt(
    buttons: Array<ButtonId>,
    layout: ControlsLayout,
    stripShift: Float,
    x: Float,
    y: Float,
): ButtonId? = buttons.firstOrNull { id ->
    val p = layout[id]
    hit(p.shape, x - p.cx, y - p.centreY(stripShift))
}

private const val TINT_PLAIN = 0x14141C
private const val TINT_GO = 0x145A28
private const val TINT_STOP = 0x6E1C1C
private const val TINT_FIRE = 0x824112
private const val TINT_CAR = 0x194173
