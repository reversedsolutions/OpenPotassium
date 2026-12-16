/*
 * [OpenPotassium] Memory and process operations for the reconstructed driver.
 *
 * Safety rewrite: the reconstructor no longer touches _MMVAD/_MMPTE internals or
 * depends on undocumented KDBG offsets.  All operations use documented kernel
 * routines in the target process context.  Allocation and thread creation run on
 * a short-lived kernel system thread so Zw* service probes see KernelMode
 * PreviousMode for kernel-stack pointers.  No __try/__except is used, because a
 * manually mapped image has no registered .pdata exception table.
 */

#include "driver_types.h"

#define RDP_USER_ADDRESS_LIMIT 0x0000800000000000ULL
#define RDP_MAX_IO_SIZE        0x40000000ULL // 1 GiB guard for caller IOCTLs

typedef struct _RDP_ALLOC_WORK {
    PEPROCESS TargetProcess;
    SIZE_T    Size;
    ULONG     AllocationType;
    ULONG     Protect;
    PVOID     BaseAddress;
    NTSTATUS  Status;
    KEVENT    Done;
} RDP_ALLOC_WORK;

static VOID NTAPI rdp_alloc_worker(PVOID context) {
    RDP_ALLOC_WORK* work = (RDP_ALLOC_WORK*)context;
    KAPC_STATE apc;

    KeStackAttachProcess(work->TargetProcess, &apc);

    PVOID base = NULL;
    SIZE_T region_size = work->Size;
    NTSTATUS status = ZwAllocateVirtualMemory(
        ZwCurrentProcess(),
        &base,
        0,
        &region_size,
        work->AllocationType,
        work->Protect
    );

    KeUnstackDetachProcess(&apc);

    work->BaseAddress = NT_SUCCESS(status) ? base : NULL;
    work->Status = status;
    KeSetEvent(&work->Done, IO_NO_INCREMENT, FALSE);

    PsTerminateSystemThread(STATUS_SUCCESS);
}

static NTSTATUS rdp_allocate_in_target(
    PEPROCESS target_process,
    SIZE_T size,
    ULONG allocation_type,
    ULONG protect,
    PVOID* out_base
) {
    if (target_process == NULL || out_base == NULL || size == 0) {
        return STATUS_INVALID_PARAMETER;
    }
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) {
        return STATUS_INVALID_DEVICE_STATE;
    }

    RDP_ALLOC_WORK work;
    RtlZeroMemory(&work, sizeof(work));
    work.TargetProcess = target_process;
    work.Size = size;
    work.AllocationType = allocation_type;
    work.Protect = protect;
    KeInitializeEvent(&work.Done, NotificationEvent, FALSE);

    OBJECT_ATTRIBUTES oa;
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);

    HANDLE thread_handle = NULL;
    NTSTATUS status = PsCreateSystemThread(
        &thread_handle,
        THREAD_ALL_ACCESS,
        &oa,
        NULL,
        NULL,
        rdp_alloc_worker,
        &work
    );
    if (!NT_SUCCESS(status)) {
        return status;
    }
    if (thread_handle == NULL) {
        return STATUS_UNSUCCESSFUL;
    }

    KeWaitForSingleObject(&work.Done, Executive, KernelMode, FALSE, NULL);
    ZwClose(thread_handle);

    if (NT_SUCCESS(work.Status)) {
        *out_base = work.BaseAddress;
    }
    return work.Status;
}

// IOCTL 0x225918: allocate target range with requested protection and return it
// through the buffered request (Reserved08).
NTSTATUS rdp_ioctl_alloc_stealth(RDP_ALLOC_STEALTH_REQ* req) {
    if (req == NULL || req->Magic != RDP_MAGIC || req->ProcessId == 0) {
        return STATUS_ACCESS_DENIED;
    }
    if (req->Size == 0 || req->Size > RDP_MAX_IO_SIZE) {
        return STATUS_INVALID_PARAMETER;
    }
    if (req->Protect == 0) {
        return STATUS_INVALID_PARAMETER;
    }

    PEPROCESS target_proc = NULL;
    NTSTATUS status = PsLookupProcessByProcessId(
        (HANDLE)(ULONG_PTR)req->ProcessId,
        &target_proc
    );
    if (!NT_SUCCESS(status) || target_proc == NULL) {
        return NT_SUCCESS(status) ? STATUS_INVALID_PARAMETER : status;
    }

    // BaseAddress is NULL, so a fresh allocation must reserve and commit.
    // The legacy UseStealthMdl flag is intentionally ignored: process VA
    // allocated here has normal VAD accounting and the requested protection.
    const ULONG alloc_type = MEM_COMMIT | MEM_RESERVE;
    PVOID out_base = NULL;
    status = rdp_allocate_in_target(
        target_proc,
        (SIZE_T)req->Size,
        alloc_type,
        req->Protect,
        &out_base
    );

    if (target_proc != NULL) {
        ObfDereferenceObject(target_proc);
    }

    req->Reserved08 = NT_SUCCESS(status) ? (uint64_t)(ULONG_PTR)out_base : 0ULL;
    return status;
}

