# reG2 protocol multiplayer session, prediction/reconciliation, and entity sync.
gta2_optional_slice(REG2_MULTIPLAYER ON
    mods/reg2-multiplayer/port_globals.cpp
    mods/reg2-multiplayer/adapter_game.cpp
    mods/reg2-multiplayer/adapter_host.cpp
    mods/reg2-multiplayer/reg2_bridge.cpp
    mods/reg2-multiplayer/menu.cpp
    mods/reg2-multiplayer/hud_text.cpp
    mods/reg2-multiplayer/overlay.cpp
    mods/reg2-multiplayer/smoothing.cpp
    mods/reg2-multiplayer/stdout_log.cpp
)
