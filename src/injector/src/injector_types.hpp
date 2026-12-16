#pragma once
/*
 * [OpenPotassium] Reconstructed 1:1 from B3 Stage-2 Injector (`stage2_injector_Potassium.exe.gz`)
 * Source SHA-256 : 12fe0e2720df0f258a99ff6be63512008949cd1e2b4b551d5b9011d85602d934
 * ImageBase      : 0x140000000 | OEP (CRT) -> main @0x140005890
 * Origin VA      : @0x140001010..0x14001a8ff (.text custom), @0x14003b720 (`iqvw64e.sys`), @0x14004f1e0 (`potassium_driver.sys`)
 * Confidence     : ALTA (0.97)
 * Pending Blocks : 0 (457/457 API stubs resolved; 461 callsites total incl. 2 internal trampolines)
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdint.h>
#include <mutex>
#include <string>

// @0x14003b720..0x140043e27: official Intel `iqvw64e.sys` (34,568 B,
// SHA-256: 4429f32d...) is supplied externally at configure time through
// -DPOTASSIUM_IQVW64E_PATH=<path> and embedded via the generated
// intel_driver_blob.inc. When not supplied the array is a 1-byte placeholder
// and g_EmbeddedIntelDriverSize is 0; intel_byovd_load_session() fails cleanly.
extern const uint8_t g_EmbeddedIntelDriver[];
extern const size_t g_EmbeddedIntelDriverSize;

// Embedded custom `\Device\$rdp` driver (8,192 B, SHA-256: bafc9b3e...)
// Rebuilt from src/driver - see tools/regen_embedded_potassium.py.
extern uint8_t g_EmbeddedPotassiumDriver[8192];

// @0x1400520f8: Global `DriverClient*` allocated in `main` (`0x140005a49`)
struct DriverClient {
    HANDLE     device_handle; // +0x00 (@0x1400197f0)
    uint32_t   target_pid;    // +0x08 (@0x14000240d)
    uint32_t   pad0c;         // +0x0C
    std::mutex ioctl_mutex;   // +0x10..+0x5F (`sizeof == 0x50`; +0x5C = lock count checked for 0x7FFFFFFF)
};
static_assert(sizeof(DriverClient) >= 0x10, "DriverClient header layout check");
extern DriverClient* g_DriverClient; // @0x1400520f8

// @0x140054e90: Intel Nal device handle `\\.\Nal`
extern HANDLE g_IntelDeviceHandle;   // @0x140054e90
// @0x140054e98: Kernel base of `ntoskrnl.exe`
extern uint64_t g_NtOsKrnlBase;      // @0x140054e98

// Channel / SHA-256 check (`src/injector/src/channel_check.cpp`)
bool verify_roblox_sha256_mismatch();                                                // @0x140004270

// Driver client (`src/injector/src/driver_client.cpp`)
bool driver_write_memory(DriverClient* self, uint64_t dst_va, void* src_buf, uint32_t size); // @0x1400023a0 (Write)
bool driver_protect_vad(DriverClient* self, uint64_t dst_va);                               // @0x140002480 (Protect/Hide VAD)
uint64_t driver_alloc_memory(DriverClient* self, uint64_t reserved, uint32_t size, uint32_t alloc_type, uint32_t prot, uint8_t stealth_mdl); // @0x140002560
bool driver_open_or_map_rdp(DriverClient* self);                                                // @0x1400196d0 (Open or Map Driver)

// KDMapper + BYOVD Intel (`src/injector/src/kdmapper.cpp`)
int32_t intel_byovd_load_session();                                             // @0x140009d60
bool    intel_nal_copy_memory(void* dst, void* src, uint64_t size);          // @0x14000cad0 (Nal IOCTL 0x80862007 CopyMemory)
bool    intel_write_readonly_memory(uint64_t dst, void* src, uint64_t size);       // @0x14000cb90 (WriteToReadOnlyMemory)
uint64_t kernel_ex_allocate_pool_with_tag(int pool_type, size_t size, uint32_t tag);    // @0x14000cfc0 (ExAllocatePoolWithTag)
bool    kernel_ex_free_pool(uint64_t addr);                                // @0x14000d330 (ExFreePool)
uint64_t get_kernel_module_export(uint64_t mod_base, const std::string& name);  // @0x14000d540 (GetKernelModuleExport)
bool    clear_mm_unloaded_drivers();                                             // @0x14000d810 (ClearMmUnloadedDrivers)
bool    clear_piddb_cache_table();                                             // @0x14000f1c0 (ClearPiDDBCacheTable)
bool    clear_kernel_hash_bucket_list();                                             // @0x1400109c0 (ClearKernelHashBucketList)
bool    clear_wdfilter_driver_list();                                             // @0x14000b550 (ClearWdFilterDriverList)
uint64_t find_pattern_at_kernel(uint64_t address, uint64_t length, const uint8_t* pattern, const char* mask); // @0x140010050 (FindPatternAtKernel)
uint64_t find_section_at_kernel(const char* section_name, uint64_t module_base, uint32_t* size);              // @0x1400105e0 (FindSectionAtKernel)
void    intel_byovd_unload_and_wipe();                                             // @0x14000c460 (Unload & secure-delete iqvw64e.sys)
uint64_t kdmapper_map_driver(const uint8_t* raw_pe, size_t raw_size, size_t zero2, bool free_mode, bool destroy_header, uint64_t reserved6, uint64_t reserved7, uint64_t reserved8, uint32_t* out_status); // @0x140014620 (MapDriver)
uint64_t get_kernel_module_address(const std::string& module_name);              // @0x140019510 (GetKernelModuleAddress)

// Manual mapper + PoolParty + Shellcode loader (`src/injector/src/manual_mapper.cpp`, `pe_loader_stub.cpp`)
void remote_pe_loader_shellcode(uint64_t image_base, uint32_t reason, uint64_t reserved); // @0x140004880
uint32_t* manual_map_executor_dll(uint32_t* out_err, const std::string& dll_path);     // @0x140004da0

// Process lookup (`src/injector/src/main.cpp`)
DriverClient* create_driver_client_for_process(DriverClient** out_ptr, const char* const* proc_name, const uint32_t* explicit_pid); // @0x140006280
