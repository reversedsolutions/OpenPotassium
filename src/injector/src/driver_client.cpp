/*
 * [OpenPotassium] Reconstructed 1:1 from B3 Stage-2 Injector (`stage2_injector_Potassium.exe.gz`)
 * Source SHA-256 : 12fe0e2720df0f258a99ff6be63512008949cd1e2b4b551d5b9011d85602d934
 * Origin VA      : @0x1400023a0..0x140002478, @0x140002480..0x140002554,
 *                  @0x140002560..0x140002686, @0x1400196d0..0x140019c38
 * Confidence     : ALTA (0.97 - IOCTL packet fields verified against B4 handlers; 9-arg
 *                  MapDriver call and VMP decoy skips confirmed with Unicorn)
 * Pending Blocks : 0
 */

#include "injector_types.hpp"

// @0x1400023a0..0x140002478: Write target memory via IOCTL `0x22591C` (`\Device\$rdp`)
bool driver_write_memory(DriverClient* self, uint64_t dst_va, void* src_buf, uint32_t size) {
    std::lock_guard<std::mutex> lock(self->ioctl_mutex); // @0x1400023ce _Mtx_lock

#pragma pack(push, 1)
    struct {
        uint32_t magic;       // +0x00: 0x0AD02A7B (@0x140002405)
        uint32_t pid;         // +0x04 (@0x14000240d)
        uint64_t target_va;   // +0x08 (@0x140002414)
        uint32_t size;        // +0x10 (@0x140002419)
        uint32_t pad14;       // +0x14 (@0x140002401)
        void*    local_buf;   // +0x18 (@0x14000241e)
    } req{};
#pragma pack(pop)

    req.magic = 0x0AD02A7Bu;
    req.pid = self->target_pid;
    req.target_va = dst_va;
    req.size = size;
    req.local_buf = src_buf;

    const BOOL ok = DeviceIoControl(
        self->device_handle,
        0x22591Cu,                                 // @0x140002441
        &req,
        0x20u,                                     // @0x140002436
        nullptr,
        0,
        nullptr,
        nullptr
    );
    return ok != FALSE;                            // @0x140002451
}

// @0x140002480..0x140002554: Modify/Hide VAD protection via IOCTL `0x225914` (`\Device\$rdp`)
bool driver_protect_vad(DriverClient* self, uint64_t target_va) {
    std::lock_guard<std::mutex> lock(self->ioctl_mutex); // @0x1400024ab _Mtx_lock

#pragma pack(push, 1)
    struct {
        uint32_t magic;       // +0x00: 0x0AD02A7B (@0x1400024e4)
        uint32_t pid;         // +0x04 (@0x1400024ec)
        uint64_t address;     // +0x08 (@0x1400024f3)
        uint64_t reserved;    // +0x10 (@0x1400024df)
    } req{};
#pragma pack(pop)

    req.magic = 0x0AD02A7Bu;
    req.pid = self->target_pid;
    req.address = target_va;

    const BOOL ok = DeviceIoControl(
        self->device_handle,
        0x225914u,                                 // @0x140002516
        &req,
        0x18u,                                     // @0x14000250b
        nullptr,
        0,
        nullptr,
        nullptr
    );
    return ok != FALSE;
}

