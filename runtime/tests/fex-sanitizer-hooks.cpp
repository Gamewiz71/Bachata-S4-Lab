// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the actual register adapter, registry and bridge with the failure
// value observed during CUSA41300 startup. No game files are needed.
#include "core/guest_cpu/fex_hle_bridge.h"
#include "core/libraries/kernel/sanitizer_hooks.h"

#include <cassert>
#include <cerrno>

using namespace Core::GuestCpu;
using namespace Libraries::Kernel;

int main() {
    HleCallRegistry registry;
    HleGuestBridge bridge{registry, nullptr, nullptr};
    const auto missing = registry.Register(MakeUnsupportedHleCallAdapter(), "missing");
    HleCallFrame frame{};
    frame.operation = missing->Operation();
    const auto error = bridge.Invoke(frame);
    assert(std::get<Core::Fex::EngineFailure>(error).Error == ENOSYS);

    const auto malloc_hook = registry.Register(
        MakeHleCallAdapter(sceKernelGetSanitizerMallocReplaceExternal), "py6L8jiVAN8");
    const auto new_hook = registry.Register(
        MakeHleCallAdapter(sceKernelGetSanitizerNewReplaceExternal), "bnZxYgAFeA0");
    const auto read_table = [&](const auto& adapter) {
        frame.operation = adapter->Operation();
        frame.gpr[0] = static_cast<u64>(-ENOSYS);
        const auto result = bridge.Invoke(frame);
        assert(std::get<bool>(result));
        const auto base = frame.gpr[0];
        assert(base && base != static_cast<u64>(-ENOSYS));
        assert(frame.validate_range(frame.validate_context, base + 0x10, sizeof(u64), false));
        assert(!frame.validate_range(frame.validate_context, base + 0x10, sizeof(u64), true));
        const auto* hooks = reinterpret_cast<const DisabledSanitizerHooks*>(base);
        assert(hooks->slots[2] == 0);
        for (auto hook : hooks->slots) assert(hook == 0);
        return base;
    };
    const auto first = read_table(malloc_hook);
    assert(first == read_table(malloc_hook));
    assert(first != read_table(new_hook));
}
