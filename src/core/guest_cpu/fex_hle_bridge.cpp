// SPDX-License-Identifier: MIT

#include "fex_hle_bridge.h"

#include <algorithm>
#include <atomic>
#include <array>
#include <cerrno>
#include <chrono>
#include <thread>
#include <string_view>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <iterator>
#include <functional>

namespace {
constexpr uint32_t HleTraceLimit = 256;
std::atomic_uint32_t HleTraceCount{};

struct RecentHleCall {
    uint64_t operation{};
    std::uintptr_t rsp{};
};
constexpr std::size_t RecentHleLimit = 128;
thread_local std::array<RecentHleCall, RecentHleLimit> RecentHleCalls{};
thread_local std::size_t RecentHleNext{};
thread_local std::size_t RecentHleSize{};

void RecordRecentHle(uint64_t operation, std::uintptr_t rsp) {
    RecentHleCalls[RecentHleNext] = {operation, rsp};
    RecentHleNext = (RecentHleNext + 1) % RecentHleLimit;
    RecentHleSize = std::min(RecentHleSize + 1, RecentHleLimit);
}

// Fixed-size registry; no guest pointers are dereferenced by the watchdog.
class HleWatchdog {
    using Clock = std::chrono::steady_clock;
    struct Slot {
        bool active{};
        bool reported{};
        uint64_t operation{};
        std::uintptr_t rsp{};
        std::thread::id thread{};
        Clock::time_point start{};
        std::array<char, 128> name{};
    };
    std::mutex mutex;
    std::array<Slot, 256> slots{};
    std::jthread worker;
public:
    HleWatchdog() : worker([this](std::stop_token stop) {
        while (!stop.stop_requested()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            const auto now = Clock::now();
            for (std::size_t i = 0; i < slots.size(); ++i) {
                Slot snapshot{};
                {
                    std::lock_guard lock{mutex};
                    auto& slot = slots[i];
                    if (!slot.active || slot.reported ||
                        now - slot.start < std::chrono::seconds(5)) continue;
                    slot.reported = true;
                    snapshot = slot;
                }
                std::fprintf(stderr,
                    "BACHATA_FEX_HLE_STALL thread=%zu operation=%llu name=%s rsp=%#llx elapsed_ms=%lld\n",
                    std::hash<std::thread::id>{}(snapshot.thread),
                    static_cast<unsigned long long>(snapshot.operation), snapshot.name.data(),
                    static_cast<unsigned long long>(snapshot.rsp),
                    static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                        now - snapshot.start).count()));
            }
        }
    }) {}
    std::size_t Enter(uint64_t operation, std::uintptr_t rsp, std::string_view name) {
        std::lock_guard lock{mutex};
        for (std::size_t i = 0; i < slots.size(); ++i) {
            auto& slot = slots[i];
            if (slot.active) continue;
            slot = {};
            slot.active = true;
            slot.operation = operation;
            slot.rsp = rsp;
            slot.thread = std::this_thread::get_id();
            slot.start = Clock::now();
            std::copy_n(name.begin(), std::min(name.size(), slot.name.size() - 1),
                        slot.name.begin());
            return i;
        }
        return slots.size();
    }
    void Leave(std::size_t i) {
        std::lock_guard lock{mutex};
        if (i < slots.size()) slots[i].active = false;
    }
};
class HleWatchScope {
    HleWatchdog& watchdog;
    std::size_t slot;
public:
    HleWatchScope(HleWatchdog& w, uint64_t operation, std::uintptr_t rsp, std::string_view name)
        : watchdog(w), slot(w.Enter(operation, rsp, name)) {}
    ~HleWatchScope() { watchdog.Leave(slot); }
    HleWatchScope(const HleWatchScope&) = delete;
    HleWatchScope& operator=(const HleWatchScope&) = delete;
};

thread_local Core::GuestCpu::HleCallFrame* ActiveHleCallFrame{};

class ActiveHleCallScope final {
public:
    explicit ActiveHleCallScope(Core::GuestCpu::HleCallFrame& frame)
        : previous{ActiveHleCallFrame} {
        ActiveHleCallFrame = &frame;
    }

    ~ActiveHleCallScope() {
        ActiveHleCallFrame = previous;
    }

private:
    Core::GuestCpu::HleCallFrame* previous;
};
} // namespace

