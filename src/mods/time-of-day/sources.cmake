# The day and night maths, which the lighting slice's lights read too, then the setting: always dusk, always noon or a
# day/night cycle.
list(APPEND PORT_SOURCES mods/time-of-day/day_night.cpp)
gta2_optional_slice(TIME_OF_DAY ON mods/time-of-day/time_of_day.cpp OFF mods/time-of-day/time_of_day_off.cpp)
