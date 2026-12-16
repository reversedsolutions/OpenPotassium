/*
 * [OpenPotassium] Reconstructed 1:1 from B4 Stage-2 Kernel Driver (`embedded_potassium_driver_1.sys`)
 * Source SHA-256 : 821c6e34cfea0ef0ee75947b5e1e523ea260515605feebfdceffd808a7667c6f
 * Origin VA      : @0x140001fc0..0x140002003, @0x140002040..0x140002066
 * Reason Unused  : Flagged by static CFG reachability as unreachable via direct CALL edges;
 *                  reached only via internal JAE branch from CRT `memset` (@0x140001eb2 -> 0x140001fc0)
 * Confidence     : ALTA (1.00 - 1:1 instruction match against x64 disassembly)
 * Pending Blocks : 0
 */

#include "driver_types.h"
#include <emmintrin.h>

extern int rdp_init_cpu_isa_flags(void);

// @0x140002040..0x140002066: Preserves xmm0 and volatile GPRs around lazy CPU feature init
void rdp_lazy_init_cpu_isa(void) {
    // @0x140002040..0x14000205a: saves xmm0 + {rax, rcx, rdx, r8, r9}, calls sub_140001d70
    rdp_init_cpu_isa_flags();
}

// @0x140001fc0..0x140002003: ERMSB `rep stosb` tail helper branched from `memset` @0x140001eb2
void* rdp_memset_ermsb_tail(void* dst, int val, size_t len) {
    if ((g_CpuIsaFlags & 1) == 0) {             // @0x140001fc1
        rdp_lazy_init_cpu_isa();                        // @0x140001ffc
    }
    uint8_t* p = (uint8_t*)dst;
    // OpenPotassium functional fix: the original computes
    // `tail = (p + len) - aligned` without checking that `aligned` is inside
    // the buffer. For short regions that subtraction underflows and the
    // following `rep stosb` writes past the end. Clamp the prologue and only
    // store the remaining bytes from the aligned address.
    const uintptr_t aligned_addr = ((uintptr_t)p + 0x40u) & ~0x3FULL;
    const size_t prologue = (size_t)(aligned_addr - (uintptr_t)p);
    const size_t head = prologue < len ? prologue : len;
    for (size_t i = 0; i < head; ++i) {
        p[i] = (uint8_t)val;
    }
    if (len > head) {
        __stosb((uint8_t*)aligned_addr, (uint8_t)val, len - head);
    }
    return dst;                                 // @0x140001ff7
}
