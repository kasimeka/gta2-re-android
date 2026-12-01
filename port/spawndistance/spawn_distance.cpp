// The spawn distance Kotlin selects, read by the 06-spawn-distance patch.
#include "spawndistance/spawn_distance.h"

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
