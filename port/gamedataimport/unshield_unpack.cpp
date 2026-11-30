// Native InstallShield SFX unpacker for GTA2 Rockstar Classics installer.
#include "gamedataimport/unshield_unpack.h"

#include <algorithm>
#include <android/log.h>
#include <cstdint>
#include <cstdio>
#ifdef fopen
#undef fopen
#endif
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

extern "C" {
#include "libunshield.h"
}

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GTA2_UNPACK", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_UNPACK", __VA_ARGS__)

namespace {

void mkdirs(const std::string& path) {
    for (size_t i = 1; i < path.size(); ++i) {
        if (path[i] == '/') {
            std::string sub = path.substr(0, i);
            mkdir(sub.c_str(), 0775);
        }
    }
    mkdir(path.c_str(), 0775);
}

bool sliceFile(FILE* src, long offset, size_t length, const std::string& dstPath) {
    if (fseek(src, offset, SEEK_SET) != 0) return false;
    FILE* dst = fopen(dstPath.c_str(), "wb");
    if (!dst) return false;
    std::vector<uint8_t> buf(256 * 1024);
    size_t remaining = length;
    while (remaining > 0) {
        size_t chunk = remaining < buf.size() ? remaining : buf.size();
        size_t rd = fread(buf.data(), 1, chunk, src);
        if (rd == 0) {
            fclose(dst);
            return false;
        }
        if (fwrite(buf.data(), 1, rd, dst) != rd) {
            fclose(dst);
            return false;
        }
        remaining -= rd;
    }
    fclose(dst);
    return true;
}

bool eqIgnoreCase(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (*a + 32) : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (*b + 32) : *b;
        if (ca != cb) return false;
        ++a;
        ++b;
    }
    return *a == 0 && *b == 0;
}

} // namespace

std::expected<int, PortGameDataImport::UnpackError> PortGameDataImport::UnpackInstaller(const char* exePath,
                                                                                        const char* outDir) {
    GTA2_ASSERT(exePath && outDir, "installer or output path missing");

    FILE* f = fopen(exePath, "rb");
    if (!f) {
        LOGE("Failed to open installer: %s", exePath);
        return std::unexpected(UnpackError::InstallerUnreadable);
    }

    std::string cabDir = std::string(outDir) + "/.cabs_tmp";
    mkdirs(cabDir);

    std::string hdrPath = cabDir + "/data1.hdr";
    std::string cab1Path = cabDir + "/data1.cab";
    std::string cab2Path = cabDir + "/data2.cab";

    // Official Rockstar Classics GTA2.exe InstallShield SFX offsets
    bool ok = sliceFile(f, 0xee96e, 71292, hdrPath) &&
              sliceFile(f, 0x604aa, 582812, cab1Path) &&
              sliceFile(f, 0x100016, 359762427, cab2Path);
    fclose(f);
    if (!ok) {
        LOGE("Failed to slice InstallShield CABs from %s", exePath);
        return std::unexpected(UnpackError::CabinetsTruncated);
    }

    Unshield* u = unshield_open(cab1Path.c_str());
    if (!u) {
        LOGE("unshield_open failed on %s", cab1Path.c_str());
        return std::unexpected(UnpackError::ArchiveUnreadable);
    }

    int groupCount = unshield_file_group_count(u);
    int extracted = 0;

    for (int g = 0; g < groupCount; ++g) {
        UnshieldFileGroup* grp = unshield_file_group_get(u, g);
        if (!grp) continue;
        if (!eqIgnoreCase(grp->name, "App Executables") && !eqIgnoreCase(grp->name, "App_Executables")) {
            continue;
        }
        for (int i = grp->first_file; i <= grp->last_file; ++i) {
            if (!unshield_file_is_valid(u, i)) continue;
            const char* fname = unshield_file_name(u, i);
            int dirIdx = unshield_file_directory(u, i);
            const char* dname = (dirIdx >= 0) ? unshield_directory_name(u, dirIdx) : "";
            if (!fname || !fname[0]) continue;

            std::string rel;
            if (dname && dname[0]) {
                rel = dname;
                if (rel.back() != '\\' && rel.back() != '/') rel.push_back('/');
            }
            rel += fname;
            std::ranges::replace(rel, '\\', '/');

            if (!IsBelowDataDir(rel)) {
                continue;
            }
            if (HasParentComponent(rel)) {
                LOGE("Skipping archive path that leaves the output folder: %s", rel.c_str());
                continue;
            }

            std::string fullPath = std::string(outDir) + "/" + rel;
            size_t slash = fullPath.rfind('/');
            if (slash != std::string::npos) {
                mkdirs(fullPath.substr(0, slash));
            }
            if (unshield_file_save(u, static_cast<int>(i), fullPath.c_str())) {
                ++extracted;
            }
        }
    }

    unshield_close(u);
    remove(hdrPath.c_str());
    remove(cab1Path.c_str());
    remove(cab2Path.c_str());
    rmdir(cabDir.c_str());

    LOGI("Extracted %d files into %s", extracted, outDir);
    if (extracted == 0) {
        return std::unexpected(UnpackError::NothingExtracted);
    }
    return extracted;
}
