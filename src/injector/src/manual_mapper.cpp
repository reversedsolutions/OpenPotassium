/*
 * [OpenPotassium] Reconstructed 1:1 from B3 Stage-2 Injector (`stage2_injector_Potassium.exe.gz`)
 * Source SHA-256 : 12fe0e2720df0f258a99ff6be63512008949cd1e2b4b551d5b9011d85602d934
 * Origin VA      : @0x140004da0..0x14000587f
 * Confidence     : ALTA (0.97 - section mapper, XOR 0xC4 decryptor, PoolParty ZwSetIoCompletion,
 *                  TP_DIRECT +0x38 callback and 0x1000 allocation type verified from disassembly)
 * Pending Blocks : 0
 */

#include "injector_types.hpp"
#include <winternl.h>
#include <cstring>
#include <filesystem>
#include <vector>

extern void read_binary_file_all(std::vector<uint8_t>* out_buf, const std::wstring& path); // @0x140003fe0
extern void utf8_to_wide_string(std::wstring* out_wide, const std::string& narrow);     // @0x140002340 / @0x140001b20

#ifndef ZwSetIoCompletion
extern "C" NTSTATUS NTAPI NtSetIoCompletion(HANDLE IoCompletionHandle, PVOID KeyContext, PVOID ApcContext, NTSTATUS IoStatus, ULONG_PTR IoStatusInformation);
#endif

