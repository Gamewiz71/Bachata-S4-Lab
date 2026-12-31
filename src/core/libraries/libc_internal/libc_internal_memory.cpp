// SPDX-FileCopyrightText: Copyright 2024 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <cstring>

#include "common/assert.h"
#include "core/libraries/error_codes.h"
#include "core/libraries/libs.h"
#include "libc_internal_memory.h"
#include "mspace.h"

namespace Libraries::LibcInternal {

s32 PS4_SYSV_ABI internal_bcmp(const void* lhs, const void* rhs, size_t count) {
    return std::memcmp(lhs, rhs, count) != 0;
}

// PS4 libc uses 16-bit wide characters (as in internal_wcslen).
// Do not use host wchar_t, which is 32 bits on Linux/Android.
s32 PS4_SYSV_ABI internal_wmemcmp(const u16* lhs, const u16* rhs, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (lhs[i] != rhs[i]) {
            return lhs[i] < rhs[i] ? -1 : 1;
        }
    }
    return 0;
}

u16* PS4_SYSV_ABI internal_wmemcpy(u16* dest, const u16* src, size_t count) {
    if (count != 0) {
        std::memcpy(dest, src, count * sizeof(u16));
    }
    return dest;
}

u16* PS4_SYSV_ABI internal_wmemmove(u16* dest, const u16* src, size_t count) {
    if (count != 0) {
        std::memmove(dest, src, count * sizeof(u16));
    }
    return dest;
}

u16* PS4_SYSV_ABI internal_wmemset(u16* dest, u16 value, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        dest[i] = value;
    }
    return dest;
}


void* PS4_SYSV_ABI internal_memmove(void* dest, const void* src, size_t n) { return std::memmove(dest, src, n); }
const void* PS4_SYSV_ABI internal_memchr(const void* src, int c, size_t n) { return std::memchr(src, c, n); }


void* PS4_SYSV_ABI internal_memset(void* s, int c, size_t n) {
    return std::memset(s, c, n);
}

void* PS4_SYSV_ABI internal_memcpy(void* dest, const void* src, size_t n) {
    return std::memcpy(dest, src, n);
}

s32 PS4_SYSV_ABI internal_memcpy_s(void* dest, size_t destsz, const void* src, size_t count) {
#ifdef _WIN64
    return memcpy_s(dest, destsz, src, count);
#else
    std::memcpy(dest, src, count);
    return 0; // ALL OK
#endif
}

s32 PS4_SYSV_ABI internal_memcmp(const void* s1, const void* s2, size_t n) {
    return std::memcmp(s1, s2, n);
}

void* PS4_SYSV_ABI internal_sceLibcMspaceCreate(const char* name, void* base, size_t capacity,
                                                u32 flags) {
    return MspaceCreate(name, base, capacity, flags);
}

s32 PS4_SYSV_ABI internal_sceLibcMspaceDestroy(void* handle) {
    return MspaceDestroy(handle);
}

void* PS4_SYSV_ABI internal_sceLibcMspaceMalloc(void* handle, size_t size) {
    return MspaceMalloc(handle, size);
}

s32 PS4_SYSV_ABI internal_sceLibcMspaceFree(void* handle, void* pointer) {
    return MspaceFree(handle, pointer);
}

void* PS4_SYSV_ABI internal_sceLibcMspaceCalloc(void* handle, size_t count, size_t size) {
    return MspaceCalloc(handle, count, size);
}

void* PS4_SYSV_ABI internal_sceLibcMspaceRealloc(void* handle, void* pointer, size_t size) {
    return MspaceRealloc(handle, pointer, size);
}

void* PS4_SYSV_ABI internal_sceLibcMspaceMemalign(void* handle, size_t alignment, size_t size) {
    return MspaceMemalign(handle, alignment, size);
}

size_t PS4_SYSV_ABI internal_sceLibcMspaceMallocUsableSize(void* pointer) {
    return MspaceMallocUsableSize(pointer);
}

