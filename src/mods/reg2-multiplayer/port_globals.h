// Global variable registry for reg2client rollback snapshots. Every DEFINE_GLOBAL* in upstream
// Source/ registers its address, size, original 10.5.exe address, and pointee size at startup.
#pragma once

#include <cstddef>
#include <type_traits>

namespace PortMultiplayer
{

struct PortGlobalEntry
{
    const void* mVar;
    unsigned int mSize;
    unsigned int mPointeeSize;
    const char* mName;
    unsigned int mOgAddr;
};

struct PortGlobalRegistrar
{
    PortGlobalRegistrar(const void* var, unsigned int ogAddr, unsigned int size, const char* name,
                        unsigned int pointeeSize);
    PortGlobalEntry entry;
};

auto RegisteredGlobals(size_t* count) -> const PortGlobalEntry* const*;
auto RegisteredGlobalAt(unsigned int ogAddr) -> void*;
auto RegisteredGlobalAtOrDie(unsigned int ogAddr) -> void*;

template <class T, class = void>
struct IsComplete : std::false_type
{
};

template <class T>
struct IsComplete<T, decltype(void(sizeof(T)))> : std::true_type
{
};

template <class T, class = void>
struct IsWinHandle : std::false_type
{
};

template <class T>
struct IsWinHandle<T, decltype(void(&T::unused))> : std::true_type
{
};

template <class T>
constexpr auto PointeeSizeImpl(std::true_type) -> unsigned int
{
    return static_cast<unsigned int>(sizeof(T));
}

template <class T>
constexpr auto PointeeSizeImpl(std::false_type) -> unsigned int
{
    return 0;
}

template <class T>
constexpr auto PointeeSizeOf(const T*) -> unsigned int
{
    return 0;
}

template <class T>
constexpr auto PointeeSizeOf(T* const*) -> unsigned int
{
    return PointeeSizeImpl<T>(std::integral_constant < bool, IsComplete<T>::value && !IsWinHandle<T>::value > {});
}

} // namespace PortMultiplayer

#define PORT_GLOBAL_REGISTER_AS(id, var, addr)                                                                         \
    static const ::PortMultiplayer::PortGlobalRegistrar portGlobal_##id(&(var), static_cast<unsigned int>(addr),       \
                                                                        static_cast<unsigned int>(sizeof(var)), #var,  \
                                                                        ::PortMultiplayer::PointeeSizeOf(&(var)))
#define PORT_GLOBAL_REGISTER(name, addr) PORT_GLOBAL_REGISTER_AS(name, name, addr)
