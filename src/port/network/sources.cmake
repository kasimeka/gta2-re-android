# The game's network classes offline, unless the reg2-multiplayer mod builds them on its netcode.
if(NOT (GTA2_ENABLE_MODS AND GTA2_ENABLE_REG2_MULTIPLAYER))
    list(APPEND PORT_SOURCES port/network/net_stub.cpp)
endif()