// IOCTL 0x225914: compatibility/validation hook for the injector.  The original
// walked build-specific _MMVAD layouts and wrote protection bits without locking.
// With normal process allocations the requested protection is already set by
// ZwAllocateVirtualMemory, so this only validates the target and user VA.
NTSTATUS rdp_ioctl_protect_vad(RDP_PROTECT_VAD_REQ* req) {
    if (req == NULL || req->Magic != RDP_MAGIC || req->ProcessId == 0) {
        return STATUS_ACCESS_DENIED;
    }
    if (req->Address == 0 || req->Address >= RDP_USER_ADDRESS_LIMIT) {
        return STATUS_INVALID_PARAMETER;
    }

    PEPROCESS target_proc = NULL;
    NTSTATUS status = PsLookupProcessByProcessId(
        (HANDLE)(ULONG_PTR)req->ProcessId,
        &target_proc
    );
    if (!NT_SUCCESS(status) || target_proc == NULL) {
        return NT_SUCCESS(status) ? STATUS_INVALID_PARAMETER : status;
    }
    ObfDereferenceObject(target_proc);
    return STATUS_SUCCESS;
}

static NTSTATUS rdp_copy_target_to_caller(RDP_COPY_MEM_REQ* req) {
    if (req == NULL || req->Magic != RDP_MAGIC || req->ProcessId == 0) {
        return STATUS_ACCESS_DENIED;
    }
    if (req->Size == 0 || req->Size > RDP_MAX_IO_SIZE ||
        req->TargetAddress == 0 || req->LocalAddress == 0 ||
        req->TargetAddress >= RDP_USER_ADDRESS_LIMIT ||
        req->LocalAddress >= RDP_USER_ADDRESS_LIMIT) {
        return STATUS_INVALID_PARAMETER;
    }

    PEPROCESS target_proc = NULL;
    NTSTATUS status = PsLookupProcessByProcessId(
        (HANDLE)(ULONG_PTR)req->ProcessId,
        &target_proc
    );
    if (!NT_SUCCESS(status) || target_proc == NULL) {
        return NT_SUCCESS(status) ? STATUS_INVALID_PARAMETER : status;
    }

    SIZE_T copied = 0;
    status = MmCopyVirtualMemory(
        target_proc,
        (PVOID)(ULONG_PTR)req->TargetAddress,
        IoGetCurrentProcess(),
        (PVOID)(ULONG_PTR)req->LocalAddress,
        (SIZE_T)req->Size,
        UserMode,
        &copied
    );
    ObfDereferenceObject(target_proc);

    if (NT_SUCCESS(status) && copied != (SIZE_T)req->Size) {
        return STATUS_PARTIAL_COPY;
    }
    return status;
}

static NTSTATUS rdp_copy_caller_to_target(RDP_COPY_MEM_REQ* req) {
    if (req == NULL || req->Magic != RDP_MAGIC || req->ProcessId == 0) {
        return STATUS_ACCESS_DENIED;
    }
    if (req->Size == 0 || req->Size > RDP_MAX_IO_SIZE ||
        req->TargetAddress == 0 || req->LocalAddress == 0 ||
        req->TargetAddress >= RDP_USER_ADDRESS_LIMIT ||
        req->LocalAddress >= RDP_USER_ADDRESS_LIMIT) {
        return STATUS_INVALID_PARAMETER;
    }

    PEPROCESS target_proc = NULL;
    NTSTATUS status = PsLookupProcessByProcessId(
        (HANDLE)(ULONG_PTR)req->ProcessId,
        &target_proc
    );
    if (!NT_SUCCESS(status) || target_proc == NULL) {
        return NT_SUCCESS(status) ? STATUS_INVALID_PARAMETER : status;
    }

    SIZE_T copied = 0;
    status = MmCopyVirtualMemory(
        IoGetCurrentProcess(),
        (PVOID)(ULONG_PTR)req->LocalAddress,
        target_proc,
        (PVOID)(ULONG_PTR)req->TargetAddress,
        (SIZE_T)req->Size,
        UserMode,
        &copied
    );
    ObfDereferenceObject(target_proc);

    if (NT_SUCCESS(status) && copied != (SIZE_T)req->Size) {
        return STATUS_PARTIAL_COPY;
    }
    return status;
}

// IOCTL 0x225920: target -> caller copy (kept for ABI compatibility).
NTSTATUS rdp_ioctl_write_memory(RDP_COPY_MEM_REQ* req) {
    return rdp_copy_target_to_caller(req);
}

// IOCTL 0x22591C: caller -> target copy (used by the injector to write sections).
NTSTATUS rdp_ioctl_read_memory(RDP_COPY_MEM_REQ* req) {
    return rdp_copy_caller_to_target(req);
}
