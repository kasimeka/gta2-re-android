option(GTA2_ENABLE_RADAR "Option for a minimap of the level with the HUD's arrows on it" ON)
if(GTA2_ENABLE_RADAR)
    list(APPEND PORT_SOURCES
        mods/radar/radar.cpp mods/radar/radar_draws.cpp mods/radar/map_picture.cpp mods/radar/style_reads.cpp
        mods/radar/places.cpp mods/radar/map/pause_map.cpp
    )
    list(APPEND PORT_DEFINES -DGTA2_RADAR=1)
else()
    list(APPEND PORT_DEFINES -DGTA2_RADAR=0)
endif()
