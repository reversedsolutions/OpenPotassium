/*
 * [OpenPotassium] Reconstructed 1:1 from B3 Stage-2 Injector (`stage2_injector_Potassium.exe.gz`)
 * Source SHA-256 : 12fe0e2720df0f258a99ff6be63512008949cd1e2b4b551d5b9011d85602d934
 * Origin VA      : @0x140005890..0x140005df5 (`main`), @0x140006280..0x1400065ba
 * Confidence     : ALTA (0.98 - Exact x64 disassembly match + Unicorn-decoded xorstr_)
 * Pending Blocks : 0
 */

#ifdef UNICODE
#undef UNICODE
#endif
#include "injector_types.hpp"
#include <tlhelp32.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// @0x1400520f8
DriverClient* g_DriverClient = nullptr;

// Helper formatting error code (`@0x140005f60` int32_t/hex formatter)
extern std::string format_inject_error_code(uint32_t err_code); // @0x140005f60

// @0x140006280..0x14000642d: Finds `RobloxPlayerBeta.exe` (or uses explicit PID if nonzero)
// and allocates `DriverClient` (sizeof = 0x60). The inlined `std::mutex` constructor writes
// +0x10 = 2, +0x58 = 0xFFFFFFFF and +0x5C = 0 (not a device handle).
DriverClient* create_driver_client_for_process(DriverClient** out_ptr, const char* const* proc_name, const uint32_t* explicit_pid) { // original: sub_140006280
    auto* client = new DriverClient{};             // @0x1400062bb (0x60 bytes zeroed)
    const std::string proc_name_str(*proc_name);   // @0x1400062fe std::string ctor

    const uint32_t pid_in = *explicit_pid;         // @0x1400062e2
    if (pid_in != 0) {                             // @0x14000633e
        client->target_pid = pid_in;               // @0x140006342
        *out_ptr = client;
        return *out_ptr;
    }

    // @0x14000634a..0x1400063f7: CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS = 2, 0)
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32 pe{};
        pe.dwSize = sizeof(pe);                    // 0x130 @0x140006376
        if (Process32First(snap, &pe)) {
            do {
                if (proc_name_str == pe.szExeFile) { // @0x1400063c9 length + memcmp
                    client->target_pid = pe.th32ProcessID;
                    break;
                }
            } while (Process32Next(snap, &pe));
        }
        CloseHandle(snap);
    }

    *out_ptr = client;
    return *out_ptr;
}

// @0x140005890..0x140005df5: Injector `main`
int main(int argc, char** argv) {
    uint32_t explicit_pid = 0;                     // @0x1400058c2 ([rsp+0x28])

    // @0x1400058c7..0x14000595f: parse optional PID argument via `std::stoul(argv[1])`
    if (argc > 1) {
        explicit_pid = std::stoul(argv[1]);        // @0x14000592b (strtoul base 10)
    }

    // @0x14000596e..0x140005a49: SSE2 xorstr_ `"RobloxPlayerBeta.exe"`
    const char* target_exe = "RobloxPlayerBeta.exe";
    DriverClient* client_tmp = nullptr;
    create_driver_client_for_process(&client_tmp, &target_exe, &explicit_pid);
    g_DriverClient = client_tmp;                   // @0x140005a54 (@0x1400520f8)

    // @0x140005a8d..0x140005a9b: Verify Roblox installation channel & binary SHA-256 whitelist
    if (verify_roblox_sha256_mismatch()) { // original: sub_140004270
        return 5;                                  // @0x140005a96
    }

    // @0x140005aa0..0x140005aae: Open `\\.\$rdp` or load `\Device\$rdp` via BYOVD KDMapper
    if (!driver_open_or_map_rdp(g_DriverClient)) { // original: sub_1400196d0
        return 1;                                  // @0x140005dc5
    }

    // @0x140005ab4..0x140005b95: SSE2 xorstr_ `"bin\\Potassium.dll"` -> manual map + PoolParty
    uint32_t err_code = 0;
    const std::string dll_path = "bin\\Potassium.dll";
    manual_map_executor_dll(&err_code, dll_path);            // @0x140005b95

    // @0x140005ba4..0x140005dca: If bit 31 set (`(int32_t)err_code < 0`), format error and display MessageBoxA
    if ((static_cast<int32_t>(err_code) >> 31) != 0) {
        // @0x140005bb5..0x140005d3a: SSE2 xorstr_ `"Potassium ran into an error while trying to inject:\n\n"`
        const std::string full_msg =
            std::string("Potassium ran into an error while trying to inject:\n\n") +
            format_inject_error_code(err_code);
        MessageBoxA(nullptr, full_msg.c_str(), nullptr, 0); // @0x140005db6
        return 1;
    }

    return 0;                                      // @0x140005dcc
}
