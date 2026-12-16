/*
 * [OpenPotassium] Reconstructed 1:1 from B4 Stage-2 Kernel Driver (`embedded_potassium_driver_1.sys`)
 * Source SHA-256 : 821c6e34cfea0ef0ee75947b5e1e523ea260515605feebfdceffd808a7667c6f
 * Origin VA      : @0x14000122c..0x1400013d9, @0x1400013dc..0x140001453,
 *                  @0x140001454..0x140001539, @0x14000153c..0x14000159c, @0x1400016e8..0x140001732
 * Confidence     : ALTA (1.00 - 1:1 instruction match against x64 disassembly)
 * Pending Blocks : 0
 */

#include "driver_types.h"
#include <string.h>

// @0x140004000..0x140004080: Maps index [0..31] (_MMVAD_FLAGS.Protection) <-> Win32 PAGE_* bitmasks
const uint32_t g_ProtectionTable[32] = {
    0x001, 0x002, 0x010, 0x020, 0x004, 0x008, 0x040, 0x080,
    0x001, 0x202, 0x210, 0x220, 0x204, 0x208, 0x240, 0x280,
    0x001, 0x102, 0x110, 0x120, 0x104, 0x108, 0x140, 0x180,
    0x001, 0x402, 0x410, 0x420, 0x404, 0x408, 0x440, 0x480
};

// @0x1400040d0..0x14000444F: KDDEBUGGER_DATA64 window (+0x360 == @0x140004430 PteBase)
uint8_t g_KdBlockCapture[0x380] = {0};

// @0x140004450..0x14000449F
RDP_WIN_BUILD_INFO g_WinBuildInfo = {0};

// @0x140001454..0x140001539: Captures kernel triage block via KeCapturePersistentThreadState
// and copies 0x380 bytes from [pool + 0x2080] into g_KdBlockCapture (@0x1400040d0) so
// g_KdBlockCapture[0x360] (@0x140004430) yields dynamic KASLR MmPteBase.
void rdp_capture_kd_block(void) { // original: sub_140001454
    CONTEXT ctx;
    memset(&ctx, 0, 0x4D0);                     // @0x14000146a
    ctx.ContextFlags = 0x10000B;                // @0x140001474: CONTEXT_AMD64 | CONTROL | INTEGER | SEGMENTS
    RtlCaptureContext(&ctx);                    // @0x14000147c

    // @0x140001482..0x14000148f: Tag 'pavs' (0x73766170), 256 KiB NonPagedPool
    uint8_t* pool = (uint8_t*)ExAllocatePoolWithTag(NonPagedPool, 0x40000, 0x73766170u);
    if (!pool) {
        return;                                 // @0x14000149d
    }

    // @0x1400014a8..0x1400014c1
    KeCapturePersistentThreadState(&ctx, NULL, 0, 0, 0, 0, 0, pool);

    // @0x1400014cb..0x140001525: copy 7 * 0x80 = 0x380 bytes from pool+0x2080 -> @0x1400040d0
    memcpy(g_KdBlockCapture, pool + 0x2080, 7u * 0x80u);

    // @0x14000152a
    ExFreePoolWithTag(pool, 0);
}

