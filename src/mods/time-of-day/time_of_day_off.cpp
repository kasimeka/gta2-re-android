// Built instead of the time of day setting when the slice is compiled out: no cycle, and the game's dusk switch stays
// as the game has it.
#include "time-of-day/time_of_day.h"

auto PortTimeOfDay::CycleOn() -> bool
{
    return false;
}
