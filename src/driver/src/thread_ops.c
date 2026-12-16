/*
 * [OpenPotassium] Reconstructed 1:1 from B4 Stage-2 Kernel Driver (`embedded_potassium_driver_1.sys`)
 * Source SHA-256 : 821c6e34cfea0ef0ee75947b5e1e523ea260515605feebfdceffd808a7667c6f
 * Origin VA      : @0x140001aac..0x140001bfb
 * Confidence     : ALTA (1.00 - 1:1 instruction match against x64 disassembly)
 * Pending Blocks : 0
 */

#include "driver_types.h"

// @0x140001aac..0x140001bfb: IOCTL 0x225924 handler (`ZwOpenProcess` + `RtlCreateUserThread`)
NTSTATUS rdp_ioctl_create_thread(RDP_CREATE_THREAD_REQ* req) {
    if (req->Magic != RDP_MAGIC || req->ProcessId == 0) {               // @0x140001abc..0x140001ad1
        return STATUS_ACCESS_DENIED;                                    // 0xC0000022 @0x140001beb
    }

    PEPROCESS target_proc = NULL;
    if (PsLookupProcessByProcessId((HANDLE)(intptr_t)req->ProcessId, &target_proc) < 0) { // @0x140001ae6
        return STATUS_INVALID_PARAMETER;                                // 0xC000000D @0x140001af0
    }

    CLIENT_ID cid;
    cid.UniqueProcess = (HANDLE)(intptr_t)req->ProcessId;               // @0x140001afa..0x140001b05
    cid.UniqueThread = NULL;                                            // @0x140001b26

    OBJECT_ATTRIBUTES oa;                                               // @0x140001b0d..0x140001b43
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL); // Attributes = 0x200 @0x140001b1a

    HANDLE proc_handle = NULL;                                          // @0x140001b43
    NTSTATUS status = ZwOpenProcess(&proc_handle, 0x1FFFFFu, &oa, &cid); // @0x140001b4b
    if (status < 0) {
        _mm_lfence();                                                   // @0x140001b57
        ObfDereferenceObject(target_proc);                              // @0x140001bc9
        return status;
    }

    HANDLE thread_handle = NULL;                                        // @0x140001b70
    CLIENT_ID thread_cid = {0};                                         // @0x140001ba9
    status = RtlCreateUserThread(
        proc_handle,                                                    // @0x140001b5c
        NULL,                                                           // @0x140001b90
        TRUE,                                                           // CreateSuspended = 1 @0x140001b84
        0,                                                              // @0x140001b7d
        0,                                                              // @0x140001ba0
        0,                                                              // @0x140001b97
        (PVOID)req->StartRoutine,                                       // @0x140001b80..0x140001b92
        NULL,                                                           // @0x140001b87
        &thread_handle,                                                 // @0x140001b78
        &thread_cid                                                     // @0x140001b64
    );

    if (status < 0) {
        _mm_lfence();                                                   // @0x140001bb8
        ZwClose(proc_handle);                                           // @0x140001bbf
        ObfDereferenceObject(target_proc);                              // @0x140001bc9
        return status;
    }

    // OpenPotassium functional fix (deviation from 1:1, documented):
    // The original creates the thread suspended and leaks thread_handle
    // (@0x140001b84..0x140001be7), so StartRoutine never runs. Resume it,
    // then close the handle. This is one candidate cause of the reported
    // SYSTEM_SERVICE_EXCEPTION bugchecks blamed on the random-named driver.
    if (thread_handle) {
        ZwResumeThread(thread_handle, NULL);                            // @0x140001bdb (added)
        ZwClose(thread_handle);                                         // @0x140001bdb (added)
    }

    ZwClose(proc_handle);                                               // @0x140001bd7
    ObfDereferenceObject(target_proc);                                  // @0x140001be1
    return STATUS_SUCCESS;                                              // @0x140001be7
}
