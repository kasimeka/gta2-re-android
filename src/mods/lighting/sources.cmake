# Upstream includes "lighting.hpp" by bare name.
list(APPEND PORT_INCLUDES "-I${GTA2_SRC}/mods/lighting")

# Dynamic lighting: headlights, brake lights, gunfire, fires and explosions light up their surroundings.
gta2_optional_slice(FANCY_LIGHTING ON mods/lighting/dynamic_lights.cpp OFF mods/lighting/lighting_off.cpp)
