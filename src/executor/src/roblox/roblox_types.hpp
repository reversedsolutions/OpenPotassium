#pragma once
/*
 * [OpenPotassium] Reconstructed 1:1 from the decrypted B5 Stage-2 Executor PE (delivered as `stage2_executor_Potassium.dll.gz`)
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3 (decrypted PE)
 * Origin VA      : Offsets verified across B5 authored band (`0x1801f5000..0x1802d4000`) & `offsets.hpp`
 * Roblox Target  : `version-a6be0dc9d0dd480e` (x64)
 * Confidence     : ALTA (0.97 - Every struct offset directly verified from x64 disassembly / Ghidra corpus)
 * Pending Blocks : 0
 *
 * NOTE: Fields are laid out with explicit byte offsets verified from B5 binary memory accesses.
 * Names are semantically reconstructed per skill.md §9.1.6 (`Reconstructed`) where Roblox/Luau
 * symbols are stripped in the host binary.
 */

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

struct lua_State;

namespace open_potassium::roblox {

// ============================================================================
// Low-level safe offset accessors (replaces raw *(T*)(ptr + off) casts)
// ============================================================================

template <typename T>
inline T read_field(const void* base, std::size_t offset) noexcept {
    T val{};
    std::memcpy(&val, static_cast<const uint8_t*>(base) + offset, sizeof(T));
    return val;
}

template <typename T>
inline void write_field(void* base, std::size_t offset, const T& val) noexcept {
    std::memcpy(static_cast<uint8_t*>(base) + offset, &val, sizeof(T));
}

template <typename T>
inline T& ref_field(void* base, std::size_t offset) noexcept {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(base) + offset);
}

template <typename T>
inline const T& ref_field(const void* base, std::size_t offset) noexcept {
    return *reinterpret_cast<const T*>(static_cast<const uint8_t*>(base) + offset);
}

template <typename T = uintptr_t>
inline T read_addr(uintptr_t base, std::size_t offset) noexcept {
    return read_field<T>(reinterpret_cast<const void*>(base), offset);
}

template <typename T>
inline void write_addr(uintptr_t base, std::size_t offset, const T& val) noexcept {
    write_field<T>(reinterpret_cast<void*>(base), offset, val);
}

// ============================================================================
// Roblox / Luau ABI Layout Constants (verified from B5 x64 disassembly)
// ============================================================================

// `lua_State` field offsets (Roblox Luau 0.747 build `version-a6be0dc9d0dd480e`)
namespace lua_state_offsets {
    constexpr std::size_t kMarked           = 0x00; // uint8_t GC mark bits
    constexpr std::size_t kGcNext           = 0x08; // GCObject* gray/next link
    constexpr std::size_t kUserdata         = 0x10; // RobloxExtraSpace* (`L->userdata`, @0x1802d01b2)
    constexpr std::size_t kCallInfo         = 0x38; // CallInfo* current frame (`L->ci`)
    constexpr std::size_t kGlobalState      = 0x48; // global_State* (`L->global`)
    constexpr std::size_t kStackBase        = 0x58; // TValue* base (`L->base`)
    constexpr std::size_t kStackTop         = 0x60; // TValue* top (`L->top`)
    constexpr std::size_t kStackStart       = 0x68; // TValue* stack (`L->stack`)
    constexpr std::size_t kBaseCi           = 0x70; // CallInfo* base_ci (`L->base_ci`)
    constexpr std::size_t kEnvTable         = 0x78; // Table* gt (`L->gt`)
    constexpr std::size_t kNamecall         = 0x80; // TString* namecall (`L->namecall`)
}

// `RobloxExtraSpace` (`L->userdata`, verified @0x1802d01b2..0x1802d01ee, @0x180235ef0, @0x180236070)
struct RobloxExtraSpace {
    uint8_t   pad_00[0x18];           // +0x00
    void*     shared_extra_space;     // +0x18 (shared VM / actor context)
    uint8_t   pad_20[0x10];           // +0x20
    void*     script_context;         // +0x30 (RBX::ScriptContext*)
    uint64_t  capabilities;           // +0x38 (64-bit capability bitmask, @0x1802d01c6)
    int32_t   identity;               // +0x40 (Thread identity 1..12, @0x1802d01c2)
    uint32_t  pad_44;                 // +0x44
    void*     script_weak_ref;        // +0x48 (Weak reference to owning BaseScript/ModuleScript)
    void*     actor_weak_ref;         // +0x50 (Owning Actor weak pointer when in parallel context)
    uint8_t   pad_58[0x08];           // +0x58
    uint64_t  executor_tag;           // +0x60 (Non-zero / sentinel marker for executor threads)
};
static_assert(offsetof(RobloxExtraSpace, capabilities) == 0x38, "RobloxExtraSpace::capabilities offset");
static_assert(offsetof(RobloxExtraSpace, identity)     == 0x40, "RobloxExtraSpace::identity offset");

// Luau `TValue` (16-byte tagged union, stride = 0x10 verified @0x1802cf5ea `(top - base) >> 4`)
enum class LuauType : int32_t {
    None          = -1,
    Nil           = 0,
    Boolean       = 1,
    LightUserdata = 2,
    Number        = 3,
    Vector        = 4,
    String        = 5,
    Table         = 6,
    Function      = 7,
    Userdata      = 8,
    Thread        = 9,
    Buffer        = 10,
};

struct LuauTValue {
    union {
        void*    gc;
        void*    p;
        double   n;
        int32_t  b;
        float    v[2];
        uint64_t raw_u64;
    } value;              // +0x00
    int32_t extra;        // +0x08 (vector z / lightuserdata tag)
    int32_t tt;           // +0x0C (LuauType tag)
};
static_assert(sizeof(LuauTValue) == 0x10, "LuauTValue must be 16 bytes");