#ifdef SHADPS4_ENABLE_FEX_GUEST_CPU
void RegisterFexLibcMemoryAliases(Core::Loader::SymbolsResolver* sym) {
    LIB_FUNCTION("5TjaJwkLWxE", "libc", 1, "libc", internal_bcmp);
    LIB_FUNCTION("QJ5xVfKkni0", "libc", 1, "libc", internal_wmemcmp);
    LIB_FUNCTION("fL3O02ypZFE", "libc", 1, "libc", internal_wmemcpy);
    LIB_FUNCTION("Noj9PsJrsa8", "libc", 1, "libc", internal_wmemmove);
    LIB_FUNCTION("Al8MZJh-4hM", "libc", 1, "libc", internal_wmemset);
    LIB_FUNCTION("+P6FRGH4LfA", "libc", 1, "libc", internal_memmove);
    LIB_FUNCTION("8u8lPzUEq+U", "libc", 1, "libc", internal_memchr);
    LIB_FUNCTION("Q3VBxCXhUHs", "libc", 1, "libc", internal_memcpy);
    LIB_FUNCTION("8zTFvBIAIN8", "libc", 1, "libc", internal_memset);
    LIB_FUNCTION("DfivPArhucg", "libc", 1, "libc", internal_memcmp);
}
#endif

void RegisterlibSceLibcInternalMemory(Core::Loader::SymbolsResolver* sym) {
    LIB_FUNCTION("5TjaJwkLWxE", "libSceLibcInternal", 1, "libSceLibcInternal", internal_bcmp);
    LIB_FUNCTION("QJ5xVfKkni0", "libSceLibcInternal", 1, "libSceLibcInternal", internal_wmemcmp);
    LIB_FUNCTION("fL3O02ypZFE", "libSceLibcInternal", 1, "libSceLibcInternal", internal_wmemcpy);
    LIB_FUNCTION("Noj9PsJrsa8", "libSceLibcInternal", 1, "libSceLibcInternal", internal_wmemmove);
    LIB_FUNCTION("Al8MZJh-4hM", "libSceLibcInternal", 1, "libSceLibcInternal", internal_wmemset);
    LIB_FUNCTION("+P6FRGH4LfA", "libSceLibcInternal", 1, "libSceLibcInternal", internal_memmove);
    LIB_FUNCTION("8u8lPzUEq+U", "libSceLibcInternal", 1, "libSceLibcInternal", internal_memchr);

    LIB_FUNCTION("NFLs+dRJGNg", "libSceLibcInternal", 1, "libSceLibcInternal", internal_memcpy_s);
    LIB_FUNCTION("Q3VBxCXhUHs", "libSceLibcInternal", 1, "libSceLibcInternal", internal_memcpy);
    LIB_FUNCTION("8zTFvBIAIN8", "libSceLibcInternal", 1, "libSceLibcInternal", internal_memset);
    LIB_FUNCTION("DfivPArhucg", "libSceLibcInternal", 1, "libSceLibcInternal", internal_memcmp);
    LIB_FUNCTION("-hn1tcVHq5Q", "libSceLibcInternal", 1, "libSceLibcInternal", internal_sceLibcMspaceCreate);
    LIB_FUNCTION("W6SiVSiCDtI", "libSceLibcInternal", 1, "libSceLibcInternal", internal_sceLibcMspaceDestroy);
    LIB_FUNCTION("OJjm-QOIHlI", "libSceLibcInternal", 1, "libSceLibcInternal", internal_sceLibcMspaceMalloc);
    LIB_FUNCTION("Vla-Z+eXlxo", "libSceLibcInternal", 1, "libSceLibcInternal", internal_sceLibcMspaceFree);
    LIB_FUNCTION("LYo3GhIlB38", "libSceLibcInternal", 1, "libSceLibcInternal", internal_sceLibcMspaceCalloc);
    LIB_FUNCTION("gigoVHZvVPE", "libSceLibcInternal", 1, "libSceLibcInternal", internal_sceLibcMspaceRealloc);
    LIB_FUNCTION("iF1iQHzxBJU", "libSceLibcInternal", 1, "libSceLibcInternal", internal_sceLibcMspaceMemalign);
    LIB_FUNCTION("fEoW6BJsPt4", "libSceLibcInternal", 1, "libSceLibcInternal", internal_sceLibcMspaceMallocUsableSize);
}

} // namespace Libraries::LibcInternal