// @0x140004da0..0x14000587f: Manual-maps `Potassium.dll` into Roblox using `\Device\$rdp`,
// decrypts `.rdata` on the fly with XOR `0xC4` (@0x140005175), wipes PE/NT headers (@0x140004fa5),
// writes PE loader stub (`sub_140004880`), and executes via PoolParty (`IoCompletion` + `ZwSetIoCompletion`).
uint32_t* manual_map_executor_dll(uint32_t* out_err, const std::string& dll_path) { // original: sub_140004da0
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path p(dll_path);                    // @0x140004dfb
    const fs::file_status st = fs::status(p, ec);  // @0x140004e20

    // @0x140004e27..0x140004ed9: Check file existence -> error `0x8001000A` if missing
    if (!fs::exists(st)) {
        *out_err = 0x8001000Au;                    // @0x140004ec1
        return out_err;
    }

    // @0x140004ede..0x140004f1f: Read entire `Potassium.dll` into vector (`sub_140003fe0`).
    // The original performs no empty/size check here; read failures are handled inside
    // the file helper (it throws), so no synthetic error path is added.
    std::vector<uint8_t> pe_buf;
    read_binary_file_all(&pe_buf, p.wstring());

    uint8_t* raw = pe_buf.data();                  // @0x140004f24
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(raw);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(raw + dos->e_lfanew); // @0x140004f2e

    // @0x140004f39..0x140004f44: `_time64(0); nt->FileHeader.TimeDateStamp = 0;`
    nt->FileHeader.TimeDateStamp = 0;              // @0x140004f44

    // @0x140004f48..0x140004f66: Allocate stealth MDL RWX memory in target (`UseStealthMdl = 1`)
    const uint64_t remote_base = driver_alloc_memory(
        g_DriverClient,
        0,
        nt->OptionalHeader.SizeOfImage,            // @0x140004f5b
        MEM_COMMIT | MEM_RESERVE,                  // 0x3000 @0x140004f55
        PAGE_EXECUTE_READWRITE,                    // 0x40 @0x140004f4d
        1                                          // stealth_mdl = 1 @0x140004f48
    );
    if (remote_base == 0) {
        *out_err = 0x10000u;                       // @0x140004f78
        return out_err;
    }

    // @0x140004f85..0x140004fa0: Hide/protect VAD via IOCTL `0x225914`
    if (!driver_protect_vad(g_DriverClient, remote_base)) { // original: sub_140002480
        *out_err = 0x10000u;                       // @0x140004f98
        return out_err;
    }

    // @0x140004fa5..0x140004fb5: Wipe MZ/PE signatures in local buffer and write first 0x1000 header bytes
    dos->e_magic = 0;                              // @0x140004fa5
    raw[dos->e_lfanew] = 0;                        // @0x140004fad
    raw[dos->e_lfanew + 1] = 0;                    // @0x140004fb5
    if (!driver_write_memory(g_DriverClient, remote_base, raw, 0x1000u)) { // @0x140004fcd /* original: sub_1400023a0 */
        *out_err = 0x80010001u;                    // @0x140004fd6
        return out_err;
    }

    // @0x140004fe3..0x14000522e: Map every PE section; if section name contains `".rdata"`, XOR `0xC4`
    auto* sec = IMAGE_FIRST_SECTION(nt);           // @0x140004fe3
    for (uint16_t i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (sec->SizeOfRawData == 0) {             // @0x140005001
            continue;
        }
        const std::string sec_name(reinterpret_cast<const char*>(sec->Name),
                                   strnlen(reinterpret_cast<const char*>(sec->Name), 8));
        uint8_t* src_ptr = raw + sec->PointerToRawData; // @0x140005012
        const uint64_t dst_va = remote_base + sec->VirtualAddress; // @0x14000500b

        // @0x140005042..0x1400050a9: SSE2 xorstr_ `".rdata"`
        if (sec_name.find(".rdata") != std::string::npos) {
            std::vector<uint8_t> decrypted(sec->SizeOfRawData, 0); // @0x140005105..0x140005154
            // @0x140005170..0x140005183: EXACT B5 `.rdata` decryption loop (`byte ^ 0xC4`)
            for (uint32_t j = 0; j < sec->SizeOfRawData; ++j) {
                decrypted[j] = src_ptr[j] ^ 0xC4u; // @0x140005175
            }
            if (!driver_write_memory(g_DriverClient, dst_va, decrypted.data(), sec->SizeOfRawData)) { // original: sub_1400023a0
                *out_err = 0x80010002u;            // @0x14000526b
                return out_err;
            }
        } else {
            if (!driver_write_memory(g_DriverClient, dst_va, src_ptr, sec->SizeOfRawData)) { // original: sub_1400023a0
                *out_err = 0x80010002u;            // @0x1400052b8
                return out_err;
            }
        }
    }

    // @0x140005231..0x140005266: Allocate 0x38 bytes (`MEM_COMMIT|MEM_RESERVE`, `PAGE_READWRITE = 4`, `stealth = 0`)
    const uint64_t remote_ctx_va = driver_alloc_memory(g_DriverClient, 0, 0x38u, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE, 0);
    if (remote_ctx_va == 0) {
        *out_err = 0x80010006u;                    // @0x14000525e
        return out_err;
    }

    // @0x1400052ce..0x14000539e: Populate 0x38-byte context struct & write via IOCTL `0x22591C`
#pragma pack(push, 1)
    struct {
        uint64_t image_base;          // +0x00 (@0x1400052e6)
        uint64_t image_size;          // +0x08 (@0x1400052ee)
        uint64_t zero10;              // +0x10: zeroed at @0x1400052d2..0x1400052d9
        void*    get_proc_address;    // +0x18 (@0x1400052f2 -> @0x1400340a8 IAT GetProcAddress)
        void*    load_library_a;      // +0x20 (@0x1400052fd -> @0x1400340b8 IAT LoadLibraryA)
        void*    rtl_add_fn_table;    // +0x28 (@0x140005308 -> @0x140034168 IAT RtlAddFunctionTable)
        uint64_t reserved_30;         // +0x30: zeroed, never written
    } ctx{};
#pragma pack(pop)
    ctx.image_base = remote_base;
    ctx.image_size = nt->OptionalHeader.SizeOfImage;
    ctx.get_proc_address = reinterpret_cast<void*>(&GetProcAddress);
    ctx.load_library_a = reinterpret_cast<void*>(&LoadLibraryA);
    ctx.rtl_add_fn_table = reinterpret_cast<void*>(&RtlAddFunctionTable);

    if (!driver_write_memory(g_DriverClient, remote_ctx_va, &ctx, sizeof(ctx))) { // original: sub_1400023a0
        *out_err = 0x80010003u;                    // @0x1400053b3
        return out_err;
    }

    // @0x1400053c0..0x140005467: Measure shellcode `sub_140004880` up to `0xCCCCCCCC` sentinel, alloc RX/RWX, write
    const auto* stub_bytes = reinterpret_cast<const uint8_t*>(&remote_pe_loader_shellcode);
    uint32_t stub_size = 0;
    // @0x1400053ca..0x1400053ed: scan byte-by-byte for the 0xCCCCCCCC sentinel that
    // terminates the copied stub. The original has no upper bound; the sentinel is
    // present in the embedded blob.
    while (*reinterpret_cast<const uint32_t*>(stub_bytes + stub_size) != 0xCCCCCCCCu) {
        ++stub_size;
    }
    const uint64_t remote_stub_va = driver_alloc_memory(g_DriverClient, 0, stub_size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE, 1);
    if (remote_stub_va == 0) {
        *out_err = 0x80010007u;                    // @0x140005419
        return out_err;
    }
    if (!driver_protect_vad(g_DriverClient, remote_stub_va)) { // original: sub_140002480
        *out_err = 0x10000u;                       // @0x140005439
        return out_err;
    }
    if (!driver_write_memory(g_DriverClient, remote_stub_va, const_cast<uint8_t*>(stub_bytes), stub_size)) { // original: sub_1400023a0
        *out_err = 0x80010004u;                    // @0x14000545f
        return out_err;
    }

    // @0x14000546c..0x14000550b: Write `remote_ctx_va` pointer directly into patched immediate inside `remote_stub_va + 0x18`
    uint64_t patched_ctx = remote_ctx_va;
    driver_write_memory(g_DriverClient, remote_stub_va + 0x18u, &patched_ctx, 8u);

    // @0x14000550c..0x1400055f9: Allocate 0x48-byte TP_DIRECT work item pointing to `remote_stub_va`
    // (`+0x38`, @0x140005523: rbp+8 relative to rbp-0x30)
    struct {
        uint64_t zero[7];             // +0x00..+0x37
        uint64_t callback;            // +0x38 = remote_stub_va
        uint64_t zero40;              // +0x40
    } tp_direct{};
    tp_direct.callback = remote_stub_va;
    const uint64_t remote_tp_va = driver_alloc_memory(g_DriverClient, 0, 0x48u, MEM_COMMIT, PAGE_READWRITE, 1);
    if (remote_tp_va == 0 || !driver_protect_vad(g_DriverClient, remote_tp_va)) { // original: sub_140002480
        *out_err = 0;                              // @0x140005806 (r13d = 0)
        return out_err;
    }
    if (!driver_write_memory(g_DriverClient, remote_tp_va, &tp_direct, 0x48u)) { // original: sub_1400023a0
        *out_err = 0;                              // @0x14000560d -> @0x140005806
        return out_err;
    }

    // @0x14000561a..0x1400057fb: PoolParty execution hijack:
    // OpenProcess(0x440, FALSE, pid) -> ZwQueryInformationProcess(ProcessHandleInformation = 0x33) ->
    // DuplicateHandle -> ZwQueryObject(ObjectTypeInformation = 2) -> match xorstr_ `L"IoCompletion"` ->
    // ZwSetIoCompletion(hIoComp, remote_tp_va, nullptr, 0, 0).
    HANDLE hTarget = OpenProcess(PROCESS_DUP_HANDLE | PROCESS_QUERY_INFORMATION, FALSE, g_DriverClient->target_pid); // 0x440 @0x140005620
    if (hTarget != nullptr) {
        std::vector<uint8_t> handle_info(0xF4240u, 0); // 1,000,000 B @0x140005637
        std::vector<uint8_t> obj_type(0x186A0u, 0);    // 100,000 B @0x140005644
        ULONG ret_len = 0;
        if (NtQueryInformationProcess(hTarget, static_cast<PROCESSINFOCLASS>(0x33), handle_info.data(), 0xF4240u, &ret_len) >= 0) {
            const ULONG_PTR handle_count = *reinterpret_cast<const ULONG_PTR*>(handle_info.data());
            HANDLE hIoComp = nullptr;
            // Each entry at +0x10 has stride 0x28 (5 * 8) bytes
            for (ULONG_PTR idx = 0; idx < handle_count; ++idx) {
                const HANDLE src_h = *reinterpret_cast<const HANDLE*>(handle_info.data() + 0x10 + idx * 0x28);
                HANDLE dup_h = nullptr;
                if (DuplicateHandle(hTarget, src_h, GetCurrentProcess(), &dup_h, IO_COMPLETION_ALL_ACCESS, FALSE, 0)) {
                    // @0x1400056d8: ZwQueryObject(dup_h, ObjectTypeInformation = 2, ...)
                    if (NtQueryObject(dup_h, ObjectTypeInformation, obj_type.data(), 0x186A0u, &ret_len) >= 0) {
                        const auto* us = reinterpret_cast<const UNICODE_STRING*>(obj_type.data());
                        // @0x1400056dd..0x1400057a3: SSE2 xorstr_ `L"IoCompletion"`
                        if (us->Buffer && wcscmp(us->Buffer, L"IoCompletion") == 0) {
                            hIoComp = dup_h;
                            break;
                        }
                    }
                    CloseHandle(dup_h);            // @0x1400057b9
                }
            }
            if (hIoComp != nullptr) {              // @0x1400057dc
                NtSetIoCompletion(hIoComp, reinterpret_cast<PVOID>(remote_tp_va), nullptr, 0, 0); // @0x1400057f6
                CloseHandle(hIoComp);
                CloseHandle(hTarget);
                *out_err = 0x10000u;               // @0x1400057fc
                return out_err;
            }
        }
        CloseHandle(hTarget);                      // @0x1400057d7
    }

    *out_err = 0x10000u;                           // @0x1400057fc
    return out_err;
}