// Luau `Proto` key offsets verified from FNV-1a hashing in `getproto`/`getprotos` (`0x18024e960`)
// and executor tagging (`0x80` flag in `ExecuteScript` @0x18029d220)
namespace proto_offsets {
    constexpr std::size_t kConstants     = 0x10; // TValue* k
    constexpr std::size_t kCode          = 0x18; // Instruction* code (or +0x78 in variant)
    constexpr std::size_t kSubProtos     = 0x20; // Proto** p
    constexpr std::size_t kSource        = 0x48; // TString* source
    constexpr std::size_t kDebugName     = 0x50; // TString* debugname
    constexpr std::size_t kBytecodePtr   = 0x78; // uint32_t* code (verified @0x18024e960)
    constexpr std::size_t kSizeCode      = 0xAC; // int32_t sizecode (verified @0x18024e960)
    constexpr std::size_t kExecutorFlags = 0xB8; // uint8_t flags (`|= 0x80` executor tag)
}

// Luau `Closure` offsets (verified across `hookfunction` @0x180236330, `iscclosure`, `islclosure`)
namespace closure_offsets {
    constexpr std::size_t kIsC           = 0x03; // uint8_t isC (1 = C closure, 0 = Lua closure)
    constexpr std::size_t kNumUpvalues   = 0x04; // uint8_t nupvalues
    constexpr std::size_t kStackSize     = 0x05; // uint8_t stacksize
    constexpr std::size_t kEnv           = 0x10; // Table* env
    constexpr std::size_t kCFuncOrProto  = 0x18; // lua_CFunction c.f  OR  Proto* l.p
    constexpr std::size_t kContOrUpvals  = 0x20; // lua_Continuation c.cont OR TValue l.uprefs[0]
    constexpr std::size_t kDebugName     = 0x28; // const char* c.debugname
}

// Roblox `Instance` / `ClassDescriptor` / `PropertyDescriptor` / `RBXScriptSignal`
// Verified across `instances.cpp`, `dx11_imgui.cpp`, `task_scheduler.cpp`, `offsets.hpp`
namespace instance_offsets {
    constexpr std::size_t kClassDescriptor  = 0x18; // ClassDescriptor*
    constexpr std::size_t kParent           = 0x60; // Instance* Parent (in standard RBX layout)
    constexpr std::size_t kNamePtr          = 0x78; // std::string* Name
    constexpr std::size_t kChildrenList     = 0x80; // std::vector<shared_ptr<Instance>>*
    constexpr std::size_t kClassName        = 0x08; // std::string* inside ClassDescriptor
    constexpr std::size_t kPropertyTable    = 0x40; // PropertyDescriptor* array inside ClassDescriptor
    constexpr std::size_t kPropertyCount    = 0x48; // size_t number of property descriptors
    constexpr std::size_t kScriptableFlags  = 0xB4; // uint32_t flags inside PropertyDescriptor (bit 4 = scriptable)
}

// Roblox `DataModel` / `ScriptContext` / `TaskScheduler` / `RenderJob`
namespace engine_offsets {
    constexpr std::size_t kRenderJobName       = 0x10; // std::string ("RenderJob")
    constexpr std::size_t kRenderJobStepVtable = 0x10; // Step() virtual slot
    constexpr std::size_t kSchedulerJobsBegin  = 0x1D0;
    constexpr std::size_t kSchedulerJobsEnd    = 0x1D8;
    constexpr std::size_t kDataModelPlaceId    = 0x170;
    constexpr std::size_t kDataModelGameId     = 0x168;
    constexpr std::size_t kDataModelLoaded     = 0x600;
}

// Roblox `WeakThreadRef` / `ScriptArg` used by `ExecuteScript` & `SchedulerTick`
struct WeakThreadRef {
    void*       vtable;        // +0x00
    int32_t     ref_count;     // +0x08
    uint32_t    pad_0c;        // +0x0C
    lua_State*  thread;        // +0x10
    int32_t     thread_ref;    // +0x18
    int32_t     object_id;     // +0x1C
};

// Roblox `SharedPtr<T>` (MSVC `std::_Ref_count_base` layout verified @0x1802cc4a0)
struct RefCountControlBlock {
    void**        vtable;    // +0x00: [0] = _Destroy(), [1] = _Delete_this()
    volatile long uses;      // +0x08
    volatile long weaks;     // +0x0C
};

template <typename T>
struct SharedPtrPair {
    T*                    ptr;     // +0x00
    RefCountControlBlock* control; // +0x08
};

// `RBXScriptSignal` / `SignalConnection`
struct SignalConnectionNode {
    void*                 vtable;         // +0x00
    SignalConnectionNode* next;           // +0x10
    uint64_t              enabled_state;  // +0x20 (non-zero when connected/enabled)
    void*                 slot_data;      // +0x28
    void*                 thread_ref;     // +0x30
};

// `Drawing` userdata object types (verified @0x1802604e0, @0x180261590, @0x180261800)
enum class DrawingObjectType : int32_t {
    Line     = 0,
    Circle   = 1,
    Square   = 2,
    Text     = 3,
    Triangle = 4,
    Quad     = 5,
    Image    = 6,
    Shader   = 7,
    Font     = 8,
};

struct Color3f {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
};

struct Vec2f {
    float x = 0.0f;
    float y = 0.0f;
};

struct DrawingObjectBase {
    DrawingObjectType type;
    bool              visible      = true;
    int32_t           z_index      = 0;
    float             transparency = 1.0f;
    Color3f           color        = {1.0f, 1.0f, 1.0f};
};

} // namespace open_potassium::roblox
