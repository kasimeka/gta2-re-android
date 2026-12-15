list(APPEND PORT_SOURCES features/interpolation/steps.cpp)
# Frames drawn between logic steps; off, the game draws once a step as the original.
gta2_optional_slice(INTERPOLATION ON features/interpolation/interpolation.cpp OFF features/interpolation/interpolation_off.cpp)
