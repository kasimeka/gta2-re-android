# Upstream includes "lighting.hpp" by bare name.
list(APPEND PORT_INCLUDES "-I${GTA2_SRC}/mods/lighting")

# Dynamic lighting and the day/night cycle.
gta2_optional_slice(FANCY_LIGHTING ON mods/lighting/day_night.cpp mods/lighting/dynamic_lights.cpp)
