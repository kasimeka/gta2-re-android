# Upstream includes "lighting.hpp" by bare name.
list(APPEND PORT_INCLUDES "-I${GTA2_PORT}/lighting")

option(GTA2_ENABLE_FANCY_LIGHTING "Dynamic lighting and day/night cycle" ON)
if(GTA2_ENABLE_FANCY_LIGHTING)
    list(APPEND PORT_SOURCES lighting/day_night.cpp lighting/dynamic_lights.cpp lighting/lighting_jni.cpp)
    list(APPEND PORT_DEFINES -DGTA2_FANCY_LIGHTING=1)
else()
    list(APPEND PORT_SOURCES lighting/lighting_off.cpp)
    list(APPEND PORT_DEFINES -DGTA2_FANCY_LIGHTING=0)
endif()
