/* Forced into the reg2client library's sources (app/src/main/cpp/CMakeLists.txt): its files open as the game's do,
 * "data\\wil-multi.gmp" under the game's folder (reG2's compat layer does the same for it). */
#pragma once
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif
FILE* gta2_fopen(const char* path, const char* mode);
int gta2_remove(const char* path);
#ifdef __cplusplus
}
#endif

#define fopen gta2_fopen
#define remove gta2_remove