namespace Core::GuestCpu {

bool PublishHostRange(const void* pointer, std::size_t size, bool writable) {
    if (ActiveHleCallFrame == nullptr || pointer == nullptr ||
        ActiveHleCallFrame->publish_host_range == nullptr) {
        return false;
    }
    return ActiveHleCallFrame->publish_host_range(
        ActiveHleCallFrame->host_range_context, reinterpret_cast<std::uintptr_t>(pointer), size,
        writable);
}

bool RevokeHostRange(const void* pointer) {
    if (ActiveHleCallFrame == nullptr || pointer == nullptr ||
        ActiveHleCallFrame->revoke_host_range == nullptr) {
        return false;
    }
    return ActiveHleCallFrame->revoke_host_range(ActiveHleCallFrame->host_range_context,
                                                  reinterpret_cast<std::uintptr_t>(pointer));
}

HleGuestBridge::HleGuestBridge(HleCallRegistry& registry_, RangeValidator validator_,
                               void* validator_context_, FailureReporter reporter_,
                               void* reporter_context_, ExecutableRangeQuery executable_query_,
                               void* executable_query_context_)
    : registry{registry_}, validator{validator_}, validator_context{validator_context_},
      reporter{reporter_}, reporter_context{reporter_context_},
      executable_query{executable_query_}, executable_query_context{executable_query_context_} {}

Fex::EngineResult<bool> HleGuestBridge::Invoke(HleCallFrame& frame) {
    const auto adapter = registry.Find(frame.operation);
    if (adapter == nullptr) {
        const HleCallFailure failure{ENOSYS, "unregistered HLE operation"};
        Report(failure);
        return Fex::EngineFailure{Fex::EngineStage::Bridge, failure.error};
    }
    // Tracing is intentionally bounded. Avoid a contended read-modify-write on every HLE call
    // after the trace window has filled; hot polling APIs can cross this bridge millions of times.
    auto trace_index = HleTraceCount.load(std::memory_order_relaxed);
    if (trace_index < HleTraceLimit) {
        trace_index = HleTraceCount.fetch_add(1, std::memory_order_relaxed);
    }
    const bool trace = trace_index < HleTraceLimit;
    if (trace) {
        std::fprintf(stderr,
                     "BACHATA_FEX_HLE_BEGIN index=%u operation=%llu name=%.*s rsp=%#llx\n",
                     trace_index, static_cast<unsigned long long>(frame.operation),
                     static_cast<int>(adapter->Name().size()), adapter->Name().data(),
                     static_cast<unsigned long long>(frame.rsp));
    }
    RecordRecentHle(frame.operation, frame.rsp);
    frame.validate_range = ValidateRange;
    frame.validate_context = this;
    frame.publish_host_range = PublishHostRange;
    frame.revoke_host_range = RevokeHostRange;
    frame.host_range_context = this;
    // The veneer preserves the SysV return address at the guest stack top.
    // Read it only through the bridge's range validator, never blindly.
    uint64_t guest_return_pc{};
    const bool guest_pc_valid = frame.rsp != 0 &&
        frame.rsp <= UINTPTR_MAX - sizeof(guest_return_pc) &&
        ValidateRange(this, frame.rsp, sizeof(guest_return_pc), false);
    if (guest_pc_valid) {
        std::memcpy(&guest_return_pc, reinterpret_cast<const void*>(frame.rsp),
                    sizeof(guest_return_pc));
    }
    if (trace) {
        std::fprintf(stderr, "BACHATA_FEX_GUEST_CALL operation=%llu return_pc=%#llx valid=%d\n",
                     static_cast<unsigned long long>(frame.operation),
                     static_cast<unsigned long long>(guest_return_pc), int(guest_pc_valid));
    }
    const ActiveHleCallScope active_frame{frame};
    static HleWatchdog watchdog;
    const auto result = [&] {
        HleWatchScope watch{watchdog, frame.operation, frame.rsp, adapter->Name()};
        return adapter->Invoke(frame);
    }();
    if (const auto* failure = std::get_if<HleCallFailure>(&result)) {
        if (trace) {
            std::fprintf(stderr,
                         "BACHATA_FEX_HLE_END index=%u operation=%llu name=%.*s error=%d\n",
                         trace_index, static_cast<unsigned long long>(frame.operation),
                         static_cast<int>(adapter->Name().size()), adapter->Name().data(),
                         failure->error);
        }
        // Always report failing calls, even after the bounded startup trace expires.
        if (!trace) {
            std::fprintf(stderr,
                         "BACHATA_FEX_HLE_FAILURE operation=%llu name=%.*s rsp=%#llx error=%d\n",
                         static_cast<unsigned long long>(frame.operation),
                         static_cast<int>(adapter->Name().size()), adapter->Name().data(),
                         static_cast<unsigned long long>(frame.rsp), failure->error);
        }
        std::fprintf(stderr, "BACHATA_FEX_GUEST_FAILURE operation=%llu return_pc=%#llx valid=%d\n",
                     static_cast<unsigned long long>(frame.operation),
                     static_cast<unsigned long long>(guest_return_pc), int(guest_pc_valid));
        // Dump only on failure, preserving the failing thread's chronological history.
        for (std::size_t i = 0; i < RecentHleSize; ++i) {
            const auto& call = RecentHleCalls[
                (RecentHleNext + RecentHleLimit - RecentHleSize + i) % RecentHleLimit];
            const auto recent_adapter = registry.Find(call.operation);
            const auto name = recent_adapter ? recent_adapter->Name() : std::string_view{"unknown"};
            std::fprintf(stderr,
                         "BACHATA_FEX_HLE_RECENT index=%zu operation=%llu name=%.*s rsp=%#llx\n",
                         i, static_cast<unsigned long long>(call.operation),
                         static_cast<int>(name.size()), name.data(),
                         static_cast<unsigned long long>(call.rsp));
        }
        Report(*failure);
        return Fex::EngineFailure{Fex::EngineStage::Bridge, failure->error};
    }
    if (trace) {
        std::fprintf(stderr,
                     "BACHATA_FEX_HLE_END index=%u operation=%llu name=%.*s rax=%#llx\n",
                     trace_index, static_cast<unsigned long long>(frame.operation),
                     static_cast<int>(adapter->Name().size()), adapter->Name().data(),
                     static_cast<unsigned long long>(frame.gpr[0]));
    }
    return true;
}

std::optional<GuestExecutionRange> HleGuestBridge::QueryExecutableRange(
    std::uintptr_t address) {
    if (executable_query == nullptr) {
        return std::nullopt;
    }
    return executable_query(executable_query_context, address);
}

bool HleGuestBridge::ValidateRange(void* context, std::uintptr_t address, std::size_t size,
                                   bool writable) {
    if (context == nullptr) {
        return false;
    }
    const auto* bridge = static_cast<const HleGuestBridge*>(context);
    if (bridge->ValidatePublishedHostRange(address, size, writable)) {
        return true;
    }
    return bridge->validator != nullptr &&
           bridge->validator(bridge->validator_context, address, size, writable);
}

bool HleGuestBridge::PublishHostRange(void* context, std::uintptr_t address, std::size_t size,
                                      bool writable) {
    if (context == nullptr || address == 0 || size == 0 || address > UINTPTR_MAX - size) {
        return false;
    }
    auto* bridge = static_cast<HleGuestBridge*>(context);
    const HostRange range{address, address + size, writable};
    std::unique_lock lock{bridge->host_range_mutex};
    // Sorted disjoint ranges: only the immediate neighbors can overlap.
    auto& ranges = bridge->host_ranges;
    const auto pos = std::ranges::lower_bound(ranges, range.begin, {}, &HostRange::begin);
    if ((pos != ranges.end() && range.end > pos->begin) ||
        (pos != ranges.begin() && std::prev(pos)->end > range.begin)) {
        return false;
    }
    ranges.insert(pos, range);
    return true;
}

bool HleGuestBridge::RevokeHostRange(void* context, std::uintptr_t address) {
    if (context == nullptr || address == 0) {
        return false;
    }
    auto* bridge = static_cast<HleGuestBridge*>(context);
    std::unique_lock lock{bridge->host_range_mutex};
    const auto range = std::ranges::lower_bound(bridge->host_ranges, address, {}, &HostRange::begin);
    if (range == bridge->host_ranges.end() || range->begin != address) {
        return false;
    }
    bridge->host_ranges.erase(range);
    return true;
}

bool HleGuestBridge::ValidatePublishedHostRange(std::uintptr_t address, std::size_t size,
                                                bool writable) const {
    if (address == 0 || size == 0 || address > UINTPTR_MAX - size) {
        return false;
    }
    const auto end = address + size;
    std::shared_lock lock{host_range_mutex};
    const auto upper = std::ranges::upper_bound(host_ranges, address, {}, &HostRange::begin);
    if (upper == host_ranges.begin()) return false;
    const auto& range = *std::prev(upper);
    return end <= range.end && (!writable || range.writable);
}

void HleGuestBridge::Report(const HleCallFailure& failure) const {
    if (reporter != nullptr) {
        reporter(reporter_context, failure);
    }
}

} // namespace Core::GuestCpu
