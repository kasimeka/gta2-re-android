# Network games against reG2 servers, on reG2's netcode (reg2client); off, port/network builds the game offline.
gta2_optional_slice(REG2_MULTIPLAYER ON
    mods/reg2-multiplayer/port_globals.cpp
    mods/reg2-multiplayer/adapter_game.cpp
    mods/reg2-multiplayer/adapter_host.cpp
    mods/reg2-multiplayer/net_classes.cpp
    mods/reg2-multiplayer/reg2_bridge.cpp
    mods/reg2-multiplayer/menu.cpp
    mods/reg2-multiplayer/hud_text.cpp
    mods/reg2-multiplayer/overlay.cpp
    mods/reg2-multiplayer/quit_prompt.cpp
    mods/reg2-multiplayer/smoothing.cpp
    mods/reg2-multiplayer/stdout_log.cpp
)
