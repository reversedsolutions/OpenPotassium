/*
 * [OpenPotassium] Reconstructed 1:1 from the decrypted B5 Stage-2 Executor PE (delivered as `stage2_executor_Potassium.dll.gz`)
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * Origin VA      : @0x1801f6470..0x1801f64bc (VEH), @0x1801f64c0..0x1801f6b4c (DllMain),
 *                  @0x1801f7680..0x1801f76b4 (Worker thread), @0x18022cd20..0x18022ce85 (Attach InitOnce)
 * Confidence     : ALTA (0.99 - Exact disassembly, VEH C++ throw fix, AppData directory layout & threads verified)
 * Pending Blocks : 0
 */

#include "executor_types.hpp"
#include <process.h>
#include <cstdlib>
#include <filesystem>

namespace open_potassium {

HMODULE      g_ModuleBase = nullptr;        // @0x1804f56f8
uint64_t     g_ModuleImageSize = 0;         // @0x1804f5688
std::wstring g_WorkspaceDir;                // @0x1804e5a10
std::wstring g_AutoexecDir;                 // @0x1804e59f0

static INIT_ONCE g_AttachOnce = INIT_ONCE_STATIC_INIT; // @0x1804f7098

// @0x1801f6470..0x1801f64bc: Vectored Exception Handler fixing MSVC C++ throw (`0xE06D7363`)
// exceptions thrown inside manual-mapped DLL regions (`[g_ModuleBase .. g_ModuleBase + g_ModuleImageSize]`).
// When the throw ImageBase field (`ExceptionInformation[3]` at `+0x38`) is 0 and magic (`+0x20`) is `0x1994000`,
// rewrites magic -> `0x19930520` (`EH_MAGIC_NUMBER1`) and ImageBase -> `g_ModuleBase` so stack unwinding succeeds.
LONG CALLBACK manual_map_cpp_eh_veh(PEXCEPTION_POINTERS ExceptionInfo) { // original: sub_1801f6470
    const PEXCEPTION_RECORD rec = ExceptionInfo->ExceptionRecord; // @0x1801f6470
    if (rec->ExceptionCode == 0xE06D7363u) {                      // @0x1801f6473: C++ EH
        const uint64_t throw_ip = rec->ExceptionInformation[2];   // +0x30 @0x1801f647b
        const uint64_t base = reinterpret_cast<uint64_t>(g_ModuleBase); // @0x1801f647f
        if (throw_ip >= base && throw_ip <= (base + g_ModuleImageSize)) { // @0x1801f6486..0x1801f6498
            if (rec->ExceptionInformation[0] == 0x1994000ULL &&   // +0x20 @0x1801f649a
                rec->ExceptionInformation[3] == 0ULL) {           // +0x38 @0x1801f64a6
                rec->ExceptionInformation[0] = 0x19930520ULL;     // @0x1801f64ac
                rec->ExceptionInformation[3] = base;              // @0x1801f64b4
                return EXCEPTION_CONTINUE_SEARCH;
            }
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;                             // @0x1801f64b9
}

// @0x18022d2b0..0x18022d2ef: Auth WebSocket thread started by `sub_18022cd20`
static unsigned __stdcall auth_websocket_thread_proc(void* arg) {
    auto* token = static_cast<std::string*>(arg);
    connect_auth_websocket(&g_AuthWebSocket, token);                       // @0x18022d2c3
    delete token;                                                 // @0x18022d2e3
    return 0;
}

// @0x1801f7680..0x1801f76b4: Local UI WebSocket worker thread spawned by `DllMain`
static unsigned __stdcall ui_websocket_worker_thread(void* arg) {
    connect_ui_websocket(g_UiWebSocket);                                 // @0x1801f7690
    if (arg) {
        delete static_cast<uint8_t*>(arg);                        // @0x1801f76a8
    }
    return 0;
}

// @0x18022cd20..0x18022ce85: One-time auth thread starter called on first UI `token` packet
void start_auth_websocket_once(void* /*unused*/, std::string* arg) {
    BOOL pending = FALSE;
    InitOnceBeginInitialize(&g_AttachOnce, 0, &pending, nullptr); // @0x18022cd60
    if (pending) {                                                // @0x18022cd71
        auto* token_copy = new std::string(*arg);                 // @0x18022cd93..0x18022cdb0
        unsigned tid = 0;
        uintptr_t th = _beginthreadex(nullptr, 0, &auth_websocket_thread_proc, token_copy, 0, &tid); // @0x18022cde8
        if (th) CloseHandle(reinterpret_cast<HANDLE>(th));
        InitOnceComplete(&g_AttachOnce, 0, nullptr);              // @0x18022ce35
    }
}

// @0x1801f64c0..0x1801f6b4c: Executor DLL entrypoint body, called from the CRT
// dispatch below. It stays in the namespace so it can use the module's types;
// the real entry point at the end of this file keeps the external C linkage the
// CRT links against.
BOOL dllmain_entry(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {               // @0x1801f64e9
        g_ModuleBase = hModule;                                   // @0x1801f64f2 (@0x1804f56f8)
        if (lpReserved) {
            g_ModuleImageSize = *static_cast<const uint64_t*>(lpReserved); // @0x1801f64fc (@0x1804f5688)
        }

        // @0x1801f6503..0x1801f650f: Register first-chance C++ exception fixer VEH
        AddVectoredExceptionHandler(1, &manual_map_cpp_eh_veh);

        // @0x1801f6515..0x1801f6a69: Decode `"LOCALAPPDATA"`, `"Potassium"`, `"workspace"`, `"autoexec"`
        // via SSE2 xorstr_ and ensure `%LOCALAPPDATA%\Potassium\workspace` and `%LOCALAPPDATA%\Potassium\autoexec`.
        const char* local_app = std::getenv("LOCALAPPDATA");      // @0x1801f660d
        const std::filesystem::path base_dir = std::filesystem::path(local_app ? local_app : "") / "Potassium";
        std::filesystem::create_directories(base_dir / "workspace"); // @0x1801f6714 (`0x1801f61c0`)
        g_AutoexecDir = (base_dir / "autoexec").wstring();        // @0x1801f67c2..0x1801f6856
        g_WorkspaceDir = (base_dir / "workspace").wstring();      // @0x1801f69c3..0x1801f6a57
        std::filesystem::create_directories(base_dir / "autoexec"); // @0x1801f6914 (`0x1801f61c0`)

        // @0x1801f6a6e..0x1801f6ad3: Spawn detached UI WebSocket client thread (`ws://localhost:8224`)
        unsigned tid = 0;
        uintptr_t th = _beginthreadex(nullptr, 0, &ui_websocket_worker_thread, new uint8_t(0), 0, &tid);
        if (th) CloseHandle(reinterpret_cast<HANDLE>(th));
    }
    return TRUE;                                                  // @0x1801f6ad3
}

} // namespace open_potassium

// The CRT's DllMain dispatch resolves the undecorated symbol `DllMain`. A
// namespaced definition is mangled, so the linker silently falls back to
// LIBCMT's dll_dllmain_stub.obj and the module loads without ever running the
// attach path (no UI socket, no auth socket, no overlay). Keep this wrapper at
// global scope with C linkage.
extern "C" BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason_for_call, LPVOID reserved) {
    return open_potassium::dllmain_entry(hModule, reason_for_call, reserved);
}
