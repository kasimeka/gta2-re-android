# Upstream includes "lighting.hpp" by bare name.
list(APPEND PORT_INCLUDES "-I${GTA2_PORT}/features/lighting")

option(GTA2_ENABLE_FANCY_LIGHTING "Dynamic lighting and day/night cycle" ON)
if(GTA2_ENABLE_FANCY_LIGHTING)
    list(APPEND PORT_SOURCES features/lighting/day_night.cpp features/lighting/dynamic_lights.cpp)
    list(APPEND PORT_DEFINES -DGTA2_FANCY_LIGHTING=1)
else()
    list(APPEND PORT_DEFINES -DGTA2_FANCY_LIGHTING=0)
endif()
