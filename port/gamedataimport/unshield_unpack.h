#pragma once
// Unpacks the game data from the Rockstar Classics InstallShield installer (GTA2.exe).
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string_view>

namespace PortGameDataImport
{
// Ids match InstallShieldError in GameDataImportNative.kt, in the same order.
enum class UnpackError : int32_t
{
    InstallerUnreadable,
    CabinetsTruncated,
    ArchiveUnreadable,
    NothingExtracted,
};

// Whether a '/'-separated archive path names a file below data/ (any case), which makes it relative.
constexpr bool IsBelowDataDir(std::string_view rel)
{
    constexpr std::string_view kDataDir = "data/";
    if (rel.size() <= kDataDir.size())
    {
        return false;
    }
    for (size_t i = 0; i < kDataDir.size(); ++i)
    {
        const char c = rel[i];
        if ((c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c) != kDataDir[i])
        {
            return false;
        }
    }
    return true;
}

// Whether a '/'-separated path has a ".." component, which could lead out of the output folder.
constexpr bool HasParentComponent(std::string_view rel)
{
    size_t start = 0;
    while (start <= rel.size())
    {
        const size_t end = std::min(rel.find('/', start), rel.size());
        if (rel.substr(start, end - start) == "..")
        {
            return true;
        }
        start = end + 1;
    }
    return false;
}

static_assert(IsBelowDataDir("data/e.gxt") && IsBelowDataDir("DATA/audio/bil.sdt"));
static_assert(!IsBelowDataDir("/data/e.gxt") && !IsBelowDataDir("data/") && !IsBelowDataDir("datax/e.gxt"));
static_assert(HasParentComponent("data/../e.gxt") && HasParentComponent("data/x/..") && HasParentComponent(".."));
static_assert(!HasParentComponent("data/..e.gxt") && !HasParentComponent("data/e.gxt") && !HasParentComponent(""));

// The number of files extracted below outDir/data, at least one.
std::expected<int, UnpackError> UnpackInstaller(const char* exePath, const char* outDir);
} // namespace PortGameDataImport
