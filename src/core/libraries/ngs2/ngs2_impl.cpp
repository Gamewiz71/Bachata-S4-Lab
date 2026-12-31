// SPDX-FileCopyrightText: Copyright 2024 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <cstring>
#include <mutex>
#include <unordered_map>

#include "ngs2_error.h"
#include "ngs2_impl.h"

#include "common/logging/log.h"
#include "core/libraries/error_codes.h"
#include "core/libraries/kernel/kernel.h"
#ifdef SHADPS4_ENABLE_FEX_GUEST_CPU
#include "core/guest_cpu/guest_callback.h"
#include "core/guest_cpu/hle_call_adapter.h"
#endif

using namespace Libraries::Kernel;

namespace Libraries::Ngs2 {

s32 HandleReportInvalid(OrbisNgs2Handle handle, u32 handleType) {
    switch (handleType) {
    case 1:
        LOG_ERROR(Lib_Ngs2, "Invalid system handle {}", handle);
        return ORBIS_NGS2_ERROR_INVALID_SYSTEM_HANDLE;
    case 2:
        LOG_ERROR(Lib_Ngs2, "Invalid rack handle {}", handle);
        return ORBIS_NGS2_ERROR_INVALID_RACK_HANDLE;
    case 4:
        LOG_ERROR(Lib_Ngs2, "Invalid voice handle {}", handle);
        return ORBIS_NGS2_ERROR_INVALID_VOICE_HANDLE;
    case 8:
        LOG_ERROR(Lib_Ngs2, "Invalid report handle {}", handle);
        return ORBIS_NGS2_ERROR_INVALID_REPORT_HANDLE;
    default:
        LOG_ERROR(Lib_Ngs2, "Invalid handle {}", handle);
        return ORBIS_NGS2_ERROR_INVALID_HANDLE;
    }
}

void* MemoryClear(void* buffer, size_t size) {
    return memset(buffer, 0, size);
}

s32 StackBufferClose(StackBuffer* stackBuffer, size_t* outTotalSize) {
    if (outTotalSize) {
        *outTotalSize = stackBuffer->usedSize + stackBuffer->alignment;
    }
    return ORBIS_OK;
}

s32 StackBufferOpen(StackBuffer* stackBuffer, void* bufferStart, size_t bufferSize,
                    void** outBuffer, u8 flags) {
    stackBuffer->top = outBuffer;
    stackBuffer->base = bufferStart;
    stackBuffer->size = (size_t)bufferStart;
    stackBuffer->currentOffset = (size_t)bufferStart;
    stackBuffer->usedSize = 0;
    stackBuffer->totalSize = bufferSize;
    stackBuffer->alignment = 8; // this is a fixed value
    stackBuffer->flags = flags;

    if (outBuffer != NULL) {
        *outBuffer = NULL;
    }

    return ORBIS_OK;
}

namespace {
struct LiveSystem {
    OrbisNgs2ContextBufferInfo bufferInfo;
    OrbisNgs2BufferFreeHandler freeHandler;
};
std::mutex systemsMutex;
std::unordered_map<OrbisNgs2Handle, LiveSystem> systems;
} // namespace

s32 InvokeBufferHandler(OrbisNgs2BufferAllocHandler handler,
                        OrbisNgs2ContextBufferInfo* info) {
    if (!handler || !info) {
        return ORBIS_NGS2_ERROR_INVALID_BUFFER_ALLOCATOR;
    }
#ifdef SHADPS4_ENABLE_FEX_GUEST_CPU
    // The callback is x86-64 guest code, not an AArch64 function pointer.
    if (!Core::GuestCpu::IsGuestFunctionAddress(reinterpret_cast<const void*>(handler)) ||
        !Core::GuestCpu::PublishHostRange(info, sizeof(*info), true)) {
        LOG_ERROR(Lib_Ngs2, "Cannot publish NGS2 guest allocator callback buffer");
        return ORBIS_NGS2_ERROR_UNABLE_CALLBACK;
    }
    auto* linker = Common::Singleton<Core::Linker>::Instance();
    const std::array<u64, 1> args{reinterpret_cast<u64>(info)};
    const auto result = linker->RunGuestFunction(reinterpret_cast<VAddr>(handler), args);
    const bool revoked = Core::GuestCpu::RevokeHostRange(info);
    if (!revoked || std::holds_alternative<Core::GuestExecutionFailure>(result)) {
        LOG_ERROR(Lib_Ngs2, "NGS2 guest allocator callback failed");
        return ORBIS_NGS2_ERROR_UNABLE_CALLBACK;
    }
    return static_cast<s32>(std::get<u64>(result));
#else
    return handler(info);
#endif
}

s32 SystemCleanup(OrbisNgs2Handle systemHandle, OrbisNgs2ContextBufferInfo* outInfo) {
    LiveSystem system{};
    {
        std::lock_guard lock{systemsMutex};
        const auto it = systems.find(systemHandle);
        if (it == systems.end()) {
            return ORBIS_NGS2_ERROR_INVALID_SYSTEM_HANDLE;
        }
        system = it->second;
        systems.erase(it);
    }
    // Guest free handlers can call back into HLE: never hold the registry lock.
    if (system.freeHandler) {
        const s32 result = InvokeBufferHandler(system.freeHandler, &system.bufferInfo);
        if (result < 0) {
            // A failing callback may already have freed the allocation.
            // Do not restore the handle and risk a second free.
            return result;
        }
    }
    if (outInfo) {
        *outInfo = system.bufferInfo;
    }
    return ORBIS_OK;
}

s32 SystemSetupCore(StackBuffer* stackBuffer, const OrbisNgs2SystemOption* option,
                    SystemInternal* outSystem) {
    u32 maxGrainSamples = 512;
    u32 numGrainSamples = 256;
    u32 sampleRate = 48000;

    if (option) {
        sampleRate = option->sampleRate;
        maxGrainSamples = option->maxGrainSamples;
        numGrainSamples = option->numGrainSamples;
    }

    if (maxGrainSamples < 64 || maxGrainSamples > 1024 || (maxGrainSamples & 63) != 0) {
        LOG_ERROR(Lib_Ngs2, "Invalid system option (maxGrainSamples={},x64)", maxGrainSamples);
        return ORBIS_NGS2_ERROR_INVALID_MAX_GRAIN_SAMPLES;
    }

    if (numGrainSamples < 64 || numGrainSamples > maxGrainSamples || (numGrainSamples & 63) != 0) {
        LOG_ERROR(Lib_Ngs2, "Invalid system option (numGrainSamples={},x64)", numGrainSamples);
        return ORBIS_NGS2_ERROR_INVALID_NUM_GRAIN_SAMPLES;
    }

    if (sampleRate != 11025 && sampleRate != 12000 && sampleRate != 22050 && sampleRate != 24000 &&
        sampleRate != 44100 && sampleRate != 48000 && sampleRate != 88200 && sampleRate != 96000 &&
        sampleRate != 176400 && sampleRate != 192000) {
        LOG_ERROR(Lib_Ngs2, "Invalid system option(sampleRate={}:44.1/48kHz series)", sampleRate);
        return ORBIS_NGS2_ERROR_INVALID_SAMPLE_RATE;
    }

    if (outSystem) {
        outSystem->systemHandle = reinterpret_cast<OrbisNgs2Handle>(stackBuffer->base);
    }

    return ORBIS_OK;
}

s32 SystemSetup(const OrbisNgs2SystemOption* option, OrbisNgs2ContextBufferInfo* hostBufferInfo,
                OrbisNgs2BufferFreeHandler hostFree, OrbisNgs2Handle* outHandle) {
    u8 optionFlags = 0;
    StackBuffer stackBuffer;
    SystemInternal setupResult;
    void* systemList = NULL;
    size_t requiredBufferSize = 0;
    s32 result = ORBIS_NGS2_ERROR_INVALID_BUFFER_SIZE;
    if (outHandle) {
        *outHandle = 0;
    }
    if (!hostBufferInfo) {
        return ORBIS_NGS2_ERROR_INVALID_BUFFER_INFO;
    }

    if (option) {
        if (option->size != 64) {
            LOG_ERROR(Lib_Ngs2, "Invalid system option size ({})", option->size);
            return ORBIS_NGS2_ERROR_INVALID_OPTION_SIZE;
        }
        optionFlags = option->flags >> 31;
    }

    // Init
    StackBufferOpen(&stackBuffer, NULL, 0, NULL, optionFlags);
    result = SystemSetupCore(&stackBuffer, option, 0);

    if (result < 0) {
        return result;
    }

    StackBufferClose(&stackBuffer, &requiredBufferSize);

    // outHandle unprovided
    if (!outHandle) {
        hostBufferInfo->hostBuffer = NULL;
        hostBufferInfo->hostBufferSize = requiredBufferSize;
        MemoryClear(&hostBufferInfo->reserved, sizeof(hostBufferInfo->reserved));
        return ORBIS_OK;
    }

    if (!hostBufferInfo->hostBuffer) {
        LOG_ERROR(Lib_Ngs2, "Invalid system buffer address ({})", hostBufferInfo->hostBuffer);
        return ORBIS_NGS2_ERROR_INVALID_BUFFER_ADDRESS;
    }

    if (reinterpret_cast<uintptr_t>(hostBufferInfo->hostBuffer) % 8 != 0) {
        return ORBIS_NGS2_ERROR_INVALID_BUFFER_ALIGN;
    }
    if (hostBufferInfo->hostBufferSize < requiredBufferSize) {
        LOG_ERROR(Lib_Ngs2, "Invalid system buffer size ({}<{}[byte])",
                  hostBufferInfo->hostBufferSize, requiredBufferSize);
        return ORBIS_NGS2_ERROR_INVALID_BUFFER_SIZE;
    }

    // Setup
    StackBufferOpen(&stackBuffer, hostBufferInfo->hostBuffer, hostBufferInfo->hostBufferSize,
                    &systemList, optionFlags);
    result = SystemSetupCore(&stackBuffer, option, &setupResult);

    if (result < 0) {
        return result;
    }

    StackBufferClose(&stackBuffer, &requiredBufferSize);

    // Copy buffer results
    setupResult.bufferInfo = *hostBufferInfo;
    setupResult.hostFree = hostFree;
    // TODO
    // setupResult.systemList = systemList;

    OrbisNgs2Handle systemHandle = setupResult.systemHandle;
    if (hostBufferInfo->hostBufferSize >= requiredBufferSize) {
        std::lock_guard lock{systemsMutex};
        if (!systems.try_emplace(systemHandle, LiveSystem{*hostBufferInfo, hostFree}).second) {
            return ORBIS_NGS2_ERROR_INVALID_BUFFER_ADDRESS;
        }
        *outHandle = systemHandle;
        return ORBIS_OK;
    }

    LOG_ERROR(Lib_Ngs2, "Invalid system buffer size ({}<{}[byte])", hostBufferInfo->hostBufferSize,
              requiredBufferSize);
    return ORBIS_NGS2_ERROR_INVALID_BUFFER_SIZE;
}

} // namespace Libraries::Ngs2

