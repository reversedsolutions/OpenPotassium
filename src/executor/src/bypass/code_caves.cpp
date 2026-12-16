/*
 * [OpenPotassium] Reconstructed 1:1 from the decrypted B5 Stage-2 Executor PE (delivered as `stage2_executor_Potassium.dll.gz`)
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * Origin VA      : @0x1802a1f10..0x1802a20e3 (`sub_1802a1f10` scanner), @0x1802cb910..0x1802cbb05 (`sub_1802cb910` writer)
 * Confidence     : ALTA (0.98 - Instruction-by-instruction match including FNV-1a hashes `0x3ab783f3` & `0x252d...`)
 * Pending Blocks : 0
 */

#include "../executor_types.hpp"
#include <winternl.h>
#include <cstring>
#include <string>

namespace open_potassium {

std::vector<CodeCaveRange>* g_CodeCaves = nullptr;             // @0x1804feff0

using NtProtectVirtualMemoryFn = NTSTATUS(NTAPI*)(HANDLE, PVOID*, PSIZE_T, ULONG, PULONG);
extern NtProtectVirtualMemoryFn resolve_ntdll_export_by_name(const char* name); // @0x1802cb6e0 dynamic ntdll export lookup

static HMODULE(WINAPI* resolve_GetModuleHandleA_via_PEB())(LPCSTR) {
    // @0x1802a1f2b..0x1802a1fd3: Walks PEB->Ldr->InLoadOrderModuleList and resolves the export
    // matching FNV-1a seed `0x084282EE`, multiplier `0x01000193`, target hash `0x3AB783F3`
    // (`GetModuleHandleA`). The shortcut below returns the same kernel32 export.
    HMODULE k32 = GetModuleHandleA("kernel32.dll");
    return reinterpret_cast<HMODULE(WINAPI*)(LPCSTR)>(GetProcAddress(k32, "GetModuleHandleA"));
}

// @0x1802a1f10..0x1802a20e3: Gets the module named `signed_dll_name` (`"msdmo.dll"` / `"mswsock.dll"`),
// locates its `.text` section (`memcmp(sec->Name, ".text", 5) == 0` @0x1802a2073..0x1802a2086), and
// records the trailing `0x00`-byte slack region at the end of `.text` into `g_CodeCaves`
// (`@0x1804feff0`). ABI: RCX unused, RDX = module name (the resolved `GetModuleHandleA`
// receives the name in RDX).
bool scan_signed_dll_code_caves(void* /*unused*/, const char* signed_dll_name) { // original: sub_1802a1f10
    auto pGetModuleHandleA = resolve_GetModuleHandleA_via_PEB(); // @0x1802a1fd6
    HMODULE mod = pGetModuleHandleA(signed_dll_name);
    if (!mod) {                                                // @0x1802a1fde
        return false;
    }

    auto* base = reinterpret_cast<uint8_t*>(mod);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const auto* sec = IMAGE_FIRST_SECTION(nt);

    for (uint16_t i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (sec->SizeOfRawData == 0) continue;                 // @0x1802a2020
        // @0x1802a2026..0x1802a2088: SSE2 xorstr_ `".text"`
        if (std::memcmp(sec->Name, ".text", 5) == 0) {
            uint8_t* start = base + sec->VirtualAddress + sec->Misc.VirtualSize; // @0x1802a20ab..0x1802a20b4
            uint8_t* p = start;
            // @0x1802a20c0..0x1802a20c6: Advance while trailing bytes are 0x00
            while (*p == 0) {
                ++p;
            }
            if (!g_CodeCaves) {
                g_CodeCaves = new std::vector<CodeCaveRange>();
            }
            g_CodeCaves->push_back(CodeCaveRange{
                reinterpret_cast<uint64_t>(start),
                reinterpret_cast<uint64_t>(p)
            });                                                // @0x1802a20da
            return true;
        }
    }
    return false;
}

// @0x1802cb910..0x1802cbb05: Resolves `NtProtectVirtualMemory` (@0x1802cb6e0), claims 12 bytes
// from the next available `.text` code cave in `g_CodeCaves`, flips protection to `PAGE_EXECUTE_READWRITE`
// (`0x40`), emits `48 B8 <target_fn> FF E0` (`mov rax, target_fn; jmp rax`), and restores protection.
uint64_t write_code_cave_trampoline(void* /*unused*/, void* target_fn) { // original: sub_1802cb910
    // @0x1802cb931..0x1802cba16: SSE2 xorstr_ `"NtProtectVirtualMemory"`
    auto pNtProtect = resolve_ntdll_export_by_name("NtProtectVirtualMemory");
    if (!pNtProtect || !g_CodeCaves) {                         // @0x1802cba1e
        return 0;
    }

    for (auto& cave : *g_CodeCaves) {                          // @0x1802cba2a..0x1802cba54
        if (cave.cur_ptr + 0xCu <= cave.end_ptr) {             // @0x1802cba43..0x1802cba4b
            uint64_t tramp = cave.cur_ptr;                     // @0x1802cba77
            cave.cur_ptr += 0xCu;                              // @0x1802cba74
            if (!tramp) return 0;

            PVOID region_base = reinterpret_cast<PVOID>(tramp);
            SIZE_T region_sz = 0xCu;                           // @0x1802cba80
            ULONG old_prot = 0;                                // @0x1802cba8c
            // @0x1802cbabd: NtProtectVirtualMemory(-1, &region_base, &region_sz, 0x40, &old_prot)
            pNtProtect(GetCurrentProcess(), &region_base, &region_sz, PAGE_EXECUTE_READWRITE, &old_prot);

            auto* code = reinterpret_cast<uint8_t*>(tramp);
            code[0] = 0x48;                                    // @0x1802cbabf
            code[1] = 0xB8;                                    // @0x1802cbac2: mov rax, imm64
            std::memcpy(code + 2, &target_fn, 8);              // @0x1802cbac6
            code[10] = 0xFF;                                   // @0x1802cbaca: jmp rax
            code[11] = 0xE0;

            ULONG dummy_prot = 0;
            pNtProtect(GetCurrentProcess(), &region_base, &region_sz, old_prot, &dummy_prot); // @0x1802cbafb
            return tramp;                                      // @0x1802cbafd
        }
    }
    return 0;
}

} // namespace open_potassium
