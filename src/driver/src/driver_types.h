#pragma once
/*
 * [OpenPotassium] Reconstructed 1:1 from B4 Stage-2 Kernel Driver (`embedded_potassium_driver_1.sys`)
 * Source SHA-256 : 821c6e34cfea0ef0ee75947b5e1e523ea260515605feebfdceffd808a7667c6f
 * ImageBase      : 0x140000000 | File Size: 12,056 bytes
 * Origin VA      : @0x140001000..0x140002066 (.text), @0x140004000..0x1400044b8 (.data)
 * Confidence     : ALTA (1.00 - Complete 23/23 function recovery)
 * Pending Blocks : 0
 *
 * Safety rewrite: all timing-dependent VAD/PTE manipulation and the undocumented
 * KDBG capture were removed. Memory management uses only documented kernel APIs
 * (`ZwAllocateVirtualMemory`, `MmCopyVirtualMemory`, `RtlCreateUserThread`).
 */

#include <ntifs.h>
#include <ntddk.h>

typedef unsigned char      uint8_t;
typedef signed char        int8_t;
typedef unsigned short     uint16_t;
typedef short              int16_t;
typedef unsigned int       uint32_t;
typedef int                int32_t;
typedef unsigned __int64   uint64_t;
typedef __int64            int64_t;
typedef ULONG_PTR          uintptr_t;
typedef LONG_PTR           intptr_t;

#ifndef STATUS_INVALID_UNWIND_TARGET
#define STATUS_INVALID_UNWIND_TARGET ((NTSTATUS)0xC0000141L)
#endif

