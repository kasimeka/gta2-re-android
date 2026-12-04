// Built instead of the lighting slice when it is compiled out: the time of day's frames gather no dynamic lights.
#include "lighting.hpp"

auto PortLighting::IsFancyLightingEnabled() -> bool
{
    return false;
}
