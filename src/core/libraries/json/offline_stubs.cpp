// SPDX-License-Identifier: GPL-2.0-or-later
// Placeholders for imports with no implementation. They behave like an offline console
// so that a call returns to the game instead of ending the calling guest thread.
// These are NOT real implementations.
#include "common/types.h"
#include "core/libraries/json/offline_stubs.h"
#include "core/libraries/libs.h"

namespace Libraries::OfflineStubs {
namespace {
s32 PS4_SYSV_ABI Ok() { return 0; }
s32 PS4_SYSV_ABI Zero() { return 0; }
s32 PS4_SYSV_ABI SignedOut() { return static_cast<s32>(0x80550006); }
s32 PS4_SYSV_ABI Unavailable() { return static_cast<s32>(0x80B80003); }
s32 PS4_SYSV_ABI KernelNoSys() { return static_cast<s32>(0x8002004E); }
s32 PS4_SYSV_ABI StopUnload(u64, u64, const void*, u32, const void*, s32* result) {
    if (result) *result = 0;
    return 0;
}
} // namespace

void RegisterLib(Core::Loader::SymbolsResolver* sym) {
    // Keep existing implementations ahead of offline fallbacks.
#define OFFLINE(id, library_name, version, module_name, fn)                        \
    do {                                                                          \
        Core::Loader::SymbolResolver key{};                                        \
        key.name = id;                                                            \
        key.library = library_name;                                               \
        key.library_version = version;                                            \
        key.module = module_name;                                                 \
        key.type = Core::Loader::SymbolType::Function;                             \
        if (!sym->FindSymbol(key)) {                                              \
            LIB_FUNCTION(id, library_name, version, module_name, fn);              \
        }                                                                         \
    } while (false)
    OFFLINE("WuuUhuKOxwQ", "libSceInvitationDialog", 1, "libSceInvitationDialog", Unavailable); // sceInvitationDialogGetResultA
    OFFLINE("XvA5KS56wcs", "libSceInvitationDialog", 1, "libSceInvitationDialog", Ok); // sceInvitationDialogInitialize
    OFFLINE("sAxbHhAWMXM", "libSceInvitationDialog", 1, "libSceInvitationDialog", Unavailable); // sceInvitationDialogOpenA
    OFFLINE("B6HVJtDYxEE", "libSceInvitationDialog", 1, "libSceInvitationDialog", Ok); // sceInvitationDialogTerminate
    OFFLINE("9+g9iOq+7kg", "libSceInvitationDialog", 1, "libSceInvitationDialog", Zero); // sceInvitationDialogUpdateStatus
    OFFLINE("s4UEa5iBJdc", "libSceNpManager", 1, "libSceNpManager", SignedOut); // sceNpInGameMessageCreateHandle
    OFFLINE("+anuSx2avHQ", "libSceNpManager", 1, "libSceNpManager", Ok); // sceNpInGameMessageDeleteHandle
    OFFLINE("Ubv+fP58W1U", "libSceNpManager", 1, "libSceNpManager", SignedOut); // sceNpInGameMessageGetMemoryPoolStatistics
    OFFLINE("GFhVUpRmbHE", "libSceNpManager", 1, "libSceNpManager", Ok); // sceNpInGameMessageInitialize
    OFFLINE("IkL62FMpIpo", "libSceNpManager", 1, "libSceNpManager", SignedOut); // sceNpInGameMessagePrepareA
    OFFLINE("PQDFxcnqxtw", "libSceNpManager", 1, "libSceNpManager", SignedOut); // sceNpInGameMessageSendDataA
    OFFLINE("bMG3cVmUmuk", "libSceNpManager", 1, "libSceNpManager", Ok); // sceNpInGameMessageTerminate
    OFFLINE("YIvqqvJyjEc", "libSceNpManagerForToolkit", 1, "libSceNpManager", Ok); // sceNpUnregisterStateCallbackForToolkit
    OFFLINE("pFzhpCMlJXQ", "libSceNpMatching2", 1, "libSceNpMatching2", Ok); // sceNpMatching2AbortContextStart
    OFFLINE("-f6M4caNe8k", "libSceNpMatching2", 1, "libSceNpMatching2", Ok); // sceNpMatching2ContextStop
    OFFLINE("Nz-ZE7ur32I", "libSceNpMatching2", 1, "libSceNpMatching2", Ok); // sceNpMatching2DestroyContext
    OFFLINE("gpSAvdheZ0Q", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2GetMemoryInfo
    OFFLINE("26vWrPAWJfM", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2GetRoomDataExternalList
    OFFLINE("Jraxifmoet4", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2GetRoomDataInternal
    OFFLINE("5lhvOqheFBA", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2GetRoomMemberDataInternal
    OFFLINE("KC+GnHzrK2o", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2GetRoomMemberIdListLocal
    OFFLINE("vbtWT3lZBOM", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2GetRoomPasswordLocal
    OFFLINE("cgQhq3E0eGo", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2GetSignalingOptParamLocal
    OFFLINE("8btynvj0KNA", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2GetSslMemoryInfo
    OFFLINE("GyI2f9yDUXM", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2GetUserInfoListA
    OFFLINE("gQ6cUriNpgs", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2JoinRoomA
    OFFLINE("AUVfU6byg3c", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2KickoutRoomMember
    OFFLINE("uBESzz4CQws", "libSceNpMatching2", 1, "libSceNpMatching2", Ok); // sceNpMatching2RegisterRoomMessageCallback
    OFFLINE("opDpl74pi2E", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2SendRoomChatMessage
    OFFLINE("HoqTrkS9c5Q", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2SetRoomMemberDataInternal
    OFFLINE("ES3UMUWWj9U", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2SetSignalingOptParam
    OFFLINE("nNeC3F8-g+4", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2SignalingGetConnectionInfoA
    OFFLINE("wUmwXZHaX1w", "libSceNpMatching2", 1, "libSceNpMatching2", SignedOut); // sceNpMatching2SignalingGetPingInfo
    OFFLINE("kvdMF48mB3Y", "libSceNpUtility", 1, "libSceNpUtility", Ok); // sceNpBandwidthTestAbort
    OFFLINE("BYIZGKm6bO4", "libSceNpUtility", 1, "libSceNpUtility", SignedOut); // sceNpBandwidthTestGetStatus
    OFFLINE("jktww3yJXnc", "libSceNpUtility", 1, "libSceNpUtility", SignedOut); // sceNpBandwidthTestInitStart
    OFFLINE("pLr1fEQS1z8", "libSceNpUtility", 1, "libSceNpUtility", Ok); // sceNpBandwidthTestShutdown
    OFFLINE("rAOOqDAxBIk", "libSceNpUtility", 1, "libSceNpUtility", Ok); // sceNpWordFilterAbortRequest
    OFFLINE("iCq5xW5KQW4", "libSceNpUtility", 1, "libSceNpUtility", SignedOut); // sceNpWordFilterCreateRequest
    OFFLINE("6p9jvljuvsw", "libSceNpUtility", 1, "libSceNpUtility", SignedOut); // sceNpWordFilterCreateTitleCtxA
    OFFLINE("PYFS1H70bDs", "libSceNpUtility", 1, "libSceNpUtility", Ok); // sceNpWordFilterDeleteRequest
    OFFLINE("t0P5z5yuFPA", "libSceNpUtility", 1, "libSceNpUtility", Ok); // sceNpWordFilterDeleteTitleCtx
    OFFLINE("Jj4mkpFO2gE", "libSceNpUtility", 1, "libSceNpUtility", SignedOut); // sceNpWordFilterSanitizeComment
    OFFLINE("lCTCOogRbk0", "libSceVideoOut", 1, "libSceVideoOut", Unavailable); // sceVideoOutRegisterStereoBuffers
    OFFLINE("Fjc4-n1+y2g", "libkernel", 1, "libkernel", Zero); // __elf_phdr_match_addr
    OFFLINE("kbw4UHHSYy0", "libkernel", 1, "libkernel", Zero); // __pthread_cxa_finalize
    OFFLINE("crb5j7mkk1c", "libkernel", 1, "libkernel", Zero); // _is_signal_return
    OFFLINE("8OnWXlgQlvo", "libkernel", 1, "libkernel", Zero); // _sceKernelRtldThreadAtexitDecrement
    OFFLINE("Tz4RNUCBbGI", "libkernel", 1, "libkernel", Zero); // _sceKernelRtldThreadAtexitIncrement
    OFFLINE("-YTW+qXc3CQ", "libkernel", 1, "libkernel", KernelNoSys); // sceKernelInternalMemoryGetModuleSegmentInfo
    OFFLINE("Wl2o5hOVZdw", "libkernel", 1, "libkernel", Zero); // sceKernelPrintBacktraceWithModuleInfo
    OFFLINE("QKd0qM58Qes", "libkernel", 1, "libkernel", StopUnload); // sceKernelStopUnloadModule
#undef OFFLINE
}
} // namespace Libraries::OfflineStubs
