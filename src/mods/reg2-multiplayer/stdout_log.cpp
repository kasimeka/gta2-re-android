// The netcode logs as reG2 does, to stdout, which Android drops: a pipe in its place, read line by line into the
// app's log (GTA2_NET) on a thread of its own.
#include "mods/reg2-multiplayer/adapter.h"

#include "common/log.h"

#include <unistd.h>

#include <array>
#include <cstdio>
#include <thread>

namespace PortReg2Multiplayer
{
namespace
{
// A line longer than this is logged in pieces
constexpr size_t kLineMax = 512;

void ReadLines(int pipeEnd)
{
    std::array<char, kLineMax + 1> line{};
    size_t used = 0;
    char byte = 0;
    while (read(pipeEnd, &byte, 1) == 1)
    {
        if (byte != '\n')
        {
            line.at(used++) = byte;
        }
        if (byte == '\n' || used == kLineMax)
        {
            line.at(used) = '\0';
            PortLog::Write(PortLog::Level::Info, "GTA2_NET", line.data());
            used = 0;
        }
    }
}
} // namespace

void RouteStdoutToLog()
{
    std::array<int, 2> ends{};
    if (pipe(ends.data()) != 0 || dup2(ends[1], STDOUT_FILENO) < 0)
    {
        PortLog::Write(PortLog::Level::Warn, "GTA2_NET", "the netcode's log stays unseen: no pipe for stdout");
        return;
    }
    close(ends[1]);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    std::thread(ReadLines, ends[0]).detach();
}
} // namespace PortReg2Multiplayer
