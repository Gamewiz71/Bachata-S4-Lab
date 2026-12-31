// SPDX-FileCopyrightText: Copyright 2024 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <cstring>
#include <cstdlib>
#include <cerrno>
#include "core/libraries/kernel/kernel.h"
#include "core/libraries/kernel/time.h"
#include "common/assert.h"
#include "common/logging/log.h"
#include "core/libraries/error_codes.h"
#include "core/libraries/libs.h"
#include "libc_internal_str.h"

namespace Libraries::LibcInternal {

char* PS4_SYSV_ABI internal_strtok_r(char* str, const char* delimiters, char** state) {
    char* next = str ? str : *state;
    if (!next) {
        return nullptr;
    }
    next += std::strspn(next, delimiters);
    if (*next == '\0') {
        *state = next;
        return nullptr;
    }
    char* end = next + std::strcspn(next, delimiters);
    if (*end != '\0') {
        *end++ = '\0';
    }
    *state = end;
    return next;
}

char* PS4_SYSV_ABI internal_strtok(char* str, const char* delimiters) {
    // FEX executes each guest thread on its associated native thread.
    static thread_local char* state = nullptr;
    return internal_strtok_r(str, delimiters, &state);
}

s64 PS4_SYSV_ABI internal_time(s64* out) {
    Kernel::OrbisKernelTimespec ts{};
    if (Kernel::posix_clock_gettime(Kernel::ORBIS_CLOCK_REALTIME, &ts) != 0) {
        return -1;
    }
    const s64 seconds = ts.tv_sec;
    if (out) {
        *out = seconds;
    }
    return seconds;
}


// Case folding is explicitly ASCII/C-locale, not the host's locale.
static unsigned char FoldAscii(unsigned char value) {
    return value >= 'A' && value <= 'Z' ? value + ('a' - 'A') : value;
}

s32 PS4_SYSV_ABI internal_strcasecmp(const char* lhs, const char* rhs) {
    for (;; ++lhs, ++rhs) {
        const auto a = FoldAscii(*lhs);
        const auto b = FoldAscii(*rhs);
        if (a != b || a == 0) {
            return static_cast<s32>(a) - static_cast<s32>(b);
        }
    }
}

s32 PS4_SYSV_ABI internal_strncasecmp(const char* lhs, const char* rhs, size_t n) {
    for (; n != 0; --n, ++lhs, ++rhs) {
        const auto a = FoldAscii(*lhs);
        const auto b = FoldAscii(*rhs);
        if (a != b || a == 0) {
            return static_cast<s32>(a) - static_cast<s32>(b);
        }
    }
    return 0;
}


s64 PS4_SYSV_ABI internal_strtol(const char* src, char** end, int base) {
    if (base != 0 && (base < 2 || base > 36)) { Kernel::SetPosixErrno(EINVAL); return 0; }
    const int saved_errno = errno;
    errno = 0;
    const auto value = std::strtoll(src, end, base);
    const int conversion_error = errno;
    errno = saved_errno;
    if (conversion_error) Kernel::SetPosixErrno(conversion_error);
    return value;
}

u64 PS4_SYSV_ABI internal_strtoul(const char* src, char** end, int base) {
    if (base != 0 && (base < 2 || base > 36)) { Kernel::SetPosixErrno(EINVAL); return 0; }
    const int saved_errno = errno;
    errno = 0;
    const auto value = std::strtoull(src, end, base);
    const int conversion_error = errno;
    errno = saved_errno;
    if (conversion_error) Kernel::SetPosixErrno(conversion_error);
    return value;
}

s64 PS4_SYSV_ABI internal_strtoll(const char* src, char** end, int base) {
    if (base != 0 && (base < 2 || base > 36)) { Kernel::SetPosixErrno(EINVAL); return 0; }
    const int saved_errno = errno;
    errno = 0;
    const auto value = std::strtoll(src, end, base);
    const int conversion_error = errno;
    errno = saved_errno;
    if (conversion_error) Kernel::SetPosixErrno(conversion_error);
    return value;
}

u64 PS4_SYSV_ABI internal_strtoull(const char* src, char** end, int base) {
    if (base != 0 && (base < 2 || base > 36)) { Kernel::SetPosixErrno(EINVAL); return 0; }
    const int saved_errno = errno;
    errno = 0;
    const auto value = std::strtoull(src, end, base);
    const int conversion_error = errno;
    errno = saved_errno;
    if (conversion_error) Kernel::SetPosixErrno(conversion_error);
    return value;
}

double PS4_SYSV_ABI internal_strtod(const char* src, char** end) {
    const int saved_errno = errno;
    errno = 0;
    const auto value = std::strtod(src, end);
    const int conversion_error = errno;
    errno = saved_errno;
    if (conversion_error) Kernel::SetPosixErrno(conversion_error);
    return value;
}

double PS4_SYSV_ABI internal_atof(const char* src) {
    return internal_strtod(src, nullptr);
}

float PS4_SYSV_ABI internal_strtof(const char* src, char** end) {
    const int saved_errno = errno;
    errno = 0;
    const auto value = std::strtof(src, end);
    const int conversion_error = errno;
    errno = saved_errno;
    if (conversion_error) Kernel::SetPosixErrno(conversion_error);
    return value;
}


s32 PS4_SYSV_ABI internal_atoi(const char* s) { return static_cast<s32>(std::strtoll(s, nullptr, 10)); }
s64 PS4_SYSV_ABI internal_atol(const char* s) { return std::strtoll(s, nullptr, 10); }
s64 PS4_SYSV_ABI internal_atoll(const char* s) { return std::strtoll(s, nullptr, 10); }
s32 PS4_SYSV_ABI internal_abs(s32 x) { return std::abs(x); }
s64 PS4_SYSV_ABI internal_labs(s64 x) { return std::llabs(x); }
s64 PS4_SYSV_ABI internal_llabs(s64 x) { return std::llabs(x); }


// Deterministic C-locale classification, independent of host locale.
s32 PS4_SYSV_ABI internal_isdigit(s32 c) { return c >= '0' && c <= '9'; }
s32 PS4_SYSV_ABI internal_isupper(s32 c) { return c >= 'A' && c <= 'Z'; }
s32 PS4_SYSV_ABI internal_islower(s32 c) { return c >= 'a' && c <= 'z'; }
s32 PS4_SYSV_ABI internal_isalpha(s32 c) { return internal_isupper(c) || internal_islower(c); }
s32 PS4_SYSV_ABI internal_isalnum(s32 c) { return internal_isalpha(c) || internal_isdigit(c); }
s32 PS4_SYSV_ABI internal_isspace(s32 c) { return c == ' ' || (c >= 9 && c <= 13); }
s32 PS4_SYSV_ABI internal_isblank(s32 c) { return c == ' ' || c == 9; }
s32 PS4_SYSV_ABI internal_isxdigit(s32 c) { return internal_isdigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
s32 PS4_SYSV_ABI internal_iscntrl(s32 c) { return (c >= 0 && c < 32) || c == 127; }
s32 PS4_SYSV_ABI internal_isprint(s32 c) { return c >= 32 && c <= 126; }
s32 PS4_SYSV_ABI internal_isgraph(s32 c) { return c >= 33 && c <= 126; }
s32 PS4_SYSV_ABI internal_ispunct(s32 c) { return internal_isgraph(c) && !internal_isalnum(c); }
s32 PS4_SYSV_ABI internal_tolower(s32 c) { return internal_isupper(c) ? c + ('a' - 'A') : c; }
s32 PS4_SYSV_ABI internal_toupper(s32 c) { return internal_islower(c) ? c - ('a' - 'A') : c; }


const char* PS4_SYSV_ABI internal_strrchr(const char* src, int c) { return std::strrchr(src, c); }
const char* PS4_SYSV_ABI internal_strstr(const char* src, const char* needle) { return std::strstr(src, needle); }
size_t PS4_SYSV_ABI internal_strnlen(const char* src, size_t n) { return [&] { size_t i = 0; while (i < n && src[i]) ++i; return i; }(); }
size_t PS4_SYSV_ABI internal_strspn(const char* src, const char* accept) { return std::strspn(src, accept); }
size_t PS4_SYSV_ABI internal_strcspn(const char* src, const char* reject) { return std::strcspn(src, reject); }
const char* PS4_SYSV_ABI internal_strpbrk(const char* src, const char* accept) { return std::strpbrk(src, accept); }


s32 PS4_SYSV_ABI internal_strcpy_s(char* dest, size_t dest_size, const char* src) {
#ifdef _WIN64
    return strcpy_s(dest, dest_size, src);
#else
    std::strcpy(dest, src);
    return 0; // ALL OK
#endif
}

s32 PS4_SYSV_ABI internal_strcat_s(char* dest, size_t dest_size, const char* src) {
#ifdef _WIN64
    return strcat_s(dest, dest_size, src);
#else
    std::strcat(dest, src);
    return 0; // ALL OK
#endif
}

s32 PS4_SYSV_ABI internal_strcmp(const char* str1, const char* str2) {
    return std::strcmp(str1, str2);
}

s32 PS4_SYSV_ABI internal_strncmp(const char* str1, const char* str2, size_t num) {
    return std::strncmp(str1, str2, num);
}

char* PS4_SYSV_ABI internal_strcpy(char* dest, const char* src) {
    return std::strcpy(dest, src);
}

size_t PS4_SYSV_ABI internal_strlen(const char* str) {
    return std::strlen(str);
}

size_t PS4_SYSV_ABI internal_wcslen(const u16* str) {
    const u16* end = str;
    while (*end != 0) {
        ++end;
    }
    return static_cast<size_t>(end - str);
}

char* PS4_SYSV_ABI internal_strncpy(char* dest, const char* src, std::size_t count) {
    return std::strncpy(dest, src, count);
}

s32 PS4_SYSV_ABI internal_strncpy_s(char* dest, size_t destsz, const char* src, size_t count) {
#ifdef _WIN64
    return strncpy_s(dest, destsz, src, count);
#else
    std::strcpy(dest, src);
    return 0;
#endif
}

char* PS4_SYSV_ABI internal_strcat(char* dest, const char* src) {
    return std::strcat(dest, src);
}

const char* PS4_SYSV_ABI internal_strchr(const char* str, int c) {
    return std::strchr(str, c);
}

void RegisterlibSceLibcInternalStr(Core::Loader::SymbolsResolver* sym) {
    LIB_FUNCTION("oVkZ8W8-Q8A", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strtok);
    LIB_FUNCTION("enqPGLfmVNU", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strtok_r);
    LIB_FUNCTION("wLlFkwG9UcQ", "libSceLibcInternal", 1, "libSceLibcInternal", internal_time);
    LIB_FUNCTION("SRI6S9B+-a4", "libSceLibcInternal", 1, "libSceLibcInternal", internal_atof);
    LIB_FUNCTION("AV6ipCNa4Rw", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strcasecmp);
    LIB_FUNCTION("pXvbDfchu6k", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strncasecmp);
    LIB_FUNCTION("mXlxhmLNMPg", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strtol);
    LIB_FUNCTION("QxmSHBCuKTk", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strtoul);
    LIB_FUNCTION("VOBg+iNwB-4", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strtoll);
    LIB_FUNCTION("5OqszGpy7Mg", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strtoull);
    LIB_FUNCTION("2vDqwBlpF-o", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strtod);
    LIB_FUNCTION("xENtRue8dpI", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strtof);
    LIB_FUNCTION("fPxypibz2MY", "libSceLibcInternal", 1, "libSceLibcInternal", internal_atoi);
    LIB_FUNCTION("+my9jdHCMIQ", "libSceLibcInternal", 1, "libSceLibcInternal", internal_atol);
    LIB_FUNCTION("fLcU5G6Qrjs", "libSceLibcInternal", 1, "libSceLibcInternal", internal_atoll);
    LIB_FUNCTION("Ye20uNnlglA", "libSceLibcInternal", 1, "libSceLibcInternal", internal_abs);
    LIB_FUNCTION("xzZiQgReRGE", "libSceLibcInternal", 1, "libSceLibcInternal", internal_labs);
    LIB_FUNCTION("rHRr+131ATY", "libSceLibcInternal", 1, "libSceLibcInternal", internal_llabs);
    LIB_FUNCTION("JWBr5N8zyNE", "libSceLibcInternal", 1, "libSceLibcInternal", internal_isdigit);
    LIB_FUNCTION("GcFKlTJEMkI", "libSceLibcInternal", 1, "libSceLibcInternal", internal_isupper);
    LIB_FUNCTION("KqYTqtSfGos", "libSceLibcInternal", 1, "libSceLibcInternal", internal_islower);
    LIB_FUNCTION("+xU0WKT8mDc", "libSceLibcInternal", 1, "libSceLibcInternal", internal_isalpha);
    LIB_FUNCTION("4uJJNi+C9wk", "libSceLibcInternal", 1, "libSceLibcInternal", internal_isalnum);
    LIB_FUNCTION("wazw2x2m3DQ", "libSceLibcInternal", 1, "libSceLibcInternal", internal_isspace);
    LIB_FUNCTION("lhnrCOBiTGo", "libSceLibcInternal", 1, "libSceLibcInternal", internal_isblank);
    LIB_FUNCTION("srzSVSbKn7M", "libSceLibcInternal", 1, "libSceLibcInternal", internal_isxdigit);
    LIB_FUNCTION("akpGErA1zdg", "libSceLibcInternal", 1, "libSceLibcInternal", internal_iscntrl);
    LIB_FUNCTION("eGkOpTojJl4", "libSceLibcInternal", 1, "libSceLibcInternal", internal_isprint);
    LIB_FUNCTION("rrgxakQtvc0", "libSceLibcInternal", 1, "libSceLibcInternal", internal_isgraph);
    LIB_FUNCTION("I6Z-684E2C4", "libSceLibcInternal", 1, "libSceLibcInternal", internal_ispunct);
    LIB_FUNCTION("PqF+kHW-2WQ", "libSceLibcInternal", 1, "libSceLibcInternal", internal_tolower);
    LIB_FUNCTION("TYE4irxSmko", "libSceLibcInternal", 1, "libSceLibcInternal", internal_toupper);
    LIB_FUNCTION("9yDWMxEFdJU", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strrchr);
    LIB_FUNCTION("viiwFMaNamA", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strstr);
    LIB_FUNCTION("5jNubw4vlAA", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strnlen);
    LIB_FUNCTION("-kU6bB4M-+k", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strspn);
    LIB_FUNCTION("q0F6yS-rCms", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strcspn);
    LIB_FUNCTION("kDZvoVssCgQ", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strpbrk);
    LIB_FUNCTION("5Xa2ACNECdo", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strcpy_s);
    LIB_FUNCTION("K+gcnFFJKVc", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strcat_s);
    LIB_FUNCTION("Ovb2dSJOAuE", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strcmp);
    LIB_FUNCTION("aesyjrHVWy4", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strncmp);
    LIB_FUNCTION("j4ViWNHEgww", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strlen);
    LIB_FUNCTION("6sJWiWSRuqk", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strncpy);
    LIB_FUNCTION("YNzNkJzYqEg", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strncpy_s);
    LIB_FUNCTION("Ls4tzzhimqQ", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strcat);
    LIB_FUNCTION("ob5xAW4ln-0", "libSceLibcInternal", 1, "libSceLibcInternal", internal_strchr);
}

#ifdef SHADPS4_ENABLE_FEX_GUEST_CPU
void RegisterFexLibcStrAliases(Core::Loader::SymbolsResolver* sym) {
    LIB_FUNCTION("oVkZ8W8-Q8A", "libc", 1, "libc", internal_strtok);
    LIB_FUNCTION("enqPGLfmVNU", "libc", 1, "libc", internal_strtok_r);
    LIB_FUNCTION("wLlFkwG9UcQ", "libc", 1, "libc", internal_time);
    LIB_FUNCTION("SRI6S9B+-a4", "libc", 1, "libc", internal_atof);
    LIB_FUNCTION("AV6ipCNa4Rw", "libc", 1, "libc", internal_strcasecmp);
    LIB_FUNCTION("pXvbDfchu6k", "libc", 1, "libc", internal_strncasecmp);
    LIB_FUNCTION("aesyjrHVWy4", "libc", 1, "libc", internal_strncmp);
    LIB_FUNCTION("6sJWiWSRuqk", "libc", 1, "libc", internal_strncpy);
    LIB_FUNCTION("ob5xAW4ln-0", "libc", 1, "libc", internal_strchr);
    LIB_FUNCTION("mXlxhmLNMPg", "libc", 1, "libc", internal_strtol);
    LIB_FUNCTION("QxmSHBCuKTk", "libc", 1, "libc", internal_strtoul);
    LIB_FUNCTION("VOBg+iNwB-4", "libc", 1, "libc", internal_strtoll);
    LIB_FUNCTION("5OqszGpy7Mg", "libc", 1, "libc", internal_strtoull);
    LIB_FUNCTION("2vDqwBlpF-o", "libc", 1, "libc", internal_strtod);
    LIB_FUNCTION("xENtRue8dpI", "libc", 1, "libc", internal_strtof);
    LIB_FUNCTION("fPxypibz2MY", "libc", 1, "libc", internal_atoi);
    LIB_FUNCTION("+my9jdHCMIQ", "libc", 1, "libc", internal_atol);
    LIB_FUNCTION("fLcU5G6Qrjs", "libc", 1, "libc", internal_atoll);
    LIB_FUNCTION("Ye20uNnlglA", "libc", 1, "libc", internal_abs);
    LIB_FUNCTION("xzZiQgReRGE", "libc", 1, "libc", internal_labs);
    LIB_FUNCTION("rHRr+131ATY", "libc", 1, "libc", internal_llabs);
    LIB_FUNCTION("JWBr5N8zyNE", "libc", 1, "libc", internal_isdigit);
    LIB_FUNCTION("GcFKlTJEMkI", "libc", 1, "libc", internal_isupper);
    LIB_FUNCTION("KqYTqtSfGos", "libc", 1, "libc", internal_islower);
    LIB_FUNCTION("+xU0WKT8mDc", "libc", 1, "libc", internal_isalpha);
    LIB_FUNCTION("4uJJNi+C9wk", "libc", 1, "libc", internal_isalnum);
    LIB_FUNCTION("wazw2x2m3DQ", "libc", 1, "libc", internal_isspace);
    LIB_FUNCTION("lhnrCOBiTGo", "libc", 1, "libc", internal_isblank);
    LIB_FUNCTION("srzSVSbKn7M", "libc", 1, "libc", internal_isxdigit);
    LIB_FUNCTION("akpGErA1zdg", "libc", 1, "libc", internal_iscntrl);
    LIB_FUNCTION("eGkOpTojJl4", "libc", 1, "libc", internal_isprint);
    LIB_FUNCTION("rrgxakQtvc0", "libc", 1, "libc", internal_isgraph);
    LIB_FUNCTION("I6Z-684E2C4", "libc", 1, "libc", internal_ispunct);
    LIB_FUNCTION("PqF+kHW-2WQ", "libc", 1, "libc", internal_tolower);
    LIB_FUNCTION("TYE4irxSmko", "libc", 1, "libc", internal_toupper);
    LIB_FUNCTION("9yDWMxEFdJU", "libc", 1, "libc", internal_strrchr);
    LIB_FUNCTION("viiwFMaNamA", "libc", 1, "libc", internal_strstr);
    LIB_FUNCTION("5jNubw4vlAA", "libc", 1, "libc", internal_strnlen);
    LIB_FUNCTION("-kU6bB4M-+k", "libc", 1, "libc", internal_strspn);
    LIB_FUNCTION("q0F6yS-rCms", "libc", 1, "libc", internal_strcspn);
    LIB_FUNCTION("kDZvoVssCgQ", "libc", 1, "libc", internal_strpbrk);
    LIB_FUNCTION("kiZSXIWd9vg", "libc", 1, "libc", internal_strcpy);
    LIB_FUNCTION("Ls4tzzhimqQ", "libc", 1, "libc", internal_strcat);
    LIB_FUNCTION("j4ViWNHEgww", "libc", 1, "libc", internal_strlen);
    LIB_FUNCTION("WkkeywLJcgU", "libc", 1, "libc", internal_wcslen);
    LIB_FUNCTION("Ovb2dSJOAuE", "libc", 1, "libc", internal_strcmp);
}
#endif

} // namespace Libraries::LibcInternal
