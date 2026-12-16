/*
 * [OpenPotassium] Thread creation handler for the reconstructed driver.
 *
 * Safety rewrite: the original called ZwOpenProcess with kernel-stack pointers
 * while PreviousMode was still UserMode (service probe rejection) and used an
 * untrusted StartRoutine.  The handle/lookup now runs on a system thread with
 * KernelMode PreviousMode; the start routine is validated as a user VA.
 */

#include "driver_types.h"

#define RDP_USER_ADDRESS_LIMIT 0x0000800000000000ULL

typedef struct _RDP_CREATE_THREAD_WORK {
    ULONG    ProcessId;
    uint64_t StartRoutine;
    NTSTATUS Status;
    KEVENT   Done;
} RDP_CREATE_THREAD_WORK;

static VOID NTAPI rdp_create_thread_worker(PVOID context) {
    RDP_CREATE_THREAD_WORK* work = (RDP_CREATE_THREAD_WORK*)context;

    OBJECT_ATTRIBUTES oa;
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);

    CLIENT_ID cid;
    cid.UniqueProcess = (HANDLE)(ULONG_PTR)work->ProcessId;
    cid.UniqueThread = NULL;

    HANDLE process_handle = NULL;
    NTSTATUS status = ZwOpenProcess(&process_handle, 0x1FFFFFu, &oa, &cid);
    if (NT_SUCCESS(status) && process_handle != NULL) {
        HANDLE thread_handle = NULL;
        status = RtlCreateUserThread(
            process_handle,
            NULL,
            TRUE,
            0,
            0,
            0,
            (PVOID)(ULONG_PTR)work->StartRoutine,
            NULL,
            &thread_handle,
            NULL
        );
        if (NT_SUCCESS(status) && thread_handle != NULL) {
            NTSTATUS resume_status = ZwResumeThread(thread_handle, NULL);
            if (!NT_SUCCESS(resume_status)) {
                status = resume_status;
            }
            ZwClose(thread_handle);
        } else if (NT_SUCCESS(status)) {
            status = STATUS_UNSUCCESSFUL;
        }
        ZwClose(process_handle);
    } else if (NT_SUCCESS(status)) {
        status = STATUS_UNSUCCESSFUL;
    }

    work->Status = status;
    KeSetEvent(&work->Done, IO_NO_INCREMENT, FALSE);
    PsTerminateSystemThread(STATUS_SUCCESS);
}

// IOCTL 0x225924: create a user thread in the target process.
NTSTATUS rdp_ioctl_create_thread(RDP_CREATE_THREAD_REQ* req) {
    if (req == NULL || req->Magic != RDP_MAGIC || req->ProcessId == 0) {
        return STATUS_ACCESS_DENIED;
    }
    if (req->StartRoutine == 0 || req->StartRoutine >= RDP_USER_ADDRESS_LIMIT) {
        return STATUS_INVALID_PARAMETER;
    }
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) {
        return STATUS_INVALID_DEVICE_STATE;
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

    RDP_CREATE_THREAD_WORK work;
    RtlZeroMemory(&work, sizeof(work));
    work.ProcessId = (ULONG)req->ProcessId;
    work.StartRoutine = req->StartRoutine;
    KeInitializeEvent(&work.Done, NotificationEvent, FALSE);

    OBJECT_ATTRIBUTES oa;
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    HANDLE thread_handle = NULL;
    status = PsCreateSystemThread(
        &thread_handle,
        THREAD_ALL_ACCESS,
        &oa,
        NULL,
        NULL,
        rdp_create_thread_worker,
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
    return work.Status;
}
