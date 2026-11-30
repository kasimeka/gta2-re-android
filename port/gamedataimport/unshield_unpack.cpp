// Native InstallShield SFX unpacker for GTA2 Rockstar Classics installer.
#include "gamedataimport/unshield_unpack.h"

#include <algorithm>
#include <android/log.h>
#include <array>
#include <cstdint>
#include <cstdio>
#include <expected>
#ifdef fopen
#undef fopen
#endif
#include <string>
#include <string_view>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

extern "C" {
#include "libunshield.h"
}

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GTA2_UNPACK", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_UNPACK", __VA_ARGS__)

namespace
{
// An InstallShield file stored inside the self-extracting GTA2.exe.
struct EmbeddedFile
{
    std::string_view name;
    long offset;
    size_t length;
};

// Where the official Rockstar Classics GTA2.exe keeps its InstallShield header and cabinets.
constexpr std::array<EmbeddedFile, 3> kEmbeddedFiles{{
    {.name = "data1.hdr", .offset = 0xee96e, .length = 71292},
    {.name = "data1.cab", .offset = 0x604aa, .length = 582812},
    {.name = "data2.cab", .offset = 0x100016, .length = 359762427},
}};
constexpr std::string_view kFirstCabinet = "data1.cab";

constexpr size_t kCopyChunkBytes = 256 * 1024;

void MakeDirs(const std::string& path)
{
    for (size_t i = 1; i < path.size(); ++i)
    {
        if (path[i] == '/')
        {
            mkdir(path.substr(0, i).c_str(), 0775);
        }
    }
    mkdir(path.c_str(), 0775);
}

auto CopySlice(FILE* src, long offset, size_t length, const std::string& dstPath) -> bool
{
    if (fseek(src, offset, SEEK_SET) != 0)
    {
        return false;
    }
    FILE* dst = fopen(dstPath.c_str(), "wb");
    if (dst == nullptr)
    {
        return false;
    }
    std::vector<uint8_t> buf(kCopyChunkBytes);
    size_t remaining = length;
    bool ok = true;
    while (ok && remaining > 0)
    {
        const size_t rd = fread(buf.data(), 1, std::min(remaining, buf.size()), src);
        ok = rd > 0 && fwrite(buf.data(), 1, rd, dst) == rd;
        remaining -= rd;
    }
    fclose(dst);
    return ok;
}

auto IsExecutablesGroup(const char* name) -> bool
{
    return (name != nullptr) && (strcasecmp(name, "App Executables") == 0 || strcasecmp(name, "App_Executables") == 0);
}

auto CabPath(const std::string& cabDir, std::string_view name) -> std::string
{
    return cabDir + "/" + std::string(name);
}
} // namespace

auto PortGameDataImport::UnpackInstaller(const char* exePath, const char* outDir)
    -> std::expected<int, PortGameDataImport::UnpackError>
{
    GTA2_ASSERT(exePath && outDir, "installer or output path missing");

    FILE* f = fopen(exePath, "rb");
    if (f == nullptr)
    {
        LOGE("Failed to open installer: %s", exePath);
        return std::unexpected(UnpackError::InstallerUnreadable);
    }

    const std::string cabDir = std::string(outDir) + "/.cabs_tmp";
    MakeDirs(cabDir);
    const bool sliced = std::ranges::all_of(kEmbeddedFiles, [&](const EmbeddedFile& e) {
        return CopySlice(f, e.offset, e.length, CabPath(cabDir, e.name));
    });
    fclose(f);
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

    for (int g = 0; g < groupCount; ++g)
    {
        UnshieldFileGroup* grp = unshield_file_group_get(u, g);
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
            const char* fname = unshield_file_name(u, i);
            const int dirIdx = unshield_file_directory(u, i);
            const char* dname = (dirIdx >= 0) ? unshield_directory_name(u, dirIdx) : "";
            if ((fname == nullptr) || (fname[0] == 0))
            {
                continue;
            }

            std::string rel;
            if ((dname != nullptr) && (dname[0] != 0))
            {
                rel = dname;
                if (rel.back() != '\\' && rel.back() != '/')
                {
                    rel.push_back('/');
                }
            }
            rel += fname;
            std::ranges::replace(rel, '\\', '/');

            if (!IsBelowDataDir(rel))
            {
                continue;
            }
            if (HasParentComponent(rel))
            {
                LOGE("Skipping archive path that leaves the output folder: %s", rel.c_str());
                continue;
            }

            const std::string fullPath = std::string(outDir) + "/" + rel;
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
    for (const EmbeddedFile& e : kEmbeddedFiles)
    {
        remove(CabPath(cabDir, e.name).c_str());
    }
    rmdir(cabDir.c_str());

    LOGI("Extracted %d files into %s", extracted, outDir);
    if (extracted == 0)
    {
        return std::unexpected(UnpackError::NothingExtracted);
    }
    return extracted;
}