// @0x14000122c..0x1400013d9: Resolves OS build tag, EPROCESS->VadRoot offset, and PTE/PDE bases
NTSTATUS rdp_init_win_build_info(RDP_WIN_BUILD_INFO* out_info) {
    RTL_OSVERSIONINFOEXW ver;                   // @0x14000123a ([rsp+0x20], size 0x11C)
    memset(&ver.dwMajorVersion, 0, 0x118);      // @0x140001245
    if (!out_info) {
        return STATUS_INVALID_UNWIND_TARGET;    // 0xC0000141 @0x14000124f
    }

    memset(out_info, 0, 0x50);                  // @0x140001262
    out_info->PdeBase = 0xFFFFF6FB40000000ULL;  // @0x140001279 (+0x40 -> @0x140004490)
    out_info->PteBase = 0xFFFFF68000000000ULL;  // @0x14000128c (+0x48 -> @0x140004498)
    ver.dwOSVersionInfoSize = 0x11C;            // @0x140001271

    NTSTATUS st = RtlGetVersion((PRTL_OSVERSIONINFOW)&ver); // @0x140001290
    if (st != STATUS_SUCCESS) {
        return st;                              // @0x140001298
    }

    uint32_t ver_tag = (((ver.dwMajorVersion << 4) | ver.dwMinorVersion) << 4) | ver.wServicePackMajor;
    out_info->Initialized = 1;                  // @0x1400012b6
    out_info->BuildTag = ver_tag;               // @0x1400012ba

    if (ver_tag == 0xA00) {                     // @0x1400012bc (Windows 10/11 Major 10, Minor 0)
        switch (ver.dwBuildNumber) {            // @0x1400012c8..0x14000135f
            case 0x4A61: // 19041 (20H1)
                out_info->BuildTag = 0xA08;     // @0x1400012d3
                out_info->VadRootOffset = 0x7D8;// @0x1400012dd
                break;
            case 0x4A62: // 19042 (20H2)
                out_info->BuildTag = 0xA09;     // @0x1400012ef
                out_info->VadRootOffset = 0x7D8;// @0x1400012dd
                break;
            case 0x4A64: // 19044 (21H2)
            case 0x4A65: // 19045 (22H2)
            case 0x55F0: // 22000 (Win11 21H2)
            case 0x585D: // 22621 (Win11 22H2)
            case 0x5867: // 22631 (Win11 23H2)
                out_info->BuildTag = ver.dwBuildNumber; // @0x140001300
                out_info->VadRootOffset = 0x7D8;        // @0x1400012dd
                break;
            case 0x65F4: // 26100 (Win11 24H2)
            case 0x6658: // 26200 (Win11 25H2)
            case 0x66BC: // 26300
            case 0x6D60: // 28000 (Canary)
                out_info->BuildTag = ver.dwBuildNumber; // @0x140001335
                out_info->VadRootOffset = 0x558;        // @0x140001337
                break;
            default:
                return STATUS_NOT_SUPPORTED;            // 0xC00000BB @0x14000135a
        }
    } else if (ver_tag < 0xA01) {               // @0x140001365
        goto check_bases;
    }

    // @0x14000136d..0x14000139f: derive PDE base from dynamic KDBG PteBase (@0x140004430)
    {
        uint64_t pte_base = *(const uint64_t*)(g_KdBlockCapture + 0x360); // @0x140004430
        out_info->PteBase = pte_base;           // @0x140001381
        out_info->PdeBase = (pte_base & 0xFFFFFF8000000000ULL) | ((pte_base >> 9) & 0x7FFFFFFFFFULL); // @0x14000139f
    }

check_bases:
    // @0x1400013a6..0x1400013cf
    if (out_info->PdeBase < 0xFFFF080000000000ULL || out_info->PteBase < 0xFFFF080000000000ULL) {
        return STATUS_UNSUCCESSFUL;             // 0xC0000001 @0x1400013cb
    }
    return out_info->VadRootOffset != 0 ? STATUS_SUCCESS : 0xC000A004; // @0x1400013bc..0x1400013c4
}

