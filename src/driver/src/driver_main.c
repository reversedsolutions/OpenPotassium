/*
 * [OpenPotassium] Reconstructed 1:1 from B4 Stage-2 Kernel Driver (`embedded_potassium_driver_1.sys`)
 * Source SHA-256 : 821c6e34cfea0ef0ee75947b5e1e523ea260515605feebfdceffd808a7667c6f
 * ImageBase      : 0x140000000 | EntryPoint: 0x140001d40
 * Origin VA      : @0x1400015a0..0x1400016b3, @0x1400016c0..0x1400016e6, @0x140001d40..0x140001e80
 * Confidence     : ALTA (0.98 - all authored routines match; two linker-generated CFG
 *                  thunks and the CRT memset are documented, not reimplemented)
 * Pending Blocks : 0 authored; 2 toolchain thunks + CRT memset resolved by the MSVC
 *                  linker/runtime (see analysis/06_decompiled/COVERAGE.md)
 */

#include "driver_types.h"
#include <intrin.h>

// @0x140004080, @0x1400044a0, @0x1400044b0
uint8_t g_CpuIsaFlags = 0x02;
UNICODE_STRING g_DeviceName = {0};
UNICODE_STRING g_SymbolicLinkName = {0};

// @0x140001e50..0x140001e55: `_guard_dispatch_icall_nop`
// Exact bytes: FF E0 (`jmp rax`). This is a linker-generated CFG dispatch thunk,
// not a C function: the guarded indirect call leaves its target in RAX. The
// source-level equivalent is an indirect call through a /guard:cf-checked
// function pointer; the MSVC linker emits this thunk automatically.
// (No C body is defined here on purpose.)

// @0x140001e70..0x140001e76: Control Flow Guard check thunk
// Exact bytes: FF 25 D2 13 00 00 (`jmp qword ptr [rip+0x13D2]`), target
// 0x140003248 `__guard_check_icall_fptr`. Also linker-generated; represent it
// with the /guard:cf build option rather than a hand-written body.


// @0x140001d70..0x140001e25: CRT `__isa_available_init` via CPUID / XGETBV
int rdp_init_cpu_isa_flags(void) {
    int info[4];
    __cpuid(info, 0);                 // @0x140001d7a
    const int max_leaf = info[0];     // @0x140001d7c
    uint8_t flags = 0;                // @0x140001d86

    __cpuidex(info, 1, 0);            // @0x140001d89
    if ((info[2] & (1 << 20)) != 0) { // @0x140001d9a: SSE4.2
        flags = 8;                    // @0x140001da0
        if ((info[2] & (1 << 27)) != 0 && (info[2] & (1 << 28)) != 0) { // OSXSAVE & AVX @0x140001da5..0x140001dab
            const uint64_t xcr0 = _xgetbv(0); // @0x140001db3
            if ((xcr0 & 6) == 6) {
                flags = 0x0C;         // @0x140001dc4
            }
        }
    }

    if (max_leaf >= 7) {              // @0x140001dd3
        __cpuidex(info, 7, 0);        // @0x140001dda
        if ((info[1] & (1 << 9)) != 0) { // @0x140001deb: ERMSB
            flags |= 2;               // @0x140001de2
        }
        if ((info[1] & 0x20) != 0 && (flags & 4) != 0) { // @0x140001e01..0x140001e06: AVX2
            flags |= 0x10;            // @0x140001e0b
        }
    }

    flags |= 1;                       // @0x140001e11
    g_CpuIsaFlags = flags;            // @0x140001e15 (@0x140004080)
    return 0;                         // @0x140001e1c
}

// @0x1400016c0..0x1400016e6: `DRIVER_OBJECT->DriverUnload`
VOID DriverUnload(PDRIVER_OBJECT DriverObject) {
    // @0x1400016c9..0x1400016d0: delete \DosDevices\Global\$rdp
    IoDeleteSymbolicLink(&g_SymbolicLinkName);
    // @0x1400016d6..0x1400016df: delete device object (tail call)
    IoDeleteDevice(DriverObject->DeviceObject);
}

// @0x1400015a0..0x1400016b3: Initialization function passed to `IoCreateDriver`
NTSTATUS rdp_driver_initialize(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    UNREFERENCED_PARAMETER(RegistryPath);
    PDEVICE_OBJECT device_obj = NULL; // @0x1400015fa

    // @0x1400015ad: capture KdDebuggerDataBlock to resolve runtime PteBase
    rdp_capture_kd_block();

    // @0x1400015b2..0x1400015be: resolve OS version, EPROCESS->VadRoot offset, PDE/PTE bases
    NTSTATUS status = rdp_init_win_build_info(&g_WinBuildInfo);
    if (status < 0) {
        _mm_lfence();                 // @0x1400015c2
        return status;
    }

    // @0x1400015ca..0x1400015ef
    RtlInitUnicodeString(&g_DeviceName, RDP_DEVICE_NAME);       // @0x140002070
    RtlInitUnicodeString(&g_SymbolicLinkName, RDP_SYMLINK_NAME);// @0x140002090

    // @0x1400015f5..0x140001623: FILE_DEVICE_UNKNOWN (0x22), Characteristics = 0x100 (FILE_DEVICE_SECURE_OPEN)
    status = IoCreateDevice(
        DriverObject,
        0,
        &g_DeviceName,
        FILE_DEVICE_UNKNOWN,          // 0x22 @0x140001608
        FILE_DEVICE_SECURE_OPEN,      // 0x100 @0x140001618
        FALSE,                        // @0x14000160e
        &device_obj
    );
    if (status < 0) {
        _mm_lfence();                 // @0x1400015c2
        return status;
    }

    // @0x14000162d..0x14000163f
    status = IoCreateSymbolicLink(&g_SymbolicLinkName, &g_DeviceName);
    if (status < 0) {
        _mm_lfence();                 // @0x140001643
        IoDeleteDevice(device_obj);   // @0x14000164b
        return status;
    }

    // @0x140001655..0x140001665: initialize all 28 MajorFunction slots to sub_140001d20
    for (int i = 0; i <= IRP_MJ_MAXIMUM_FUNCTION; ++i) {
        DriverObject->MajorFunction[i] = rdp_dispatch_unsupported;
    }

    // @0x140001668..0x14000168f
    DriverObject->MajorFunction[IRP_MJ_CREATE] = rdp_dispatch_create_close;         // +0x70
    DriverObject->MajorFunction[IRP_MJ_CLOSE] = rdp_dispatch_create_close;          // +0x80
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = rdp_dispatch_device_control; // +0xE0
    DriverObject->DriverUnload = DriverUnload;                          // +0x68

    // @0x140001693..0x1400016a1: DO_BUFFERED_IO (0x4), clear DO_DEVICE_INITIALIZING (bit 7 = 0x80)
    device_obj->Flags |= DO_BUFFERED_IO;
    device_obj->Flags &= ~DO_DEVICE_INITIALIZING;

    return STATUS_SUCCESS;            // @0x1400016a6
}

// @0x140001d40..0x140001d4e: PE AddressOfEntryPoint (manual-mapped by KDMapper)
NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    UNREFERENCED_PARAMETER(DriverObject);
    UNREFERENCED_PARAMETER(RegistryPath);
    // @0x140001d40..0x140001d4e: IoCreateDriver(NULL, sub_1400015a0)
    return IoCreateDriver(NULL, rdp_driver_initialize);
}
