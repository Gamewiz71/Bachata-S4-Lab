// SPDX-FileCopyrightText: Copyright 2024 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <cmath>
#include "common/assert.h"
#include "common/logging/log.h"
#include "core/libraries/error_codes.h"
#include "core/libraries/libs.h"

namespace Libraries::LibcInternal {

double PS4_SYSV_ABI internal_sin(double x) {
    return std::sin(x);
}

float PS4_SYSV_ABI internal_sinf(float x) {
    return sinf(x);
}

double PS4_SYSV_ABI internal_cos(double x) {
    return std::cos(x);
}

float PS4_SYSV_ABI internal_cosf(float x) {
    return cosf(x);
}

void PS4_SYSV_ABI internal_sincos(double x, double* sinp, double* cosp) {
    *sinp = std::sin(x);
    *cosp = std::cos(x);
}

void PS4_SYSV_ABI internal_sincosf(float x, float* sinp, float* cosp) {
    *sinp = sinf(x);
    *cosp = cosf(x);
}

double PS4_SYSV_ABI internal_tan(double x) {
    return std::tan(x);
}

float PS4_SYSV_ABI internal_tanf(float x) {
    return tanf(x);
}

double PS4_SYSV_ABI internal_asin(double x) {
    return std::asin(x);
}

float PS4_SYSV_ABI internal_asinf(float x) {
    return asinf(x);
}

double PS4_SYSV_ABI internal_acos(double x) {
    return std::acos(x);
}

float PS4_SYSV_ABI internal_acosf(float x) {
    return acosf(x);
}

double PS4_SYSV_ABI internal_atan(double x) {
    return std::atan(x);
}

float PS4_SYSV_ABI internal_atanf(float x) {
    return atanf(x);
}

double PS4_SYSV_ABI internal_atan2(double y, double x) {
    return std::atan2(y, x);
}

float PS4_SYSV_ABI internal_atan2f(float y, float x) {
    return atan2f(y, x);
}

double PS4_SYSV_ABI internal_exp(double x) {
    return std::exp(x);
}

float PS4_SYSV_ABI internal_expf(float x) {
    return expf(x);
}

double PS4_SYSV_ABI internal_exp2(double x) {
    return std::exp2(x);
}

float PS4_SYSV_ABI internal_exp2f(float x) {
    return std::exp2f(x);
}

double PS4_SYSV_ABI internal_pow(double x, double y) {
    return std::pow(x, y);
}

float PS4_SYSV_ABI internal_powf(float x, float y) {
    return powf(x, y);
}

double PS4_SYSV_ABI internal_log(double x) {
    return std::log(x);
}

float PS4_SYSV_ABI internal_logf(float x) {
    return logf(x);
}

double PS4_SYSV_ABI internal_log10(double x) {
    return std::log10(x);
}

float PS4_SYSV_ABI internal_log10f(float x) {
    return log10f(x);
}

double PS4_SYSV_ABI internal_sqrt(double x) { return std::sqrt(x); }
float PS4_SYSV_ABI internal_sqrtf(float x) { return std::sqrt(x); }
double PS4_SYSV_ABI internal_floor(double x) { return std::floor(x); }
float PS4_SYSV_ABI internal_floorf(float x) { return std::floor(x); }
double PS4_SYSV_ABI internal_ceil(double x) { return std::ceil(x); }
float PS4_SYSV_ABI internal_ceilf(float x) { return std::ceil(x); }
double PS4_SYSV_ABI internal_round(double x) { return std::round(x); }
float PS4_SYSV_ABI internal_roundf(float x) { return std::round(x); }
double PS4_SYSV_ABI internal_fabs(double x) { return std::fabs(x); }
float PS4_SYSV_ABI internal_fabsf(float x) { return std::fabs(x); }
double PS4_SYSV_ABI internal_fmod(double x, double y) { return std::fmod(x, y); }
float PS4_SYSV_ABI internal_fmodf(float x, float y) { return std::fmod(x, y); }
double PS4_SYSV_ABI internal_trunc(double x) { return std::trunc(x); }
float PS4_SYSV_ABI internal_truncf(float x) { return std::trunc(x); }
double PS4_SYSV_ABI internal_log2(double x) { return std::log2(x); }
float PS4_SYSV_ABI internal_log2f(float x) { return std::log2(x); }
double PS4_SYSV_ABI internal_hypot(double x, double y) { return std::hypot(x, y); }
float PS4_SYSV_ABI internal_hypotf(float x, float y) { return std::hypot(x, y); }

#ifdef SHADPS4_ENABLE_FEX_GUEST_CPU
float PS4_SYSV_ABI fex_libc_fsin(float arg, u32 m, s32 n) {
    ASSERT(n == 0);
    return m != 0 ? cosf(arg) : sinf(arg);
}

void RegisterFexLibcMathAliases(Core::Loader::SymbolsResolver* sym) {
    LIB_FUNCTION("H8ya2H00jbI", "libc", 1, "libc", internal_sin);
    LIB_FUNCTION("Q4rRL34CEeE", "libc", 1, "libc", internal_sinf);
    LIB_FUNCTION("2WE3BTYVwKM", "libc", 1, "libc", internal_cos);
    LIB_FUNCTION("-P6FNMzk2Kc", "libc", 1, "libc", internal_cosf);
    LIB_FUNCTION("jMB7EFyu30Y", "libc", 1, "libc", internal_sincos);
    LIB_FUNCTION("pztV4AF18iI", "libc", 1, "libc", internal_sincosf);
    LIB_FUNCTION("T7uyNqP7vQA", "libc", 1, "libc", internal_tan);
    LIB_FUNCTION("7Ly52zaL44Q", "libc", 1, "libc", internal_asin);
    LIB_FUNCTION("JBcgYuW8lPU", "libc", 1, "libc", internal_acos);
    LIB_FUNCTION("OXmauLdQ8kY", "libc", 1, "libc", internal_atan);
    LIB_FUNCTION("weDug8QD-lE", "libc", 1, "libc", internal_atanf);
    LIB_FUNCTION("HUbZmOnT-Dg", "libc", 1, "libc", internal_atan2);
    LIB_FUNCTION("NVadfnzQhHQ", "libc", 1, "libc", internal_exp);
    LIB_FUNCTION("8zsu04XNsZ4", "libc", 1, "libc", internal_expf);
    LIB_FUNCTION("dnaeGXbjP6E", "libc", 1, "libc", internal_exp2);
    LIB_FUNCTION("wuAQt-j+p4o", "libc", 1, "libc", internal_exp2f);
    LIB_FUNCTION("9LCjpWyQ5Zc", "libc", 1, "libc", internal_pow);
    LIB_FUNCTION("1D0H2KNjshE", "libc", 1, "libc", internal_powf);
    LIB_FUNCTION("rtV7-jWC6Yg", "libc", 1, "libc", internal_log);
    LIB_FUNCTION("RQXLbdT2lc4", "libc", 1, "libc", internal_logf);
    LIB_FUNCTION("WuMbPBKN1TU", "libc", 1, "libc", internal_log10);
    LIB_FUNCTION("lhpd6Wk6ccs", "libc", 1, "libc", internal_log10f);
    LIB_FUNCTION("MXRNWnosNlM", "libc", 1, "libc", internal_sqrt);
    LIB_FUNCTION("Q+xU11-h0xQ", "libc", 1, "libc", internal_sqrtf);
    LIB_FUNCTION("mpcTgMzhUY8", "libc", 1, "libc", internal_floor);
    LIB_FUNCTION("mKhVDmYciWA", "libc", 1, "libc", internal_floorf);
    LIB_FUNCTION("gacfOmO8hNs", "libc", 1, "libc", internal_ceil);
    LIB_FUNCTION("GAUuLKGhsCw", "libc", 1, "libc", internal_ceilf);
    LIB_FUNCTION("nlaojL9hDtA", "libc", 1, "libc", internal_round);
    LIB_FUNCTION("DDHG1a6+3q0", "libc", 1, "libc", internal_roundf);
    LIB_FUNCTION("388LcMWHRCA", "libc", 1, "libc", internal_fabs);
    LIB_FUNCTION("fmT2cjPoWBs", "libc", 1, "libc", internal_fabsf);
    LIB_FUNCTION("pKwslsMUmSk", "libc", 1, "libc", internal_fmod);
    LIB_FUNCTION("88Vv-AzHVj8", "libc", 1, "libc", internal_fmodf);
    LIB_FUNCTION("a4gLGspPEDM", "libc", 1, "libc", internal_trunc);
    LIB_FUNCTION("Vo8rvWtZw3g", "libc", 1, "libc", internal_truncf);
    LIB_FUNCTION("Y5DhuDKGlnQ", "libc", 1, "libc", internal_log2);
    LIB_FUNCTION("hsi9drzHR2k", "libc", 1, "libc", internal_log2f);
    LIB_FUNCTION("YFoOw5GkkK0", "libc", 1, "libc", internal_hypot);
    LIB_FUNCTION("iz2shAGFIxc", "libc", 1, "libc", internal_hypotf);
    LIB_FUNCTION("ZtjspkJQ+vw", "libc", 1, "libc", fex_libc_fsin);
    LIB_FUNCTION("ZE6RNL+eLbk", "libc", 1, "libc", internal_tanf);
    LIB_FUNCTION("GZWjF-YIFFk", "libc", 1, "libc", internal_asinf);
    LIB_FUNCTION("QI-x0SL8jhw", "libc", 1, "libc", internal_acosf);
    LIB_FUNCTION("EH-x713A99c", "libc", 1, "libc", internal_atan2f);
}
#endif

void RegisterlibSceLibcInternalMath(Core::Loader::SymbolsResolver* sym) {
    LIB_FUNCTION("MXRNWnosNlM", "libSceLibcInternal", 1, "libSceLibcInternal", internal_sqrt);
    LIB_FUNCTION("Q+xU11-h0xQ", "libSceLibcInternal", 1, "libSceLibcInternal", internal_sqrtf);
    LIB_FUNCTION("mpcTgMzhUY8", "libSceLibcInternal", 1, "libSceLibcInternal", internal_floor);
    LIB_FUNCTION("mKhVDmYciWA", "libSceLibcInternal", 1, "libSceLibcInternal", internal_floorf);
    LIB_FUNCTION("gacfOmO8hNs", "libSceLibcInternal", 1, "libSceLibcInternal", internal_ceil);
    LIB_FUNCTION("GAUuLKGhsCw", "libSceLibcInternal", 1, "libSceLibcInternal", internal_ceilf);
    LIB_FUNCTION("nlaojL9hDtA", "libSceLibcInternal", 1, "libSceLibcInternal", internal_round);
    LIB_FUNCTION("DDHG1a6+3q0", "libSceLibcInternal", 1, "libSceLibcInternal", internal_roundf);
    LIB_FUNCTION("388LcMWHRCA", "libSceLibcInternal", 1, "libSceLibcInternal", internal_fabs);
    LIB_FUNCTION("fmT2cjPoWBs", "libSceLibcInternal", 1, "libSceLibcInternal", internal_fabsf);
    LIB_FUNCTION("pKwslsMUmSk", "libSceLibcInternal", 1, "libSceLibcInternal", internal_fmod);
    LIB_FUNCTION("88Vv-AzHVj8", "libSceLibcInternal", 1, "libSceLibcInternal", internal_fmodf);
    LIB_FUNCTION("a4gLGspPEDM", "libSceLibcInternal", 1, "libSceLibcInternal", internal_trunc);
    LIB_FUNCTION("Vo8rvWtZw3g", "libSceLibcInternal", 1, "libSceLibcInternal", internal_truncf);
    LIB_FUNCTION("Y5DhuDKGlnQ", "libSceLibcInternal", 1, "libSceLibcInternal", internal_log2);
    LIB_FUNCTION("hsi9drzHR2k", "libSceLibcInternal", 1, "libSceLibcInternal", internal_log2f);
    LIB_FUNCTION("YFoOw5GkkK0", "libSceLibcInternal", 1, "libSceLibcInternal", internal_hypot);
    LIB_FUNCTION("iz2shAGFIxc", "libSceLibcInternal", 1, "libSceLibcInternal", internal_hypotf);
    LIB_FUNCTION("H8ya2H00jbI", "libSceLibcInternal", 1, "libSceLibcInternal", internal_sin);
    LIB_FUNCTION("Q4rRL34CEeE", "libSceLibcInternal", 1, "libSceLibcInternal", internal_sinf);
    LIB_FUNCTION("2WE3BTYVwKM", "libSceLibcInternal", 1, "libSceLibcInternal", internal_cos);
    LIB_FUNCTION("-P6FNMzk2Kc", "libSceLibcInternal", 1, "libSceLibcInternal", internal_cosf);
    LIB_FUNCTION("jMB7EFyu30Y", "libSceLibcInternal", 1, "libSceLibcInternal", internal_sincos);
    LIB_FUNCTION("pztV4AF18iI", "libSceLibcInternal", 1, "libSceLibcInternal", internal_sincosf);
    LIB_FUNCTION("T7uyNqP7vQA", "libSceLibcInternal", 1, "libSceLibcInternal", internal_tan);
    LIB_FUNCTION("ZE6RNL+eLbk", "libSceLibcInternal", 1, "libSceLibcInternal", internal_tanf);
    LIB_FUNCTION("7Ly52zaL44Q", "libSceLibcInternal", 1, "libSceLibcInternal", internal_asin);
    LIB_FUNCTION("GZWjF-YIFFk", "libSceLibcInternal", 1, "libSceLibcInternal", internal_asinf);
    LIB_FUNCTION("JBcgYuW8lPU", "libSceLibcInternal", 1, "libSceLibcInternal", internal_acos);
    LIB_FUNCTION("QI-x0SL8jhw", "libSceLibcInternal", 1, "libSceLibcInternal", internal_acosf);
    LIB_FUNCTION("OXmauLdQ8kY", "libSceLibcInternal", 1, "libSceLibcInternal", internal_atan);
    LIB_FUNCTION("weDug8QD-lE", "libSceLibcInternal", 1, "libSceLibcInternal", internal_atanf);
    LIB_FUNCTION("HUbZmOnT-Dg", "libSceLibcInternal", 1, "libSceLibcInternal", internal_atan2);
    LIB_FUNCTION("EH-x713A99c", "libSceLibcInternal", 1, "libSceLibcInternal", internal_atan2f);
    LIB_FUNCTION("NVadfnzQhHQ", "libSceLibcInternal", 1, "libSceLibcInternal", internal_exp);
    LIB_FUNCTION("8zsu04XNsZ4", "libSceLibcInternal", 1, "libSceLibcInternal", internal_expf);
    LIB_FUNCTION("dnaeGXbjP6E", "libSceLibcInternal", 1, "libSceLibcInternal", internal_exp2);
    LIB_FUNCTION("wuAQt-j+p4o", "libSceLibcInternal", 1, "libSceLibcInternal", internal_exp2f);
    LIB_FUNCTION("9LCjpWyQ5Zc", "libSceLibcInternal", 1, "libSceLibcInternal", internal_pow);
    LIB_FUNCTION("1D0H2KNjshE", "libSceLibcInternal", 1, "libSceLibcInternal", internal_powf);
    LIB_FUNCTION("rtV7-jWC6Yg", "libSceLibcInternal", 1, "libSceLibcInternal", internal_log);
    LIB_FUNCTION("RQXLbdT2lc4", "libSceLibcInternal", 1, "libSceLibcInternal", internal_logf);
    LIB_FUNCTION("WuMbPBKN1TU", "libSceLibcInternal", 1, "libSceLibcInternal", internal_log10);
    LIB_FUNCTION("lhpd6Wk6ccs", "libSceLibcInternal", 1, "libSceLibcInternal", internal_log10f);
}

} // namespace Libraries::LibcInternal
