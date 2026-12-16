#pragma once
/*
 * [OpenPotassium] Reconstructed 1:1 from B4 Stage-2 Kernel Driver (`embedded_potassium_driver_1.sys`)
 * Source SHA-256 : 821c6e34cfea0ef0ee75947b5e1e523ea260515605feebfdceffd808a7667c6f
 * ImageBase      : 0x140000000 | File Size: 12,056 bytes
 * Origin VA      : @0x140001000..0x140002066 (.text), @0x140004000..0x1400044b8 (.data)
 * Confidence     : ALTA (1.00 - Complete 23/23 function recovery)
 * Pending Blocks : 0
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
#define IOCTL_RDP_PROTECT_VAD   0x225914u // sub_140001824 (InputBufferLen == 0x18)
#define IOCTL_RDP_ALLOC_STEALTH 0x225918u // sub_140001734 (InputBufferLen == 0x30)
#define IOCTL_RDP_READ_MEMORY   0x22591Cu // sub_1400019e8 (InputBufferLen == 0x20)
#define IOCTL_RDP_WRITE_MEMORY  0x225920u // sub_140001930 (InputBufferLen == 0x20)
#define IOCTL_RDP_CREATE_THREAD 0x225924u // sub_140001aac (InputBufferLen == 0x10)

// @0x140002070, @0x140002090
#define RDP_DEVICE_NAME   L"\\Device\\$rdp"
#define RDP_SYMLINK_NAME  L"\\DosDevices\\Global\\$rdp"

#pragma pack(push, 1)

// @0x140001824 (size = 0x18)
typedef struct _RDP_PROTECT_VAD_REQ {
    uint32_t Magic;      // +0x00: 0x0AD02A7B
    int32_t  ProcessId;  // +0x04
    uint64_t Address;    // +0x08
    uint64_t Reserved;   // +0x10
} RDP_PROTECT_VAD_REQ;

// @0x140001734 (size = 0x30)
typedef struct _RDP_ALLOC_STEALTH_REQ {
    uint32_t Magic;          // +0x00: 0x0AD02A7B
    int32_t  ProcessId;      // +0x04
    uint64_t Reserved08;     // +0x08
    uint64_t Size;           // +0x10: region size (B4 reads 8 bytes)
    uint32_t Protect;        // +0x18: read by B4 as param_1[6]
    uint32_t AllocationType; // +0x1C: read by B4 as param_1[7]
    uint8_t  UseStealthMdl;  // +0x20: 1 = NonPagedPool+MDL+VAD/NX, 0 = ZwAllocateVirtualMemory
    uint8_t  Pad[7];         // +0x21..0x27
    uint64_t* OutMappedAddr; // +0x28: pointer inside system buffer where mapped address is stored
} RDP_ALLOC_STEALTH_REQ;

// @0x140001930 (IOCTL 0x225920) & @0x1400019e8 (IOCTL 0x22591C) (size = 0x20)
typedef struct _RDP_COPY_MEM_REQ {
    uint32_t Magic;         // +0x00: 0x0AD02A7B
    int32_t  ProcessId;     // +0x04
    uint64_t TargetAddress; // +0x08 (read: src in target; write: dst in target)
    uint32_t Size;          // +0x10
    uint32_t Pad14;         // +0x14
    uint64_t LocalAddress;  // +0x18 (read: dst in caller; write: src in caller)
} RDP_COPY_MEM_REQ;

// @0x140001aac (IOCTL 0x225924) (size = 0x10)
typedef struct _RDP_CREATE_THREAD_REQ {
    uint32_t Magic;        // +0x00: 0x0AD02A7B
    int32_t  ProcessId;    // +0x04
    uint64_t StartRoutine; // +0x08
} RDP_CREATE_THREAD_REQ;

// @0x14000122c, @0x140004450 (size = 0x50)
typedef struct _RDP_WIN_BUILD_INFO {
    uint32_t BuildTag;          // +0x00: (Major<<8)|(Minor<<4)|SP or 0xA08..0x6D60
    uint32_t Reserved04;        // +0x04
    uint8_t  Initialized;       // +0x08: set to 1 @0x1400012b6
    uint8_t  Pad09[0x13];       // +0x09..0x1B
    uint32_t VadRootOffset;     // +0x1C (@0x14000446c): 0x7D8 or 0x558
    uint8_t  Pad20[0x20];       // +0x20..0x3F
    uint64_t PdeBase;           // +0x40 (@0x140004490 runtime): default 0xFFFFF6FB40000000
    uint64_t PteBase;           // +0x48 (@0x140004498 runtime): default 0xFFFFF68000000000
} RDP_WIN_BUILD_INFO;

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

NTKERNELAPI BOOLEAN NTAPI KeCapturePersistentThreadState(
    _In_ PCONTEXT ContextRecord,
    _In_opt_ PKTHREAD CurrentThread,
    _In_ ULONG BugCheckCode,
    _In_ ULONG_PTR BugCheckParameter1,
    _In_ ULONG_PTR BugCheckParameter2,
    _In_ ULONG_PTR BugCheckParameter3,
    _In_ ULONG_PTR BugCheckParameter4,
    _Out_ PVOID VirtualAddress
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

// @0x140004000..0x1400044b8: Global state defined in page_tables.c / driver_main.c
extern const uint32_t g_ProtectionTable[32];     // @0x140004000
extern uint8_t  g_CpuIsaFlags;                   // @0x140004080
extern uint8_t  g_KdBlockCapture[0x380];         // @0x1400040d0 (0x4430 = PteBase)
extern RDP_WIN_BUILD_INFO g_WinBuildInfo;        // @0x140004450
extern UNICODE_STRING g_DeviceName;              // @0x1400044a0
extern UNICODE_STRING g_SymbolicLinkName;        // @0x1400044b0

// Function declarations across modules
NTSTATUS rdp_init_win_build_info(RDP_WIN_BUILD_INFO* out_info);                       // @0x14000122c
uint64_t* rdp_get_pte_address(uint64_t virtual_address);                          // @0x1400013dc
void rdp_capture_kd_block(void);                                                   // @0x140001454
NTSTATUS rdp_find_process_vad(uint8_t* eprocess, uint64_t va, void** out_vad);     // @0x14000153c
uint32_t rdp_lookup_vad_avl(void* const* root_ptr, uint64_t vpn, void** out_vad);// @0x1400016e8

NTSTATUS rdp_alloc_stealth_mdl(void** inout_va, SIZE_T size, uint32_t win32_prot);  // @0x140001000
NTSTATUS rdp_ioctl_alloc_stealth(RDP_ALLOC_STEALTH_REQ* req);                         // @0x140001734
NTSTATUS rdp_ioctl_protect_vad(RDP_PROTECT_VAD_REQ* req);                           // @0x140001824
NTSTATUS rdp_ioctl_write_memory(RDP_COPY_MEM_REQ* req);                              // @0x140001930
NTSTATUS rdp_ioctl_read_memory(RDP_COPY_MEM_REQ* req);                              // @0x1400019e8
NTSTATUS rdp_ioctl_create_thread(RDP_CREATE_THREAD_REQ* req);                         // @0x140001aac

NTSTATUS rdp_driver_initialize(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath); // @0x1400015a0
VOID DriverUnload(PDRIVER_OBJECT DriverObject);                             // @0x1400016c0
NTSTATUS rdp_dispatch_device_control(PDEVICE_OBJECT DeviceObject, PIRP Irp);              // @0x140001c00
NTSTATUS rdp_dispatch_create_close(PDEVICE_OBJECT DeviceObject, PIRP Irp);              // @0x140001d00
NTSTATUS rdp_dispatch_unsupported(PDEVICE_OBJECT DeviceObject, PIRP Irp);              // @0x140001d20
NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath);   // @0x140001d40

#ifdef __cplusplus
}
#endif
