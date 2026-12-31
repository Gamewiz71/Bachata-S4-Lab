// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "common/types.h"
#ifdef SHADPS4_ENABLE_FEX_GUEST_CPU
#include "core/guest_cpu/hle_call_adapter.h"
#endif

namespace Libraries::Kernel {

// Guest libc can read a hook slot (observed at +0x10) before testing whether
// the hook is installed. Keep separate, process-lifetime tables of null guest
// pointers for both allocation families. Reserve room for SDK-specific slots.
struct alignas(64) DisabledSanitizerHooks {
    u64 slots[32]{};
};

inline void* ExposeSanitizerHooks(DisabledSanitizerHooks& hooks) {
#ifdef SHADPS4_ENABLE_FEX_GUEST_CPU
    // Registration is per bridge. A repeated query may already be published.
    (void)Core::GuestCpu::PublishHostRange(&hooks, sizeof(hooks), false);
#endif
    return &hooks;
}

inline void* PS4_SYSV_ABI sceKernelGetSanitizerMallocReplaceExternal() {
    static DisabledSanitizerHooks hooks{};
    return ExposeSanitizerHooks(hooks);
}

inline void* PS4_SYSV_ABI sceKernelGetSanitizerNewReplaceExternal() {
    static DisabledSanitizerHooks hooks{};
    return ExposeSanitizerHooks(hooks);
}

} // namespace Libraries::Kernel
