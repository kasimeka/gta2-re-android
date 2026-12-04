// The spawn distance Kotlin selects, read by the spawn-distance patch.
#include "spawn-distance/spawn_distance.h"

namespace
{
PortSpawnDistance::Multiple gMultiple = PortSpawnDistance::Multiple::Original();
} // namespace

auto PortSpawnDistance::Selected() -> Multiple
{
    return gMultiple;
}

void PortSpawnDistance::Select(Multiple multiple)
{
    gMultiple = multiple;
}