// @0x1400013dc..0x140001453: Returns PTE pointer for `virtual_address` after verifying valid PDE
uint64_t* rdp_get_pte_address(uint64_t virtual_address) {
    // OpenPotassium functional fix (deviation from 1:1, documented):
    // refuse to form PDE/PTE pointers outside the canonical kernel half.
    // If the KDBG capture failed, PdeBase/PteBase can be 0 or stale and
    // the original's unconditional dereference (@0x140001403/@0x14000142d)
    // bugchecks. Callers must NULL-check the result (see memory_ops.c).
    if (g_WinBuildInfo.PteBase < 0xFFFF800000000000ULL ||
        g_WinBuildInfo.PdeBase < 0xFFFF800000000000ULL) {
        return NULL;
    }
    const uint64_t pde_index_off = (virtual_address >> 18) & 0x3FFFFFF8ULL; // @0x1400013df..0x1400013e3
    if ((int32_t)g_WinBuildInfo.BuildTag < 0xA01) {                         // @0x1400013e9
        const uint8_t* pde = (const uint8_t*)(0xFFFFF6FB40000000ULL + pde_index_off); // @0x14000141e
        // The original reads the PDE unconditionally. A stale or unmapped
        // legacy PdeBase makes that read a bugcheck, so probe first.
        if (!MmIsAddressValid((PVOID)pde)) {
            return NULL;
        }
        if ((int8_t)(*pde) < 0) {                                           // @0x14000142d: LargePage / non-canonical sign bit check
            return (uint64_t*)virtual_address;
        }
        return (uint64_t*)(((virtual_address >> 9) & 0x7FFFFFFFF8ULL) - 0x98000000000ULL); // @0x140001431..0x14000144f
    }

    const uint8_t* pde = (const uint8_t*)(g_WinBuildInfo.PdeBase + pde_index_off); // @0x1400013f5
    if (!MmIsAddressValid((PVOID)pde)) {
        return NULL;
    }
    if ((int8_t)(*pde) < 0) {                                               // @0x140001403
        return (uint64_t*)virtual_address;
    }
    return (uint64_t*)(g_WinBuildInfo.PteBase + ((virtual_address >> 9) & 0x7FFFFFFFF8ULL)); // @0x140001405..0x140001416
}

// @0x1400016e8..0x140001732: Binary search over AVL VAD tree (`StartingVpn` +0x18, `EndingVpn` +0x1C)
// Returns: 0 = empty tree, 1 = found (`*out_vad = node`), 2 = left leaf, 3 = right leaf
uint32_t rdp_lookup_vad_avl(void* const* root_ptr, uint64_t vpn, void** out_vad) { // original: sub_1400016e8
    uint8_t* node = (uint8_t*)(*root_ptr);      // @0x1400016e8
    if (!node) {
        return 0;                               // @0x1400016f0
    }

    uint32_t res;
    for (;;) {
        const uint32_t start_vpn = *(const uint32_t*)(node + 0x18); // @0x1400016f3
        if (vpn < start_vpn) {                  // @0x1400016f7
            uint8_t* left = *(uint8_t**)node;   // @0x1400016fc
            if (!left) {
                res = 2;                        // @0x140001704
                break;
            }
            node = left;                        // @0x14000171d
            continue;
        }
        const uint32_t end_vpn = *(const uint32_t*)(node + 0x1C);   // @0x14000170b
        if (vpn > end_vpn) {                    // @0x14000170f
            uint8_t* right = *(uint8_t**)(node + 8); // @0x140001714
            if (!right) {
                res = 3;                        // @0x140001722
                break;
            }
            node = right;                       // @0x14000171d
            continue;
        }
        res = 1;                                // @0x140001729
        break;
    }

    *out_vad = node;                            // @0x14000172e
    return res;
}

// @0x14000153c..0x14000159c: Resolves MMVAD node for `va` inside `eprocess`
NTSTATUS rdp_find_process_vad(uint8_t* eprocess, uint64_t va, void** out_vad) {
    if (!eprocess || !out_vad) {                // @0x14000154b..0x140001553
        return STATUS_INVALID_PARAMETER;        // 0xC000000D @0x14000158c
    }
    void* vad_root = *(void**)(eprocess + g_WinBuildInfo.VadRootOffset); // @0x140001555..0x140001567
    void* found = vad_root;
    if (rdp_lookup_vad_avl(&found, va >> 12, &found) == 1) { // @0x14000156f /* original: sub_1400016e8 */
        *out_vad = found;                       // @0x140001579
        return STATUS_SUCCESS;                  // @0x140001546
    }
    return STATUS_NOT_FOUND;                    // 0xC0000225 @0x140001583
}
