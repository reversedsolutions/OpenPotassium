#pragma once
/*
 * [OpenPotassium] Reconstructed 1:1 from the decrypted B5 Stage-2 Executor PE (delivered as `stage2_executor_Potassium.dll.gz`)
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * ImageBase      : 0x180000000 | OEP (CRT) @0x1803db2e0 -> DllMain @0x1801f64c0
 * Origin VA      : @0x1801f6000..0x1802d2000 (Main Authored Band) + @0x1800010a0..0x1800934b0 (RVA initializers) + @0x18008f4e0 (Lua)
 * Confidence     : ALTA (0.94 overall)
 * Pending Blocks : 0 (coverage catalog in `core_helpers_catalog.cpp`; no empty runtime stub)
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <stdint.h>
#include <filesystem>
#include <string>
#include <vector>

#include "scheduler/scheduler_queues.hpp"

struct lua_State;

namespace open_potassium {

// @0x1804f56f8, @0x1804f5688: Captured module base & image size from `DllMain` (`lpvReserved[0]`)
extern HMODULE  g_ModuleBase;          // @0x1804f56f8
extern uint64_t g_ModuleImageSize;     // @0x1804f5688

// @0x1804e59f0, @0x1804e5a10, @0x1804e5880: Workspace & autoexec directories (`%LOCALAPPDATA%\Potassium\...`)
extern std::wstring g_WorkspaceDir;    // @0x1804e5a10
extern std::wstring g_AutoexecDir;     // @0x1804e59f0

// @0x1804feff0: Vector of discovered RWX/RX code-cave ranges inside signed DLLs (`msdmo.dll`, `mswsock.dll`)
struct CodeCaveRange {
    uint64_t cur_ptr;                  // +0x00
    uint64_t end_ptr;                  // +0x08
};
extern std::vector<CodeCaveRange>* g_CodeCaves; // @0x1804feff0

// @0x1804fee88, @0x1804feeb0, @0x1804fe9d8: IPC WebSockets & auth token
extern void* g_UiWebSocket;            // @0x1804fee88 (`ws://localhost:8224`)
extern void* g_AuthWebSocket;          // @0x1804feeb0 (`wss://auth-3430394859384.potassium.pro`)
extern const char* g_AuthSessionToken; // @0x1804fe9d8

// @0x1804fe900..0x1804ff078: DX11 Overlay & TaskScheduler globals
extern HWND   g_GameWindow;            // @0x1804fe900
extern ID3D11Device*        g_D3DDevice;      // @0x1804f70c8
extern ID3D11DeviceContext* g_D3DContext;     // @0x1804fe908
extern ID3D11RenderTargetView* g_MainRTV;     // @0x1804fe958
extern bool   g_MenuOpen;              // @0x1804fe949
extern float  g_MenuAlpha;             // @0x1804fe920

// Auth (`src/executor/src/auth/auth_client.cpp`)
void        raise_fatal_auth_hard_error();                                   // @0x1801fdeb0 (NtRaiseHardError fatal)
void        show_auth_error_dialog(int err_code);                       // @0x1801fff50 (13 MBA wide error dialogs)
std::wstring read_registry_wide_string(HKEY root, const std::wstring& val); // @0x1801fb010 (RegGetValueW)
std::string read_physical_drive_serial(uint32_t drive_idx);                 // @0x1801fb810 (PhysicalDrive0 serial)
std::string build_composite_hwid();                                   // @0x1801fbd50 (Composite HWID fingerprint)
// Missing .rdata inputs @0x180493B00/B10/B20 and low dword of @0x1804940A0.
void        set_hwid_seed_constants(std::uint32_t rdata_b00, std::uint32_t rdata_b10,
                                    std::uint32_t rdata_b20, std::uint32_t mask_40a0);
void        handle_auth_ws_message(void* ctx, void* msg);               // @0x18020bc00 (AES/HMAC challenge-response)
void        connect_auth_websocket(void* ws_ptr, std::string* token);   // @0x18021af00 (TLS WebSocket client)
std::string read_machine_guid_str();                                   // @0x180281390 (MachineGuid for gethwid)

// IPC (`src/executor/src/ipc/ui_websocket.cpp`)
void        handle_ui_ws_message(const void* msg);                    // @0x18022ae80 (WS message dispatcher)
void        connect_ui_websocket(void* ws_slot);                      // @0x18022c2e0 (Connect ws://localhost:8224)

// Code-cave bypass (`src/executor/src/bypass/code_caves.cpp`)
bool        scan_signed_dll_code_caves(void* unused, const char* signed_dll_name); // @0x1802a1f10 (PE .text RX scanner)
uint64_t    write_code_cave_trampoline(void* unused, void* target_fn);      // @0x1802cb910 (Write 12B rax jmp trampoline)

// Task scheduler, Luau compiler & execution (`src/executor/src/scheduler/task_scheduler.cpp`)
void        start_auth_websocket_once(void* unused, std::string* arg);     // @0x18022cd20 (InitOnceBeginInitialize attach)
void        attach_to_roblox_datamodel();                                   // @0x1802ccaf0 (Main attach)
void        hook_renderjob_swapchain();                                   // @0x1802c5ff0 (RenderJob vtable hook)
void        renderjob_scheduler_tick(lua_State* L);                       // @0x1802cef30 (RenderJob tick dispatcher)
int         schedule_thread_resume(void* unused, lua_State* thread, int nargs, bool is_error); // @0x1802cda80

// A value transferred from another Lua thread into a queued script.
// `ExecutorScriptArg`, `PendingScriptNode` and `PendingScriptQueue` are
// defined once in scheduler/scheduler_queues.hpp (included above) so that
// task_scheduler.cpp and luau_runtime_bridge.cpp share one definition.

// Queue a script for the next scheduler tick. Thread-safe; the state defaults
// to the active executor VM when `state` is null.
void        queue_executor_script(lua_State* state, std::string source,
                                  std::vector<ExecutorScriptArg> args = {});
lua_State*  get_executor_lua_state();
void        set_executor_lua_state(lua_State* state);

// Reinitialization hooks shared with the scheduler / overlay.
void        reset_executor_queues();                                      // clear pending/task/cleanup queues
void        close_executor_websockets();                                  // stop UI/auth WebSocket clients
void        send_ui_standard_output(const char* level, const std::string& text); // @0x18029f320 packet sender
void        forward_redirect_error(const char* message);                  // gated RedirectErrors forwarding
void        clear_drawing_cache();                                       // drop Drawing objects + immediate queue
void        render_drawing_frame(lua_State* L);                          // draw cached objects this frame
bool        forget_drawing_object(void* object);                         // remove + delete a Drawing object
void        register_drawing_external(void* object);                     // add an externally-created Drawing object
uintptr_t   get_active_datamodel_state();                                   // @0x1802ce080 (DataModel state: 0 / 1 / pointer)
void        reinitialize_on_datamodel_change(uintptr_t datamodel);                // @0x1802cc4a0 (Reinitialize on DataModel change)
bool        is_valid_userspace_ptr(void* pointer);                      // @0x1802ce130 (Readable-range probe)
// `sub_18029d220` is declared and defined in task_scheduler.cpp; its by-value
// std::string/std::vector signature needs the local ScriptArg type.
std::string* decode_rsb1_bytecode_container(void* unused, std::string* out, std::string data); // @0x1802cdc60 (RSB1 container decode)
std::string* compile_luau_with_rsb1_encoder(void* unused, std::string* out, std::string source); // @0x1802cdf30 (Luau::compile + RSB1 encoder)
void        set_luau_thread_identity(lua_State* L, int32_t identity);     // @0x1802d0110 (Identity 1..12 -> Capabilities bitmask)
lua_State*  setup_executor_lua_thread(lua_State* base_state);              // @0x1802d02d0 (Executor thread setup)

// Environment registrar (`src/executor/src/environment/registry.cpp`)
void        register_all_luau_apis(lua_State* L);                       // @0x18022dc60

// DX11 Overlay (`src/executor/src/overlay/dx11_imgui.cpp`)
HRESULT     STDMETHODCALLTYPE dx11_present_hook(IDXGISwapChain* sc, UINT sync, UINT flags); // @0x1802c4b40 Present
HRESULT     STDMETHODCALLTYPE dx11_resize_buffers_hook(IDXGISwapChain* sc, UINT count, UINT w, UINT h, DXGI_FORMAT fmt, UINT flags); // @0x1802c5e80 ResizeBuffers
void        render_explorer_properties_overlay();                                   // @0x1802bc340 Explorer / Properties / ScriptView
void        render_potassium_overlay_window(bool* open_flag);                    // @0x1802ca6f0 Internal ImGui Script Editor

} // namespace open_potassium
