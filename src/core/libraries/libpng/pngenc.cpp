// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <cstring>
#include <limits>
#include <mutex>
#include <new>
#include <unordered_map>
#include <vector>
#include <png.h>

#include "common/logging/log.h"
#include "core/libraries/error_codes.h"
#include "core/libraries/libpng/pngenc.h"
#include "core/libraries/libs.h"
#include "pngenc_error.h"

namespace Libraries::PngEnc {
namespace {

// Keep the advertised work-memory size from the previous implementation.
// Handles are guest addresses; never dereference an unchecked handle as libpng state.
constexpr u32 WorkMemorySize = 16;
std::mutex handlers_mutex;
std::unordered_map<OrbisPngEncHandle, u32> handlers;

struct PngWriter {
    u8* output;
    size_t capacity;
    size_t written{};
    u32 processed{};
    bool overflow{};
};

int MapPngFilter(u16 filter) {
    if (filter == 0) {
        return PNG_FILTER_NONE;
    }
    int mapped = 0;
    if (filter & 1) mapped |= PNG_FILTER_SUB;
    if (filter & 2) mapped |= PNG_FILTER_UP;
    if (filter & 4) mapped |= PNG_FILTER_AVG;
    if (filter & 8) mapped |= PNG_FILTER_PAETH;
    return mapped;
}

void PngWrite(png_structp png, png_bytep data, size_t length) {
    auto* writer = static_cast<PngWriter*>(png_get_io_ptr(png));
    if (length > writer->capacity - writer->written) {
        writer->overflow = true;
        png_error(png, "PNG output buffer too small");
        return;
    }
    std::memcpy(writer->output + writer->written, data, length);
    writer->written += length;
}

void PngFlush(png_structp) {}

void PngError(png_structp png, png_const_charp message) {
    LOG_ERROR(Lib_Png, "PNG error {}", message);
    png_longjmp(png, 1);
}

void PngWarning(png_structp, png_const_charp message) {
    LOG_WARNING(Lib_Png, "PNG warning {}", message);
}

// All owning C++ objects (including RGB scratch storage and writer state) are
// in the caller, so libpng's longjmp never skips a C++ destructor.
s32 EncodeRows(png_structp png, png_infop info, const OrbisPngEncEncodeParam& param,
               PngWriter& writer, u8* rgb_row) {
    if (setjmp(png_jmpbuf(png))) {
        return writer.overflow ? ORBIS_PNG_ENC_ERROR_DATA_OVERFLOW : ORBIS_PNG_ENC_ERROR_FATAL;
    }
    const bool rgba = param.color_space == OrbisPngEncColorSpace::RGBA;
    png_set_write_fn(png, &writer, PngWrite, PngFlush);
    png_set_IHDR(png, info, param.image_width, param.image_height, 8,
                 rgba ? PNG_COLOR_TYPE_RGBA : PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_set_compression_level(png, std::clamp<int>(param.compression_level, 0, 9));
    png_set_filter(png, 0, MapPngFilter(param.filter_type));
    if (param.pixel_format == OrbisPngEncPixelFormat::B8G8R8A8) {
        png_set_bgr(png);
    }
    png_write_info(png, info);
    for (u32 y = 0; y < param.image_height; ++y) {
        const u8* src = param.image_mem_addr + static_cast<size_t>(y) * param.image_pitch;
        if (rgba) {
            png_write_row(png, const_cast<png_bytep>(src));
        } else {
            for (u32 x = 0; x < param.image_width; ++x) {
                std::memcpy(rgb_row + static_cast<size_t>(x) * 3,
                            src + static_cast<size_t>(x) * 4, 3);
            }
            png_write_row(png, rgb_row);
        }
        writer.processed = y + 1;
    }
    png_write_end(png, info);
    return static_cast<s32>(writer.written);
}

bool ValidCreateParam(const OrbisPngEncCreateParam& param) {
    return param.attribute == 0 && param.max_filter_number <= 5;
}

} // namespace

s32 PS4_SYSV_ABI scePngEncQueryMemorySize(const OrbisPngEncCreateParam* param) {
    if (!param) return ORBIS_PNG_ENC_ERROR_INVALID_ADDR;
    if (!ValidCreateParam(*param)) return ORBIS_PNG_ENC_ERROR_INVALID_PARAM;
    if (param->max_image_width == 0 || param->max_image_width > 1000001) {
        return ORBIS_PNG_ENC_ERROR_INVALID_SIZE;
    }
    return WorkMemorySize;
}

s32 PS4_SYSV_ABI scePngEncCreate(const OrbisPngEncCreateParam* param, void* memoryAddress,
                                 u32 memorySize, OrbisPngEncHandle* handle) {
    if (!handle) return ORBIS_PNG_ENC_ERROR_INVALID_ADDR;
    *handle = nullptr;
    if (!memoryAddress) return ORBIS_PNG_ENC_ERROR_INVALID_ADDR;
    const s32 required = scePngEncQueryMemorySize(param);
    if (required < 0) return required;
    if (memorySize < static_cast<u32>(required)) return ORBIS_PNG_ENC_ERROR_INVALID_SIZE;
    try {
        std::lock_guard lock{handlers_mutex};
        if (!handlers.emplace(memoryAddress, param->max_image_width).second) {
            return ORBIS_PNG_ENC_ERROR_INVALID_HANDLE;
        }
    } catch (const std::bad_alloc&) {
        return ORBIS_PNG_ENC_ERROR_FATAL;
    }
    *handle = memoryAddress;
    return ORBIS_OK;
}

s32 PS4_SYSV_ABI scePngEncDelete(OrbisPngEncHandle handle) {
    std::lock_guard lock{handlers_mutex};
    return handlers.erase(handle) != 0 ? ORBIS_OK : ORBIS_PNG_ENC_ERROR_INVALID_HANDLE;
}

s32 PS4_SYSV_ABI scePngEncEncode(OrbisPngEncHandle handle, const OrbisPngEncEncodeParam* param,
                                 OrbisPngEncOutputInfo* outputInfo) {
    if (outputInfo) *outputInfo = {};
    u32 max_width;
    {
        std::lock_guard lock{handlers_mutex};
        const auto it = handlers.find(handle);
        if (it == handlers.end()) return ORBIS_PNG_ENC_ERROR_INVALID_HANDLE;
        max_width = it->second;
    }
    if (!param) return ORBIS_PNG_ENC_ERROR_INVALID_PARAM;
    if (!param->image_mem_addr || !param->png_mem_addr) return ORBIS_PNG_ENC_ERROR_INVALID_ADDR;
    if (!param->image_width || param->image_width > max_width || !param->image_height ||
        !param->png_mem_size || param->png_mem_size > std::numeric_limits<s32>::max()) {
        return ORBIS_PNG_ENC_ERROR_INVALID_SIZE;
    }
    if (param->bit_depth != 8 ||
        (param->color_space != OrbisPngEncColorSpace::RGB &&
         param->color_space != OrbisPngEncColorSpace::RGBA) ||
        (param->pixel_format != OrbisPngEncPixelFormat::R8G8B8A8 &&
         param->pixel_format != OrbisPngEncPixelFormat::B8G8R8A8) ||
        param->filter_type > 15) {
        return ORBIS_PNG_ENC_ERROR_INVALID_PARAM;
    }
    const u64 row_bytes = static_cast<u64>(param->image_width) * 4;
    const u64 required = static_cast<u64>(param->image_height - 1) * param->image_pitch + row_bytes;
    if (param->image_pitch < row_bytes || required > param->image_mem_size) {
        return ORBIS_PNG_ENC_ERROR_INVALID_SIZE;
    }

    // Every encode has independent libpng state, including after an overflow.
    std::vector<u8> rgb_row;
    try {
        if (param->color_space == OrbisPngEncColorSpace::RGB) {
            rgb_row.resize(static_cast<size_t>(param->image_width) * 3);
        }
    } catch (const std::bad_alloc&) {
        return ORBIS_PNG_ENC_ERROR_FATAL;
    }

    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, PngError, PngWarning);
    if (!png) return ORBIS_PNG_ENC_ERROR_FATAL;
    png_infop info = png_create_info_struct(png);
    if (!info) {
        png_destroy_write_struct(&png, nullptr);
        return ORBIS_PNG_ENC_ERROR_FATAL;
    }
    PngWriter writer{param->png_mem_addr, param->png_mem_size};
    const s32 result = EncodeRows(png, info, *param, writer, rgb_row.data());
    png_destroy_write_struct(&png, &info);
    if (outputInfo) {
        outputInfo->data_size = static_cast<u32>(writer.written);
        outputInfo->processed_height = writer.processed;
    }
    return result;
}

void RegisterLib(Core::Loader::SymbolsResolver* sym) {
#ifdef SHADPS4_ENABLE_FEX_GUEST_CPU
    Core::Loader::SymbolResolver anchor{};
    anchor.name = "7aGTPfrqT9s";
    anchor.library = "libScePngEnc";
    anchor.library_version = 1;
    anchor.module = "libScePngEnc";
    anchor.type = Core::Loader::SymbolType::Function;
    if (const auto* record = sym->FindSymbol(anchor); record && !record->hle_fallback) {
        return;
    }
#endif
    LIB_FUNCTION("7aGTPfrqT9s", "libScePngEnc", 1, "libScePngEnc", scePngEncCreate);
    LIB_FUNCTION("RUrWdwTWZy8", "libScePngEnc", 1, "libScePngEnc", scePngEncDelete);
    LIB_FUNCTION("xgDjJKpcyHo", "libScePngEnc", 1, "libScePngEnc", scePngEncEncode);
    LIB_FUNCTION("9030RnBDoh4", "libScePngEnc", 1, "libScePngEnc", scePngEncQueryMemorySize);
}

} // namespace Libraries::PngEnc
