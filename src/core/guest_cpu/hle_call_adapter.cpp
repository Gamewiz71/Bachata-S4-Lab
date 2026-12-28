// SPDX-License-Identifier: MIT

#include "hle_call_adapter.h"

#include <algorithm>
#include <iterator>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

namespace Core::GuestCpu {

std::shared_ptr<HleCallAdapter> HleCallRegistry::Register(std::shared_ptr<HleCallAdapter> adapter,
                                                           std::string_view name) {
    std::unique_lock lock{registry_mutex};
    if (adapter == nullptr || adapter->Operation() != 0 || next_operation == 0) {
        return {};
    }
    const auto operation = next_operation;
    adapter->AssignOperation(operation, name);
    adapters.emplace_back(adapter);
    ++next_operation;
    if (operation <= fast_adapters.size()) {
        fast_adapters[operation - 1] = adapter;
        published_fast_count.store(operation, std::memory_order_release);
    }
    return adapter;
}

std::shared_ptr<HleCallAdapter> HleCallRegistry::Find(u64 operation) const {
    if (operation == 0) return {};
    if (operation <= published_fast_count.load(std::memory_order_acquire)) {
        return fast_adapters[operation - 1];
    }
    std::shared_lock lock{registry_mutex};
    if (operation > adapters.size()) {
        return {};
    }
    return adapters.at(operation - 1);
}

HleVeneerAllocator::~HleVeneerAllocator() {
    for (const auto& allocation : allocations) {
        if (allocation.page != nullptr && munmap(allocation.page, allocation.size) != 0) {
            std::abort();
        }
    }
}

HleVeneerResult HleVeneerAllocator::Allocate(const HleCallAdapter& adapter) {
    std::scoped_lock lock{allocator_mutex};
    if (adapter.Operation() == 0) {
        return HleVeneerFailure{EINVAL};
    }
    if (const auto cached = veneers.find(adapter.Operation()); cached != veneers.end()) {
        return cached->second;
    }
    const auto page_size = sysconf(_SC_PAGESIZE);
    if (page_size <= 0) {
        return HleVeneerFailure{errno == 0 ? EIO : errno};
    }
    const auto size = static_cast<std::size_t>(page_size);
    void* const page = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (page == MAP_FAILED) {
        return HleVeneerFailure{errno};
    }

    constexpr std::size_t veneer_size = 16;
    auto* const code = static_cast<u8*>(page);
    // mov r10, rcx preserves the fourth SysV argument across syscall's RCX clobber.
    // mov rax, operation; syscall; ret
    constexpr u8 preserve_fourth_argument[]{0x49, 0x89, 0xca};
    constexpr u8 prefix[]{0x48, 0xb8};
    constexpr u8 suffix[]{0x0f, 0x05, 0xc3};
    std::memcpy(code, preserve_fourth_argument, sizeof(preserve_fourth_argument));
    std::memcpy(code + sizeof(preserve_fourth_argument), prefix, sizeof(prefix));
    const auto operation = adapter.Operation();
    const auto operation_offset = sizeof(preserve_fourth_argument) + sizeof(prefix);
    std::memcpy(code + operation_offset, &operation, sizeof(operation));
    std::memcpy(code + operation_offset + sizeof(operation), suffix, sizeof(suffix));
    __builtin___clear_cache(reinterpret_cast<char*>(code), reinterpret_cast<char*>(code + veneer_size));
    if (mprotect(page, size, PROT_READ | PROT_EXEC) != 0) {
        const int error = errno;
        if (munmap(page, size) != 0) {
            std::abort();
        }
        return HleVeneerFailure{error};
    }

    allocations.emplace_back(page, size);
    const auto page_begin = reinterpret_cast<std::uintptr_t>(page);
    const auto range_pos = std::lower_bound(executable_ranges.begin(), executable_ranges.end(), page_begin,
        [](const GuestExecutionRange& range, std::uintptr_t value) { return range.Begin < value; });
    executable_ranges.insert(range_pos, {page_begin, size, true, false});
    const auto address = reinterpret_cast<u64>(page);
    std::fprintf(stderr, "BACHATA_FEX_VENEER address=%#llx operation=%llu name=%.*s\n",
                 static_cast<unsigned long long>(address),
                 static_cast<unsigned long long>(adapter.Operation()),
                 static_cast<int>(adapter.Name().size()), adapter.Name().data());
    veneers.emplace(adapter.Operation(), address);
    return address;
}

std::vector<GuestExecutionRange> HleVeneerAllocator::GetExecutableRanges() const {
    std::scoped_lock lock{allocator_mutex};
    return executable_ranges;
}

std::optional<GuestExecutionRange> HleVeneerAllocator::QueryExecutableRange(
    std::uintptr_t address) const {
    if (address == 0) {
        return std::nullopt;
    }
    std::scoped_lock lock{allocator_mutex};
    const auto upper = std::upper_bound(executable_ranges.begin(), executable_ranges.end(), address,
        [](std::uintptr_t value, const GuestExecutionRange& range) { return value < range.Begin; });
    if (upper == executable_ranges.begin()) return std::nullopt;
    const auto& range = *std::prev(upper);
    if (range.Executable && range.Begin != 0 && address - range.Begin < range.Size) return range;
    return std::nullopt;
}

} // namespace Core::GuestCpu
