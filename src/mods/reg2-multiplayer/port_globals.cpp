#include "mods/reg2-multiplayer/port_globals.h"

#include "common/gta2_assert.h"
#include "common/log.h"

#include <array>
#include <cstdlib>

namespace PortMultiplayer
{

namespace
{

constexpr size_t kMaxPortGlobals = 8192;

auto Storage() -> std::array<const PortGlobalEntry*, kMaxPortGlobals>&
{
    static std::array<const PortGlobalEntry*, kMaxPortGlobals> entries{};
    return entries;
}

auto Count() -> size_t&
{
    static size_t count = 0;
    return count;
}

} // namespace

PortGlobalRegistrar::PortGlobalRegistrar(const void* var, unsigned int ogAddr, unsigned int size, const char* name,
                                         unsigned int pointeeSize)
    : entry{.mVar = var, .mSize = size, .mPointeeSize = pointeeSize, .mName = name, .mOgAddr = ogAddr}
{
    auto& count = Count();
    GTA2_ASSERT(count < kMaxPortGlobals, "PortGlobal registry full (%zu)", count);
    Storage()[count++] = &entry;
}

auto RegisteredGlobals(size_t* count) -> const PortGlobalEntry* const*
{
    if (count != nullptr)
    {
        *count = Count();
    }
    return Storage().data();
}

auto RegisteredGlobalAt(unsigned int ogAddr) -> void*
{
    const auto& entries = Storage();
    const size_t total = Count();
    for (size_t i = 0; i < total; ++i)
    {
        if (entries[i]->mOgAddr == ogAddr)
        {
            return const_cast<void*>(entries[i]->mVar);
        }
    }
    return nullptr;
}

auto RegisteredGlobalAtOrDie(unsigned int ogAddr) -> void*
{
    void* ptr = RegisteredGlobalAt(ogAddr);
    if (ptr == nullptr)
    {
        PortLog::Print(PortLog::Level::Error, "GTA2_MP", "PortGlobalAtOrDie: missing global 0x%X", ogAddr);
        std::abort();
    }
    return ptr;
}

} // namespace PortMultiplayer
