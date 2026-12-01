#ifndef __unshield_h__
#define __unshield_h__

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef NDEBUG
#undef NDEBUG
#include <assert.h>
#define UNSHIELD_ASSERT(x) assert(x)
#define NDEBUG
#else
#include <assert.h>
#define UNSHIELD_ASSERT(x) assert(x)
#endif

#ifdef __cplusplus
extern "C" {
#endif

#include "libunshield_export.h"

typedef struct _Unshield Unshield;

/*
   Logging
 */

#define UNSHIELD_LOG_LEVEL_ERROR     1
#define UNSHIELD_LOG_LEVEL_WARNING   2
#define UNSHIELD_LOG_LEVEL_TRACE     3

/*
   Open/close functions
 */

UNSHIELD_API Unshield* unshield_open(const char* filename);
UNSHIELD_API void unshield_close(Unshield* unshield);

/*
   File group functions
 */

typedef struct
{
  const char* name;
  int first_file;
  int last_file;
} UnshieldFileGroup;

UNSHIELD_API int                 unshield_file_group_count (Unshield* unshield);
UNSHIELD_API UnshieldFileGroup*  unshield_file_group_get   (Unshield* unshield, int index);

/*
   Directory functions
 */

UNSHIELD_API int         unshield_directory_count    (Unshield* unshield);
UNSHIELD_API const char* unshield_directory_name     (Unshield* unshield, int index);

/*
   File functions
 */

#define UNSHIELD_FILE_SPLIT       1U  /**< File spans multiple cabinet volumes. */
#define UNSHIELD_FILE_OBFUSCATED  2U  /**< File data is obfuscated. */
#define UNSHIELD_FILE_COMPRESSED  4U  /**< File data is compressed. */
#define UNSHIELD_FILE_INVALID     8U  /**< File entry is invalid. */

UNSHIELD_API int         unshield_file_count         (Unshield* unshield);
UNSHIELD_API const char* unshield_file_name          (Unshield* unshield, int index);
UNSHIELD_API bool        unshield_file_is_valid      (Unshield* unshield, int index);
UNSHIELD_API bool        unshield_file_save          (Unshield* unshield, int index, const char* filename);
UNSHIELD_API int         unshield_file_directory     (Unshield* unshield, int index);

#ifdef __cplusplus
}
#endif

#endif

