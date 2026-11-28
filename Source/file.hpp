#pragma once

#include "Function.hpp"
#include <stdio.h>
#include <windows.h>

class File
{
  public:
    EXPORT static s32 __stdcall GetFileSize_4A6B10(FILE* Stream);

    EXPORT static bool __stdcall IsCdRomDrive_4A6BB0(char_type driveLetter);

    EXPORT static void __stdcall CheckReadOnlyFile_4A6BE0(const char_type* FileName, s32 expectedSize);
#ifdef GTA2_PORT_64BIT
    EXPORT static void* __stdcall ReadFileToBuffer_4A6C80(const char_type* FileName, u32* pAllocatedBufferSize);
    static inline void* __stdcall ReadFileToBuffer_4A6C80(const char_type* FileName, size_t* pAllocatedBufferSize)
    {
        u32 sz = 0;
        void* p = ReadFileToBuffer_4A6C80(FileName, &sz);
        if (pAllocatedBufferSize) *pAllocatedBufferSize = sz;
        return p;
    }
    EXPORT static size_t __stdcall ReadFileToFixedBuffer_4A6DB0(const char_type* FileName, void* pBuffer, u32* pMaxSize);
    static inline size_t __stdcall ReadFileToFixedBuffer_4A6DB0(const char_type* FileName, void* pBuffer, size_t* pMaxSize)
    {
        u32 sz = pMaxSize ? static_cast<u32>(*pMaxSize) : 0;
        size_t r = ReadFileToFixedBuffer_4A6DB0(FileName, pBuffer, &sz);
        if (pMaxSize) *pMaxSize = sz;
        return r;
    }
#else
    EXPORT static void* __stdcall ReadFileToBuffer_4A6C80(const char_type* FileName, size_t* pAllocatedBufferSize);
    EXPORT static size_t __stdcall ReadFileToFixedBuffer_4A6DB0(const char_type* FileName, void* pBuffer, size_t* pMaxSize);
#endif

    EXPORT static size_t __stdcall Read_4A6D90(void* Buffer, size_t ElementSize, size_t ElementCount, FILE* Stream);

#ifdef GTA2_PORT_64BIT
    EXPORT static void __stdcall WriteBufferToFile_4A6E80(const char_type* FileName, void* Buffer, u32* pBufferSize);
    static inline void __stdcall WriteBufferToFile_4A6E80(const char_type* FileName, void* Buffer, size_t* pBufferSize)
    {
        u32 sz = pBufferSize ? static_cast<u32>(*pBufferSize) : 0;
        WriteBufferToFile_4A6E80(FileName, Buffer, &sz);
    }
#else
    EXPORT static void __stdcall WriteBufferToFile_4A6E80(const char_type* FileName, void* Buffer, size_t* pBufferSize);
#endif

    EXPORT static size_t __stdcall Write_4A6F30(void* Buffer, size_t ElementSize, size_t ElementCount, FILE* Stream);

#ifdef GTA2_PORT_64BIT
    EXPORT static void __stdcall AppendBufferToFile_4A6F50(const char_type* FileName, void* Buffer, u32* pBufferSize);
    static inline void __stdcall AppendBufferToFile_4A6F50(const char_type* FileName, void* Buffer, size_t* pBufferSize)
    {
        u32 sz = pBufferSize ? static_cast<u32>(*pBufferSize) : 0;
        AppendBufferToFile_4A6F50(FileName, Buffer, &sz);
    }
#else
    EXPORT static void __stdcall AppendBufferToFile_4A6F50(const char_type* FileName, void* Buffer, size_t* pBufferSize);
#endif

    EXPORT static void __stdcall CreateFile_4A7000(const char_type* FileName);

    EXPORT static void __stdcall Global_Open_4A7060(const char_type* FileName);

    EXPORT static void __stdcall Global_Close_4A70C0();

    EXPORT static void __stdcall Global_Close_UnChecked_4A7110();

    EXPORT static void __stdcall Global_Seek_4A7140(u32* pOffset);
#ifdef GTA2_PORT_64BIT
    static inline void __stdcall Global_Seek_4A7140(size_t* pOffset)
    {
        u32 o = pOffset ? static_cast<u32>(*pOffset) : 0;
        Global_Seek_4A7140(&o);
    }
#endif

    EXPORT static void __stdcall File_Error_4A7190(s32 Code, s32 arg1, s32 arg2);

    EXPORT static void __stdcall Global_Read_4A71C0(void* pBuffer, const u32& bufferSize);

    EXPORT static bool __stdcall Global_Read_4A7210(void* Buffer, u32* pSize);
#ifdef GTA2_PORT_64BIT
    static inline bool __stdcall Global_Read_4A7210(void* Buffer, size_t* pSize)
    {
        u32 s = pSize ? static_cast<u32>(*pSize) : 0;
        bool r = Global_Read_4A7210(Buffer, &s);
        if (pSize) *pSize = s;
        return r;
    }
#endif

    EXPORT static size_t __stdcall Global_ReadRemainder_4A7250(void* Buffer, u32* pMaxFileSize);
#ifdef GTA2_PORT_64BIT
    static inline size_t __stdcall Global_ReadRemainder_4A7250(void* Buffer, size_t* pMaxFileSize)
    {
        u32 s = pMaxFileSize ? static_cast<u32>(*pMaxFileSize) : 0;
        size_t r = Global_ReadRemainder_4A7250(Buffer, &s);
        if (pMaxFileSize) *pMaxFileSize = s;
        return r;
    }
#endif

    EXPORT static char_type __stdcall SkipWhitespace_4A7340(FILE* Stream);
};

// Copy protection: a file of the game CD with its expected size
struct CdCheckFile
{
    char_type field_0_name[128];
    u32 field_80_size;
};
GTA2_ASSERT_SIZEOF_ALWAYS(CdCheckFile, 0x84);

EXTERN_GLOBAL(u16, gCdCheckFileCount_6252E0);
EXTERN_GLOBAL_ARRAY(CdCheckFile, gCdCheckFiles_6252E8, 22);
