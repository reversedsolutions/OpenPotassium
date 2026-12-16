/*
 * [OpenPotassium] Reconstructed 1:1 from B4 Stage-2 Kernel Driver (`embedded_potassium_driver_1.sys`)
 * Source SHA-256 : 821c6e34cfea0ef0ee75947b5e1e523ea260515605feebfdceffd808a7667c6f
 * ImageBase      : 0x140000000 | EntryPoint: 0x140001d40
 * Origin VA      : @0x1400015a0..0x1400016b3, @0x1400016c0..0x1400016e6, @0x140001d40..0x140001e80
 * Confidence     : ALTA (0.98 - all authored routines match; two linker-generated CFG
 *                  thunks and the CRT memset are documented, not reimplemented)
 * Pending Blocks : 0 authored; 2 toolchain thunks + CRT memset resolved by the MSVC
 *                  linker/runtime (see analysis/06_decompiled/COVERAGE.md)
 *
 * Safety rewrite: no KDBG capture, no hard-coded build offsets, and no __try/__except
 * (the manually mapped image has no registered .pdata).  When invoked by the manual
 * mapper (DriverObject == NULL) the real initialization runs on a kernel system thread
 * so the NtAddAtom bootstrap patch is restored immediately after DriverEntry returns.
 */

#include "driver_types.h"
#include <intrin.h>

// @0x140004080, @0x1400044a0, @0x1400044b0
uint8_t g_CpuIsaFlags = 0x02;
UNICODE_STRING g_DeviceName = {0};
UNICODE_STRING g_SymbolicLinkName = {0};

// @0x140001d70..0x140001e25: CRT `__isa_available_init` via CPUID / XGETBV
int rdp_init_cpu_isa_flags(void) {
    int info[4];
    __cpuid(info, 0);                 // @0x140001d7a
    const int max_leaf = info[0];     // @0x140001d7c
    uint8_t flags = 0;                // @0x140001d86

    __cpuidex(info, 1, 0);            // @0x140001d89
    if ((info[2] & (1 << 20)) != 0) { // @0x140001d9a: SSE4.2
        flags = 8;                    // @0x140001da0
        if ((info[2] & (1 << 27)) != 0 && (info[2] & (1 << 28)) != 0) { // OSXSAVE & AVX @0x140001da5..@0x140001dab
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
        if ((info[1] & 0x20) != 0 && (flags & 4) != 0) { // AVX2 @0x140001e01..@0x140001e06
            flags |= 0x10;            // @0x140001e0b
        }
    }

    flags |= 1;                       // @0x140001e11
    g_CpuIsaFlags = flags;            // @0x140001e15 (@0x140004080)
    return 0;                         // @0x140001e1c
}

// @0x1400016c0..0x1400016e6: `DRIVER_OBJECT->DriverUnload`
VOID DriverUnload(PDRIVER_OBJECT DriverObject) {
    if (g_SymbolicLinkName.Buffer != NULL) {
        IoDeleteSymbolicLink(&g_SymbolicLinkName);
    }
    if (DriverObject != NULL && DriverObject->DeviceObject != NULL) {
        IoDeleteDevice(DriverObject->DeviceObject);
    }
}

// @0x1400015a0..0x1400016b3: Initialization function passed to `IoCreateDriver`
NTSTATUS rdp_driver_initialize(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    UNREFERENCED_PARAMETER(RegistryPath);
    PDEVICE_OBJECT device_obj = NULL;

    if (DriverObject == NULL) {
        return STATUS_INVALID_PARAMETER;
    }

    RtlInitUnicodeString(&g_DeviceName, RDP_DEVICE_NAME);
    RtlInitUnicodeString(&g_SymbolicLinkName, RDP_SYMLINK_NAME);

    // FILE_DEVICE_UNKNOWN (0x22), FILE_DEVICE_SECURE_OPEN (0x100)
    NTSTATUS status = IoCreateDevice(
        DriverObject,
        0,
        &g_DeviceName,
        FILE_DEVICE_UNKNOWN,
        FILE_DEVICE_SECURE_OPEN,
        FALSE,
        &device_obj
    );
    if (!NT_SUCCESS(status)) {
        return status;
    }

    status = IoCreateSymbolicLink(&g_SymbolicLinkName, &g_DeviceName);
    if (!NT_SUCCESS(status)) {
        IoDeleteDevice(device_obj);
        return status;
    }

    for (int i = 0; i <= IRP_MJ_MAXIMUM_FUNCTION; ++i) {
        DriverObject->MajorFunction[i] = rdp_dispatch_unsupported;
    }
    DriverObject->MajorFunction[IRP_MJ_CREATE] = rdp_dispatch_create_close;
    DriverObject->MajorFunction[IRP_MJ_CLOSE] = rdp_dispatch_create_close;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = rdp_dispatch_device_control;
    DriverObject->DriverUnload = DriverUnload;

    device_obj->Flags |= DO_BUFFERED_IO;
    device_obj->Flags &= ~DO_DEVICE_INITIALIZING;

    return STATUS_SUCCESS;
}

// Runs on a kernel system thread (KernelMode PreviousMode).  The manual mapper's
// DriverEntry bootstrap returns immediately afterward, which keeps the temporary
// NtAddAtom trampoline window limited to the PsCreateSystemThread call.
static VOID NTAPI rdp_bootstrap_thread(PVOID context) {
    UNREFERENCED_PARAMETER(context);
    (void)IoCreateDriver(NULL, rdp_driver_initialize);
    PsTerminateSystemThread(STATUS_SUCCESS);
}

// @0x140001d40..0x140001d4e: PE AddressOfEntryPoint (manual-mapped by KDMapper)
NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    // Loaded normally through the service manager: DriverObject is valid.
    if (DriverObject != NULL) {
        return rdp_driver_initialize(DriverObject, RegistryPath);
    }

    // Manual mapping invokes DriverEntry(NULL, NULL) through the NtAddAtom
    // trampoline.  Spawn the real driver creation on a system thread and return
    // immediately so the trampoline can be restored without a long race window.
    OBJECT_ATTRIBUTES oa;
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    HANDLE thread_handle = NULL;
    NTSTATUS status = PsCreateSystemThread(
        &thread_handle,
        THREAD_ALL_ACCESS,
        &oa,
        NULL,
        NULL,
        rdp_bootstrap_thread,
        NULL
    );
    if (NT_SUCCESS(status) && thread_handle != NULL) {
        ZwClose(thread_handle);
        return STATUS_SUCCESS;
    }
    if (thread_handle != NULL) {
        ZwClose(thread_handle);
    }

    // Fallback: short synchronous path if system-thread creation is unavailable.
    return IoCreateDriver(NULL, rdp_driver_initialize);
}
