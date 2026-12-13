package com.gta2.android.mods.reg2multiplayer

import com.gta2.android.port.power.PowerBudget
import com.gta2.android.port.settings.CodecsFor
import com.gta2.android.port.settings.GameSettings
import com.gta2.android.port.settings.ModRows
import com.gta2.android.port.settings.ModSlice
import com.gta2.android.port.settings.PropertyCodec

/** reG2 protocol multiplayer mod: toggleable in Mods and opens the reG2 lobby dialog. */
internal object Reg2MultiplayerMod : ModSlice<Reg2MultiplayerMode> {
    override val default = Reg2MultiplayerMode.ON
    override val codecs: List<PropertyCodec<Reg2MultiplayerMode, *>> =
        with(CodecsFor<Reg2MultiplayerMode>()) {
            listOf(bool("reg2Multiplayer", { it == Reg2MultiplayerMode.ON }, { _, v -> Reg2MultiplayerMode.of(v) }))
        }

    override fun addRows(
        rows: ModRows,
        settings: Reg2MultiplayerMode,
        edit: ((Reg2MultiplayerMode) -> Reg2MultiplayerMode) -> Unit,
    ) {
        val lobbyRow =
            rows.addButton(
                "reG2 Protocol Multiplayer",
                "Connect to reG2 protocol servers (default 37.120.165.27:27920)",
                "Open reG2 lobby",
            ) { ctx ->
                Reg2MultiplayerDialog(ctx).show()
            }
        lobbyRow.setUsable(settings == Reg2MultiplayerMode.ON)
        rows.addSwitch(
            "Enable reG2 protocol",
            "Allow connecting to reG2 multiplayer servers",
            settings == Reg2MultiplayerMode.ON,
        ) { enabled ->
            lobbyRow.setUsable(enabled)
            edit { Reg2MultiplayerMode.of(enabled) }
        }
    }

    override fun menuAction(settings: Reg2MultiplayerMode): ((android.content.Context) -> Unit)? =
        if (settings == Reg2MultiplayerMode.ON) {
            { ctx -> Reg2MultiplayerDialog(ctx).show() }
        } else {
            null
        }

    override fun apply(settings: Reg2MultiplayerMode, game: GameSettings, budget: PowerBudget) {
        if (settings == Reg2MultiplayerMode.OFF) {
            Reg2MultiplayerBridge.leave()
        }
    }
}
