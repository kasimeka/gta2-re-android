// Native InstallShield SFX unpacker for GTA2 Rockstar Classics installer.
#include "gamedataimport/unshield_unpack.h"

#include <algorithm>
#include <android/log.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <optional>
#ifdef fopen
#undef fopen
#endif
#include <string>
#include <string_view>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <vector>

extern "C" {
// cppcheck-suppress missingInclude ; vendored C library, analysed on its own terms
#include "libunshield.h"
}

// NOLINTBEGIN(cppcoreguidelines-macro-usage,cppcoreguidelines-pro-type-vararg): a template would lose -Wformat
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GTA2_UNPACK", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_UNPACK", __VA_ARGS__)
// NOLINTEND(cppcoreguidelines-macro-usage,cppcoreguidelines-pro-type-vararg)

namespace
{
// An InstallShield file stored inside the self-extracting GTA2.exe.
struct EmbeddedFile
{
    std::string_view name;
    long offset{};
    size_t length{};
};

// Where the official Rockstar Classics GTA2.exe keeps its InstallShield header and cabinets.
constexpr std::array<EmbeddedFile, 3> kEmbeddedFiles{{
    {.name = "data1.hdr", .offset = 0xee96e, .length = 71292},
    {.name = "data1.cab", .offset = 0x604aa, .length = 582812},
    {.name = "data2.cab", .offset = 0x100016, .length = 359762427},
}};
constexpr std::string_view kFirstCabinet = "data1.cab";

constexpr size_t kCopyChunkBytes = size_t{256} * 1024;

constexpr mode_t kDirMode = 0775;

void MakeDirs(const std::string& path)
{
    for (size_t i = 1; i < path.size(); ++i)
    {
        if (path[i] == '/')
        {
            mkdir(path.substr(0, i).c_str(), kDirMode);
        }
    }
    mkdir(path.c_str(), kDirMode);
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): the embedded file table names offset and length
auto CopySlice(FILE* src, long offset, size_t length, const std::string& dstPath) -> bool
{
    if (fseek(src, offset, SEEK_SET) != 0)
    {
        return false;
    }
    FILE* dst = fopen(dstPath.c_str(), "wb"); // NOLINT(cppcoreguidelines-owning-memory): stdio, closed below
    if (dst == nullptr)
    {
        return false;
    }
    std::vector<uint8_t> buf(kCopyChunkBytes);
    size_t remaining = length;
    bool copied = true;
    while (copied && remaining > 0)
    {
        const size_t got = fread(buf.data(), 1, std::min(remaining, buf.size()), src);
        copied = got > 0 && fwrite(buf.data(), 1, got, dst) == got;
        remaining -= got;
    }
    fclose(dst);
    return copied;
}

auto IsExecutablesGroup(const char* name) -> bool
{
    return (name != nullptr) && (strcasecmp(name, "App Executables") == 0 || strcasecmp(name, "App_Executables") == 0);
}

auto CabPath(const std::string& cabDir, std::string_view name) -> std::string
{
    return cabDir + "/" + std::string(name);
}

// The archive file's path below the output folder, or nothing when it is not game data to extract.
auto ExtractPath(Unshield* u, int index) -> std::optional<std::string>
{
    const char* fname = unshield_file_name(u, index);
    const int dirIdx = unshield_file_directory(u, index);
    const char* dname = (dirIdx >= 0) ? unshield_directory_name(u, dirIdx) : "";
    if ((fname == nullptr) || (*fname == 0))
    {
        return std::nullopt;
    }
    std::string rel;
    if ((dname != nullptr) && (*dname != 0))
    {
        rel = dname;
        if (rel.back() != '\\' && rel.back() != '/')
        {
            rel.push_back('/');
        }
    }
    rel += fname;
    std::ranges::replace(rel, '\\', '/');
    if (!PortGameDataImport::IsBelowDataDir(rel))
    {
        return std::nullopt;
    }
    if (PortGameDataImport::HasParentComponent(rel))
    {
        LOGE("Skipping archive path that leaves the output folder: %s", rel.c_str());
        return std::nullopt;
    }
    return rel;
}
} // namespace

auto PortGameDataImport::UnpackInstaller(const char* exePath, const char* outDir)
    -> std::expected<int, PortGameDataImport::UnpackError>
{
    GTA2_ASSERT(exePath && outDir, "installer or output path missing");

    FILE* file = fopen(exePath, "rb"); // NOLINT(cppcoreguidelines-owning-memory): stdio, closed below
    if (file == nullptr)
    {
        LOGE("Failed to open installer: %s", exePath);
        return std::unexpected(UnpackError::InstallerUnreadable);
    }

    const std::string cabDir = std::string(outDir) + "/.cabs_tmp";
    MakeDirs(cabDir);
    const bool sliced = std::ranges::all_of(kEmbeddedFiles, [&](const EmbeddedFile& embedded) {
        return CopySlice(file, embedded.offset, embedded.length, CabPath(cabDir, embedded.name));
    });
    fclose(file);
    if (!sliced)
    {
        LOGE("Failed to slice InstallShield CABs from %s", exePath);
        return std::unexpected(UnpackError::CabinetsTruncated);
    }

    const std::string firstCabinet = CabPath(cabDir, kFirstCabinet);
    Unshield* u = unshield_open(firstCabinet.c_str());
    if (u == nullptr)
    {
        LOGE("unshield_open failed on %s", firstCabinet.c_str());
        return std::unexpected(UnpackError::ArchiveUnreadable);
    }

    const int groupCount = unshield_file_group_count(u);
    int extracted = 0;

    for (int group = 0; group < groupCount; ++group)
    {
        const UnshieldFileGroup* grp = unshield_file_group_get(u, group);
        if ((grp == nullptr) || !IsExecutablesGroup(grp->name))
        {
            continue;
        }
        for (int i = grp->first_file; i <= grp->last_file; ++i)
        {
            if (!unshield_file_is_valid(u, i))
            {
                continue;
            }
            const std::optional<std::string> rel = ExtractPath(u, i);
            if (!rel)
            {
                continue;
            }
            const std::string fullPath = std::string(outDir) + "/" + *rel;
            const size_t slash = fullPath.rfind('/');
            if (slash != std::string::npos)
            {
                MakeDirs(fullPath.substr(0, slash));
            }
            if (unshield_file_save(u, i, fullPath.c_str()))
            {
                ++extracted;
            }
        }
    }

    unshield_close(u);
    for (const EmbeddedFile& embedded : kEmbeddedFiles)
    {
        remove(CabPath(cabDir, embedded.name).c_str());
    }
    rmdir(cabDir.c_str());

    LOGI("Extracted %d files into %s", extracted, outDir);
    if (extracted == 0)
    {
        return std::unexpected(UnpackError::NothingExtracted);
    }
    return extracted;
}