// @0x140002560..0x140002686: Allocate memory in target process via IOCTL `0x225918` (`\Device\$rdp`)
uint64_t driver_alloc_memory(
    DriverClient* self,
    uint64_t reserved,
    uint32_t size,
    uint32_t alloc_type,
    uint32_t prot,
    uint8_t stealth_mdl
) {
    std::lock_guard<std::mutex> lock(self->ioctl_mutex); // @0x14000258f _Mtx_lock
    struct {
        uint32_t  magic;         // +0x00: 0x0AD02A7B (@0x1400025d4)
        uint32_t  pid;           // +0x04 (@0x1400025dc)
        uint64_t  zero08;        // +0x08: OUT mapped address (buffered response)
        uint64_t  size;          // +0x10 (@0x1400025e8)
        uint32_t  prot;          // +0x18: Protect, read by B4 @FUN_140001734 param_1[6]
        uint32_t  alloc_type;    // +0x1C: AllocationType, read by B4 @FUN_140001734 param_1[7]
        uint8_t   stealth_mdl;   // +0x20 (@0x140002604)
        uint8_t   pad[7];        // +0x21..0x27
        uint64_t  reserved28;    // +0x28: unused legacy output pointer slot
    } req{};

    req.magic = 0x0AD02A7Bu;
    req.pid = self->target_pid;
    req.zero08 = 0;
    req.size = size;
    req.prot = prot;
    req.alloc_type = alloc_type;
    req.stealth_mdl = stealth_mdl;

    const BOOL ok = DeviceIoControl(
        self->device_handle,
        0x225918u,                                 // @0x140002639
        &req,
        0x30u,                                     // @0x14000262e
        &req,
        0x30u,                                     // @0x14000261c
        nullptr,
        nullptr
    );
    // The driver returns the mapped address in the buffered request at +0x08;
    // this avoids a kernel write to the caller's stack pointer.
    return ok ? req.zero08 : 0;                    // @0x14000264c..0x140002663
}

// @0x1400196d0..0x140019c38: Opens `\\.\$rdp` directly if already mapped; otherwise loads Intel BYOVD
// driver via `sub_140009d60()`, manual-maps embedded `potassium_driver.sys` (@0x14004f1e0) via `sub_140014620()`,
// wipes & deletes Intel driver (`sub_14000c460()`), polls `CreateFileW(L"\\\\.\\$rdp")` for the device,
bool driver_open_or_map_rdp(DriverClient* self) { // original: sub_1400196d0
    // @0x1400196fa..0x1400197c4: SSE2 xorstr_ `L"\\\\.\\$rdp"`
    static constexpr const wchar_t* kDeviceSymLink = L"\\\\.\\$rdp";

    // @0x1400197eb: CreateFileW(L"\\\\.\\$rdp", GENERIC_READ|GENERIC_WRITE = 0xC0000000, 3, nullptr, OPEN_EXISTING = 3, 0, nullptr)
    HANDLE h = CreateFileW(kDeviceSymLink, 0xC0000000u, 3u, nullptr, 3u, 0u, nullptr);
    self->device_handle = h;
    if (h != INVALID_HANDLE_VALUE) {               // @0x1400197f3..0x1400197fc
        return true;
    }

    // @0x140019802: Start Intel iQVW64 BYOVD session
    if (intel_byovd_load_session() < 0) { // original: sub_140009d60
        return false;
    }

    // @0x14001980b..0x140019840: Map embedded B4 driver `@0x14004f1e0`
    // Actual call has 9 args: [rsp+0x20]=destroy_header(1), [rsp+0x28..0x38]=0/0/0x1400034b0,
    // [rsp+0x40]=out_status. Args 6-8 are not read by sub_140014620.
    uint32_t driver_status = 0;
    const uint64_t mapped_drv = kdmapper_map_driver(
        g_EmbeddedPotassiumDriver,                 // @0x14004f1e0
        sizeof(g_EmbeddedPotassiumDriver),
        0,
        false,
        true,
        0,
        0,
        0x1400034b0,                               // SUB_1400034b0 (unused callback slot)
        &driver_status
    );
    intel_byovd_unload_and_wipe();                               // @0x14001984a / @0x140019856: always unload/wipe iqvw64e.sys
    if (mapped_drv == 0) {
        return false;
    }

    // DriverEntry now spawns initialization on a system thread and returns
    // immediately; poll the symlink instead of relying on one fixed sleep.
    for (int attempt = 0; attempt < 50; ++attempt) { // @0x14001985b..@0x140019942
        Sleep(100);
        h = CreateFileW(kDeviceSymLink, 0xC0000000u, 3u, nullptr, 3u, 0u, nullptr);
        self->device_handle = h;
        if (h != INVALID_HANDLE_VALUE && h != nullptr) {
            return true;
        }
    }

    // @0x140019948..0x140019c0e: SSE2 xorstr_ error dialog
    MessageBoxA(
        nullptr,
        "Driver load failed, try rebooting your system.\nContact support if the problem persists.",
        "Driver",
        MB_ICONERROR                               // 0x10 @0x140019bfd
    );
    return false;
}