#ifdef __cplusplus
extern "C" {
#endif

// @0x14000173f, @0x14000182e, @0x140001943, @0x1400019f8, @0x140001abc
#define RDP_MAGIC 0x0AD02A7Bu

// @0x140001c23..0x140001cc7: 5 IOCTL control codes dispatched in sub_140001c00
#define IOCTL_RDP_PROTECT_VAD   0x225914u // InputBufferLen == 0x18
#define IOCTL_RDP_ALLOC_STEALTH 0x225918u // InputBufferLen == 0x30
#define IOCTL_RDP_READ_MEMORY   0x22591Cu // InputBufferLen == 0x20 (caller -> target)
#define IOCTL_RDP_WRITE_MEMORY  0x225920u // InputBufferLen == 0x20 (target -> caller)
#define IOCTL_RDP_CREATE_THREAD 0x225924u // InputBufferLen == 0x10

// @0x140002070, @0x140002090
// The symlink must match CreateFileW(L"\\\\.\\$rdp") in the injector.
#define RDP_DEVICE_NAME   L"\\Device\\$rdp"
#define RDP_SYMLINK_NAME  L"\\DosDevices\\$rdp"

#pragma pack(push, 1)

// InputBufferLen == 0x18
typedef struct _RDP_PROTECT_VAD_REQ {
    uint32_t Magic;      // +0x00: 0x0AD02A7B
    int32_t  ProcessId;  // +0x04
    uint64_t Address;    // +0x08
    uint64_t Reserved;   // +0x10
} RDP_PROTECT_VAD_REQ;

// InputBufferLen == 0x30.  `Reserved08` is an output field: on success the
// driver writes the mapped target VA there and the buffered IOCTL returns the
// updated structure to the injector.  No kernel write to a caller pointer.
typedef struct _RDP_ALLOC_STEALTH_REQ {
    uint32_t Magic;          // +0x00: 0x0AD02A7B
    int32_t  ProcessId;      // +0x04
    uint64_t Reserved08;     // +0x08: OUT mapped address
    uint64_t Size;           // +0x10: region size
    uint32_t Protect;        // +0x18: PAGE_* protection
    uint32_t AllocationType; // +0x1C: MEM_* allocation types (normalised by driver)
    uint8_t  UseStealthMdl;  // +0x20: accepted for ABI compatibility; allocation uses process VA
    uint8_t  Pad[7];         // +0x21..0x27
    uint64_t Reserved28;     // +0x28: legacy OutMappedAddr slot; never dereferenced
} RDP_ALLOC_STEALTH_REQ;

// InputBufferLen == 0x20
typedef struct _RDP_COPY_MEM_REQ {
    uint32_t Magic;         // +0x00: 0x0AD02A7B
    int32_t  ProcessId;     // +0x04
    uint64_t TargetAddress; // +0x08 (read: src in target; write: dst in target)
    uint32_t Size;          // +0x10
    uint32_t Pad14;         // +0x14
    uint64_t LocalAddress;  // +0x18 (read: dst in caller; write: src in caller)
} RDP_COPY_MEM_REQ;

// InputBufferLen == 0x10
typedef struct _RDP_CREATE_THREAD_REQ {
    uint32_t Magic;        // +0x00: 0x0AD02A7B
    int32_t  ProcessId;    // +0x04
    uint64_t StartRoutine; // +0x08: user-mode address in target process
} RDP_CREATE_THREAD_REQ;

#pragma pack(pop)

// @0x140001d4e..0x140001d66: Undocumented ntoskrnl exports resolved via IAT thunks
NTKERNELAPI NTSTATUS NTAPI IoCreateDriver(
    _In_opt_ PUNICODE_STRING DriverName,
    _In_ PDRIVER_INITIALIZE InitializationFunction
);

NTKERNELAPI NTSTATUS NTAPI MmCopyVirtualMemory(
    _In_ PEPROCESS SourceProcess,
    _In_ PVOID SourceAddress,
    _In_ PEPROCESS TargetProcess,
    _Out_ PVOID TargetAddress,
    _In_ SIZE_T BufferSize,
    _In_ KPROCESSOR_MODE PreviousMode,
    _Out_ PSIZE_T ReturnSize
);

NTKERNELAPI NTSTATUS NTAPI ZwResumeThread(
    _In_ HANDLE ThreadHandle,
    _Out_opt_ PULONG SuspendCount
);

NTKERNELAPI NTSTATUS NTAPI RtlCreateUserThread(
    _In_ HANDLE ProcessHandle,
    _In_opt_ PSECURITY_DESCRIPTOR SecurityDescriptor,
    _In_ BOOLEAN CreateSuspended,
    _In_ ULONG StackZeroBits,
    _In_opt_ SIZE_T StackReserved,
    _In_opt_ SIZE_T StackCommit,
    _In_ PVOID StartAddress,
    _In_opt_ PVOID StartParameter,
    _Out_opt_ PHANDLE ThreadHandle,
    _Out_opt_ PCLIENT_ID ClientId
);

// @0x140004080, @0x1400044a0, @0x1400044b0: globals defined in driver_main.c
extern uint8_t  g_CpuIsaFlags;
extern UNICODE_STRING g_DeviceName;
extern UNICODE_STRING g_SymbolicLinkName;

// Function declarations across modules
NTSTATUS rdp_ioctl_alloc_stealth(RDP_ALLOC_STEALTH_REQ* req);
NTSTATUS rdp_ioctl_protect_vad(RDP_PROTECT_VAD_REQ* req);
NTSTATUS rdp_ioctl_write_memory(RDP_COPY_MEM_REQ* req);
NTSTATUS rdp_ioctl_read_memory(RDP_COPY_MEM_REQ* req);
NTSTATUS rdp_ioctl_create_thread(RDP_CREATE_THREAD_REQ* req);

NTSTATUS rdp_driver_initialize(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath);
VOID DriverUnload(PDRIVER_OBJECT DriverObject);
NTSTATUS rdp_dispatch_device_control(PDEVICE_OBJECT DeviceObject, PIRP Irp);
NTSTATUS rdp_dispatch_create_close(PDEVICE_OBJECT DeviceObject, PIRP Irp);
NTSTATUS rdp_dispatch_unsupported(PDEVICE_OBJECT DeviceObject, PIRP Irp);
NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath);

#ifdef __cplusplus
}
#endif
