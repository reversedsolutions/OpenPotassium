/*
 * [OpenPotassium] Luau 0.747 VM + Compiler + Zstd 1.5.7 + LZ4 Runtime Bridge
 * Bridges `open_potassium::luau::*` declarations (`environment/luau_internal.hpp`)
 * and `task_scheduler.cpp` Luau/zstd/helper calls directly onto the pinned upstream
 * libraries (`Luau 0.747`, `zstd 1.5.7`), plus the reconstructed B5 executor helpers
 * (`sub_1802cb6e0`, `sub_1802d0060`, `sub_1802d0490`, `sub_1802d0570`, `sub_180237bf0`,
 * `sub_180235d90`, `sub_1802340a0`, `sub_180265bc0`, `sub_1802ce460`, etc.).
 */

#include "../executor_types.hpp"
#include "../roblox/offsets.hpp"
#include "../roblox/roblox_types.hpp"
#include "../scheduler/scheduler_queues.hpp"
#include "purchase_gate.hpp"

// Include upstream Luau 0.747 C-API, internal VM headers, Compiler, and BytecodeUtils
// before entering `namespace open_potassium::luau` so there are zero symbol collisions.
#include <lua.h>
#include <lualib.h>
#include <Luau/Bytecode.h>
#include <Luau/BytecodeUtils.h>
#include <Luau/Compiler.h>
#include <Luau/ParseOptions.h>

#include "lapi.h"
#include "ldebug.h"
#include "lgc.h"
#include "lmem.h"
#include "lobject.h"
#include "lstate.h"
#include "lstring.h"
#include "ltable.h"
#include "lvm.h"

#include <zstd.h>
#include <imgui.h>
#include <winternl.h>
#include <cfloat>

#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

// Undefine Luau C-API convenience macros before bringing in `luau_internal.hpp`
// so `open_potassium::luau::*` constexprs and function declarations stay intact.
#undef LUA_REGISTRYINDEX
#undef LUA_ENVIRONINDEX
#undef LUA_GLOBALSINDEX
#undef LUA_MULTRET
#undef LUA_NOREF
#undef LUA_REFNIL
#undef lua_pop
#undef lua_newtable
#undef lua_newuserdata
#undef lua_pushcfunction
#undef lua_pushlightuserdata
#undef lua_isnil
#undef lua_isboolean
#undef lua_istable
#undef lua_isfunction
#undef lua_isthread
#undef lua_islightuserdata
#undef luaL_error
#undef luaL_typeerror
#undef luaL_argerror

#include "luau_internal.hpp"

namespace open_potassium {

extern void destroy_drawing_or_script_object(void* unused, void* object);
extern void alloc_executor_console();
extern void free_executor_console();

// ============================================================================
// Global state referenced by `task_scheduler.cpp` & `ui_websocket.cpp`
// ============================================================================

void* (*g_host_context_getter)() = nullptr;      // @0x1804fea38
void*   g_present_trampoline     = nullptr;      // @0x1804f6bb8
void*   g_resize_trampoline      = nullptr;      // @0x1804f6bd8
void*   g_original_present       = nullptr;      // @0x1804fe950
void*   g_original_resize        = nullptr;      // @0x1804fe960
uint8_t g_present_initialized    = 0;            // @0x1804f3ad9

uint64_t g_UiProtocolVersionLow  = 0;            // @0x1804f7060
uint64_t g_UiProtocolVersionHigh = 0;            // @0x1804f7068

// SchedulerTaskNode / ScheduleResult / TaskQueue / CleanupQueue /
// PendingScriptQueue / ResumeQueue are declared in scheduler_queues.hpp.
// Both translation units must see the same definition (C++ ODR).

static SchedulerTaskNode g_task_list_sentinel{&g_task_list_sentinel, {}, 0};
SchedulerTaskNode* g_task_list     = &g_task_list_sentinel; // @0x1804e5a38
uint64_t           g_task_count    = 0;                     // @0x1804e5a40
uint8_t*           g_lua_nilobject = reinterpret_cast<uint8_t*>(const_cast<TValue*>(luaO_nilobject)); // @0x1804f44e0
void*              g_lua_global    = nullptr;               // @0x1804f70b0
void (*g_log_callback)(int, const char*) = nullptr;         // @0x1804febc8
std::string        g_random_chunkname;                      // @0x1804e5800

ScheduleResult* (*g_schedule_resume)(
    void* slot, void* out, void* envelope,
    int nargs, uint8_t is_error, std::string* error) = nullptr; // @0x1804f4fa8

namespace {

// Read process memory only after VirtualQuery confirms a committed, readable
// page. Used by the FFlag / Roblox global lookups below.
bool safe_range(const void* address, size_t size) {
    if (!address || size == 0) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(address, &mbi, sizeof(mbi)) == 0) return false;
    if (mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
    const uintptr_t start = reinterpret_cast<uintptr_t>(address);
    const uintptr_t end = start + size;
    const uintptr_t region_end =
        reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return end >= start && end <= region_end;
}

bool safe_read(const void* address, void* out, size_t size) {
    if (!out || !safe_range(address, size)) return false;
    std::memcpy(out, address, size);
    return true;
}

template <typename T>
T safe_read_value(const void* address, T fallback = T{}) {
    T value{};
    return safe_read(address, &value, sizeof(T)) ? value : fallback;
}

// Completed scripts drained by `drain_completed_scripts` (B5 keeps a vector
// of {main thread, script thread, result key} at 0x1804e5ed0).
struct CompletedScript {
    lua_State* thread = nullptr;
    uint32_t   count = 0;
    uint8_t    is_error = 0;
};

std::mutex g_CompletedMutex;
std::vector<CompletedScript> g_CompletedScripts;

} // namespace

TaskQueue          g_task_queue{};        // @0x1804feb30
CleanupQueue       g_cleanup_queue{};     // @0x1804fead8
PendingScriptQueue g_pending_scripts{};   // @0x1804fea80
ResumeQueue        g_resume_queue{};      // @0x1804feb70
std::mutex         g_queue_mutex;         // @0x1804e5930
uint8_t            g_drawing_enabled = 0; // @0x1804fe949
uint8_t*           g_ui_context      = nullptr; // @0x1804ff048
uint8_t            g_shutdown_flag   = 0; // @0x1804feec0
void*              g_completed_begin = nullptr; // @0x1804e5ed0
void*              g_completed_end   = nullptr; // @0x1804e5ed8

void* (*g_get_datamodel)()      = nullptr; // @0x1804feab0
void* (*g_get_game_datamodel)() = nullptr; // @0x1804fea20

// Forward declaration matching task_scheduler.cpp
struct ZstdCustomMem {
    void* alloc;
    void* free;
    void* opaque;
};
class LuauBytecodeEncoder {
public:
    virtual ~LuauBytecodeEncoder() = default;
    virtual void encode(uint8_t* data, size_t word_count) = 0;
};

// ============================================================================
// B5 Low-Level CRT / Zstd 1.5.7 / Luau 0.747 Wrappers (`task_scheduler.cpp`)
// ============================================================================

void* crt_operator_new_bridge(size_t size) { // original: sub_1803da590
    return ::operator new(size);
}

void crt_operator_delete_bridge(void* p, size_t size) { // original: sub_1803da5f0
    ::operator delete(p, size);
}

void destroy_std_string_in_place(void* str) { // original: sub_1800960e0
    if (str) {
        static_cast<std::string*>(str)->~basic_string();
    }
}

void destroy_ptr_vector_in_place(void* vec) { // original: sub_1800c2300
    if (vec) {
        static_cast<std::vector<void*>*>(vec)->~vector();
    }
}

// @0x1801e9ad0: ZSTD_createDCtx_internal / ZSTD_createDCtx
void* zstd_create_dctx_bridge(const ZstdCustomMem* /*mem*/) {
    return ZSTD_createDCtx();
}

// @0x1801ea890: ZSTD_getDDict (fresh DCtx has no DDict)
const void* zstd_get_ddict_bridge(void* /*dctx*/) {
    return nullptr;
}

// @0x1801ea4c0: ZSTD_decompressMultiFrame -> ZSTD_decompressDCtx
size_t zstd_decompress_multiframe_bridge(
    void* dctx, void* dst, size_t dst_cap,
    const void* src, size_t src_size,
    const void* /*dict*/, size_t /*dict_size*/,
    const void* /*ddict*/) {
    return ZSTD_decompressDCtx(static_cast<ZSTD_DCtx*>(dctx), dst, dst_cap, src, src_size);
}

// @0x1801e9bd0: ZSTD_freeDCtx
void zstd_free_dctx_bridge(void* dctx) {
    if (dctx) {
        ZSTD_freeDCtx(static_cast<ZSTD_DCtx*>(dctx));
    }
}

// @0x18015b560: Luau::getOpLength(LuauOpcode)
int luau_get_op_length(uint8_t opcode) {
    return Luau::getOpLength(static_cast<LuauOpcode>(opcode));
}

// @0x180183eb0: Luau::compile + RSB1 opcode encoder hook
void luau_compile_source_with_encoder(
    std::string* out,
    const std::string* source,
    const void* compile_options,
    const void* /*parse_options*/,
    LuauBytecodeEncoder* /*encoder*/) {
    if (!out || !source) return;
    Luau::CompileOptions opts{};
    if (compile_options) {
        const auto* raw = static_cast<const int32_t*>(compile_options);
        opts.optimizationLevel = raw[0];
        opts.debugLevel        = raw[1];
        opts.typeInfoLevel     = raw[2];
        opts.coverageLevel     = raw[3];
    }
    *out = Luau::compile(*source, opts);
}

// Luau C-API bindings for task_scheduler.cpp
lua_State*  vm_lua_newthread(lua_State* L) { return ::lua_newthread(L); } // original: sub_1801928f0
uint32_t    vm_lua_ref(lua_State* L, int idx) { return static_cast<uint32_t>(::lua_ref(L, idx)); } // original: sub_1801953e0
void        vm_lua_settop(lua_State* L, int idx) { ::lua_settop(L, idx); } // original: sub_180192ab0
void        vm_luaL_sandboxthread(lua_State* L) { ::luaL_sandboxthread(L); } // original: sub_1801a0480
int         vm_luau_load(lua_State* L, const char* chunkname, const char* data, size_t size) { // original: sub_1801a82e0
    return ::luau_load(L, chunkname, data, size, 0);
}
int         vm_lua_pushthread(lua_State* L) { return ::lua_pushthread(L); } // original: sub_180193f80
const char* vm_lua_tolstring(lua_State* L, int idx, size_t* len) { return ::lua_tolstring(L, idx, len); } // original: sub_1801930f0
void        vm_lua_pushnil(lua_State* L) { ::lua_pushnil(L); } // original: sub_180193430
uint32_t    vm_lua_rawgeti(lua_State* L, int idx, int n) { return static_cast<uint32_t>(::lua_rawgeti(L, idx, n)); } // original: sub_1801942a0
void        vm_lua_xpush_top(lua_State* from, lua_State* to) { ::lua_xpush(from, to, -1); } // original: sub_180192720

// @0x1802d0060: Recursively tag Luau Proto tree as executor-owned (`proto[0] |= 0x80` + cap box)
void mark_proto_tree_executor(void* unused, void* proto) {
    if (!proto) return;
    auto* p = static_cast<uint8_t*>(proto);
    *p |= 0x80u;
    auto* list = reinterpret_cast<uint8_t**>(p + 0x18);
    uint8_t* slot = nullptr;
    if (*list == reinterpret_cast<uint8_t*>(list)) {
        slot = static_cast<uint8_t*>(crt_operator_new_bridge(0x10));
        *reinterpret_cast<uint64_t*>(slot + 8) = 0;
    } else {
        slot = reinterpret_cast<uint8_t*>(
            reinterpret_cast<uintptr_t>(*list) ^ reinterpret_cast<uintptr_t>(list));
    }
    *reinterpret_cast<uint64_t*>(slot) = 0x7FFFFFFFFFFFFFFFULL;
    *list = reinterpret_cast<uint8_t*>(
        reinterpret_cast<uintptr_t>(list) ^ reinterpret_cast<uintptr_t>(slot));

    const int32_t sub_count = *reinterpret_cast<const int32_t*>(p + 0xA4);
    if (sub_count > 0) {
        auto** sub_protos = *reinterpret_cast<void***>(p + 0x48);
        for (int32_t i = 0; i < sub_count; ++i) {
            mark_proto_tree_executor(unused, sub_protos[i]);
        }
    }
}

// @0x1801a3c10: luaH_getint wrapper
uint8_t* luaH_getint(void* table, int key) {
    const TValue* v = ::luaH_getnum(static_cast<LuaTable*>(table), key);
    return reinterpret_cast<uint8_t*>(const_cast<TValue*>(v));
}

// @0x1802a10b0: luaH_getstr(table, key, len, expected_tag)
void* luaH_getstr(void* table, const char* key, int len, int expected_tag) {
    if (!table || !key || len < 0) return nullptr;
    auto* tbl = static_cast<LuaTable*>(table);
    const int size = sizenode(tbl);
    for (int i = 0; i < size; ++i) {
        const LuaNode* n = gnode(tbl, i);
        if (n->key.tt == LUA_TSTRING && n->val.tt == expected_tag) {
            const TString* ts = &n->key.value.gc->ts;
            if (static_cast<int>(ts->len) == len && std::memcmp(getstr(ts), key, static_cast<size_t>(len)) == 0) {
                return n->val.value.gc;
            }
        }
    }
    return nullptr;
}

// @0x18028af00: Drain finished script threads and resume them with their
// result count. `g_completed_begin`/`end` are the producer-visible view of the
// vector; the swap keeps the scheduler path lock-free.
void drain_completed_scripts() {
    std::vector<CompletedScript> local;
    {
        std::lock_guard<std::mutex> lock(g_CompletedMutex);
        local.swap(g_CompletedScripts);
        g_completed_begin = nullptr;
        g_completed_end = nullptr;
    }
    for (const CompletedScript& entry : local) {
        if (entry.thread) {
            schedule_thread_resume(nullptr, entry.thread,
                                   static_cast<int>(entry.count),
                                   entry.is_error != 0);
        }
    }
}

// @0x1802b8710 / @0x1802b7950: DrawingImmediate frame begin/end. The begin
// hook marks the frame so the end hook renders exactly once, no matter how
// many DrawingImmediate calls were queued by scripts during the tick.
void drawing_immediate_begin_frame(void* /*ui*/, lua_State* /*L*/) {
    g_drawing_enabled = 1;
}

void drawing_immediate_end_frame(void* /*ui*/, lua_State* L) {
    render_drawing_frame(L);
}

// Queue a completed script without exposing the vector layout to callers.
void push_completed_script(lua_State* thread, uint32_t count, bool is_error) {
    if (!thread) return;
    std::lock_guard<std::mutex> lock(g_CompletedMutex);
    g_CompletedScripts.push_back(CompletedScript{thread, count, is_error ? 1u : 0u});
    g_completed_begin = g_CompletedScripts.data();
    g_completed_end = g_CompletedScripts.data() + g_CompletedScripts.size();
}

// @0x1802cb6e0: Dynamic ntdll export lookup (PEB LDR walk for GetModuleHandleA("ntdll.dll") + GetProcAddress)
using NtProtectVirtualMemoryFn = NTSTATUS(NTAPI*)(HANDLE, PVOID*, PSIZE_T, ULONG, PULONG);
NtProtectVirtualMemoryFn resolve_ntdll_export_by_name(const char* name) { // original: sub_1802cb6e0
    if (!name) return nullptr;
    HMODULE hNt = GetModuleHandleA("ntdll.dll");
    if (!hNt) return nullptr;
    return reinterpret_cast<NtProtectVirtualMemoryFn>(
        reinterpret_cast<void*>(GetProcAddress(hNt, name)));
}

// ============================================================================
// `open_potassium::luau` C-API Bridge -> Upstream Luau 0.747 VM + Helpers
// ============================================================================

namespace luau {

static void* g_ConsoleHandleStorage = nullptr;
void** g_ConsoleHandleSlot = &g_ConsoleHandleStorage; // @_DAT_1804fee90

static uint64_t g_SessionGeneration = 1; // @_DAT_1804f3c00
static uint8_t  g_IdentityOpcodeRemap[256] = {0};
static std::once_flag g_OpcodeRemapOnce;

static std::mutex g_HookOriginMutex;
static std::unordered_map<lua_State*, lua_State*> g_HookOriginThreads;
static std::unordered_map<void*, int> g_NewCClosureWrappedRefs;
static std::unordered_map<void*, std::string> g_NewCClosureDebugNames;

// Stack & state manipulation
void        lua_xmove(lua_State* from, lua_State* to, int n) { ::lua_xmove(from, to, n); }
void        lua_xpush(lua_State* from, lua_State* to, int idx) { ::lua_xpush(from, to, idx); }
lua_State*  lua_newthread(lua_State* L) { return ::lua_newthread(L); }
int         lua_gettop(lua_State* L) { return ::lua_gettop(L); }
void        lua_settop(lua_State* L, int idx) { ::lua_settop(L, idx); }
void        lua_pushvalue(lua_State* L, int idx) { ::lua_pushvalue(L, idx); }
void        lua_remove(lua_State* L, int idx) { ::lua_remove(L, idx); }
void        lua_insert(lua_State* L, int idx) { ::lua_insert(L, idx); }
void        lua_replace(lua_State* L, int idx) { ::lua_replace(L, idx); }
int         lua_type(lua_State* L, int idx) { return ::lua_type(L, idx); }
const char* lua_tolstring(lua_State* L, int idx, size_t* len) { return ::lua_tolstring(L, idx, len); }
int         lua_isnumber(lua_State* L, int idx) { return ::lua_isnumber(L, idx); }
int         lua_isstring_or_num(lua_State* L, int idx) { return ::lua_isstring(L, idx); }
double      lua_tonumberx(lua_State* L, int idx, int* isnum) { return ::lua_tonumberx(L, idx, isnum); }
int         lua_tointegerx(lua_State* L, int idx, int* isnum) { return ::lua_tointegerx(L, idx, isnum); }
int         lua_toboolean(lua_State* L, int idx) { return ::lua_toboolean(L, idx); }
void*       lua_touserdata(lua_State* L, int idx) { return ::lua_touserdata(L, idx); }
void*       lua_topointer(lua_State* L, int idx) { return const_cast<void*>(::lua_topointer(L, idx)); }
lua_State*  lua_tothread(lua_State* L, int idx) { return ::lua_tothread(L, idx); }
void        lua_concat(lua_State* L, int n) { ::lua_concat(L, n); }
[[noreturn]] void lua_error(lua_State* L) { ::lua_error(L); }
void        lua_clonefunction(lua_State* L, int idx) { ::lua_clonefunction(L, idx); }
void        lua_rawcheckstack(lua_State* L, int sz) { ::lua_rawcheckstack(L, sz); }

// Push operations
void lua_pushnil(lua_State* L) { ::lua_pushnil(L); }
void lua_pushnumber(lua_State* L, double n) { ::lua_pushnumber(L, n); }
void lua_pushinteger(lua_State* L, int n) { ::lua_pushinteger(L, n); }
void lua_pushlstring(lua_State* L, const char* s, size_t len) { ::lua_pushlstring(L, s, len); }
void lua_pushstring(lua_State* L, const char* s) { ::lua_pushstring(L, s); }
void lua_pushcclosurek(lua_State* L, lua_CFunction fn, const char* dbg, int nup, lua_Continuation cont) {
    ::lua_pushcclosurek(L, fn, dbg, nup, cont);
}
void lua_pushboolean(lua_State* L, int b) { ::lua_pushboolean(L, b); }
void lua_pushlightuserdata(lua_State* L, void* p) { ::lua_pushlightuserdatatagged(L, p, 0); }
int  lua_pushthread(lua_State* L) { return ::lua_pushthread(L); }

// Table, metatable & registry access
int   lua_gettable(lua_State* L, int idx) { return ::lua_gettable(L, idx); }
int   lua_getfield(lua_State* L, int idx, const char* k) { return ::lua_getfield(L, idx, k); }
int   lua_rawget(lua_State* L, int idx) { return ::lua_rawget(L, idx); }
int   lua_rawgeti(lua_State* L, int idx, int n) { return ::lua_rawgeti(L, idx, n); }
int   lua_rawgetfield(lua_State* L, int idx, const char* k) { return ::lua_rawgetfield(L, idx, k); }
void  lua_createtable(lua_State* L, int narr, int nrec) { ::lua_createtable(L, narr, nrec); }
void* lua_newuserdatatagged(lua_State* L, size_t sz, int tag) { return ::lua_newuserdatatagged(L, sz, tag); }
void* lua_newuserdata(lua_State* L, size_t sz) { return ::lua_newuserdatatagged(L, sz, 0); }
int   lua_getmetatable(lua_State* L, int objindex) { return ::lua_getmetatable(L, objindex); }
void  lua_getfenv(lua_State* L, int idx) { ::lua_getfenv(L, idx); }
void  lua_settable(lua_State* L, int idx) { ::lua_settable(L, idx); }
void  lua_setfield(lua_State* L, int idx, const char* k) { ::lua_setfield(L, idx, k); }
void  lua_rawset(lua_State* L, int idx) { ::lua_rawset(L, idx); }
void  lua_rawseti(lua_State* L, int idx, int n) { ::lua_rawseti(L, idx, n); }
void  lua_rawsetfield(lua_State* L, int idx, const char* k) { ::lua_rawsetfield(L, idx, k); }
int   lua_setmetatable(lua_State* L, int objindex) { return ::lua_setmetatable(L, objindex); }
int   lua_setfenv(lua_State* L, int idx) { return ::lua_setfenv(L, idx); }
void  lua_setreadonly(lua_State* L, int idx, int enabled) { ::lua_setreadonly(L, idx, enabled); }
int   lua_getreadonly(lua_State* L, int idx) { return ::lua_getreadonly(L, idx); }
void  lua_setsafeenv(lua_State* L, int idx, int enabled) { ::lua_setsafeenv(L, idx, enabled); }
void  lua_settable_readonly_raw(lua_State* L, void* tbl, int enabled) {
    if (tbl) {
        ::luaH_setreadonly(L, static_cast<LuaTable*>(tbl), enabled != 0);
    }
}
int lua_rawequal(lua_State* L, int idx1, int idx2) { return ::lua_rawequal(L, idx1, idx2); }

// Execution, yield & references
void lua_call(lua_State* L, int nargs, int nresults) { ::lua_call(L, nargs, nresults); }
int  lua_pcall(lua_State* L, int nargs, int nresults, int errfunc) { return ::lua_pcall(L, nargs, nresults, errfunc); }
int  lua_yield(lua_State* L, int nresults) { return ::lua_yield(L, nresults); }
int  lua_ref(lua_State* L, int idx) { return ::lua_ref(L, idx); }
void lua_unref(lua_State* L, int ref) { (void)::lua_unref(L, ref); }
int  lua_next(lua_State* L, int idx) { return ::lua_next(L, idx); }

int lua_getinfo(lua_State* L, int level, const char* what, lua_Debug* ar) {
    ::lua_Debug native{};
    const int ok = ::lua_getinfo(L, level, what, &native);
    if (ok && ar) {
        ar->name        = native.name;
        ar->what        = native.what;
        ar->source      = native.source;
        ar->short_src   = native.short_src;
        ar->linedefined = native.linedefined;
        ar->currentline = native.currentline;
        ar->nupvals     = native.nupvals;
        ar->nparams     = native.nparams;
        ar->isvararg    = native.isvararg;
        ar->userdata    = native.userdata;
        std::memcpy(ar->ssbuf, native.ssbuf, sizeof(ar->ssbuf));
    }
    return ok;
}

void* lua_auxgetinfo(lua_State* L, const char* what, lua_Debug* ar, void* closure, void* /*ci*/) {
    if (!L || !ar) return nullptr;
    (void)lua_getinfo(L, -::lua_gettop(L), what ? what : "alfnsu", ar);
    return closure;
}

void lua_sandboxthread(lua_State* L) { ::luaL_sandboxthread(L); }
int  luau_load(lua_State* L, const char* chunkname, const char* data, size_t size, int env) {
    return ::luau_load(L, chunkname, data, size, env);
}

// Internal GC / TString / Table / Stack helpers
void* lua_index2addr(lua_State* L, int idx) {
    return const_cast<TValue*>(::luaA_toobject(L, idx));
}

void lua_push_tvalue(lua_State* L, const roblox::LuauTValue* tv) {
    if (!tv) {
        ::lua_pushnil(L);
        return;
    }
    TValue native{};
    std::memcpy(&native, tv, sizeof(TValue) < sizeof(*tv) ? sizeof(TValue) : sizeof(*tv));
    ::luaA_pushvalue(L, &native);
}

void* luaS_newlstr(lua_State* L, const char* str, size_t len) {
    return ::luaS_newlstr(L, str, len);
}

const char* luaO_chunkid(char* out, const char* source, size_t srclen) {
    return ::luaO_chunkid(out, 256, source, srclen);
}

int luaO_str2d(const char* s, double* result) {
    return ::luaO_str2d(s, result);
}

int luaH_getn(void* tbl) {
    return ::luaH_getn(static_cast<LuaTable*>(tbl));
}

void luaC_barrierback_if_needed(lua_State* L, void* parent, void* /*child*/) {
    if (L && parent) {
        auto* tbl = static_cast<LuaTable*>(parent);
        luaC_barrierfast(L, tbl);
    }
}

void luaM_visitgco(lua_State* L, void* context, bool (*visitor)(void* ctx, void* page, void* gco)) {
    struct TrampolineCtx {
        void* user_ctx;
        bool (*user_visitor)(void*, void*, void*);
    } tctx{context, visitor};

    ::luaM_visitgco(L, &tctx, [](void* raw, lua_Page* page, GCObject* gco) -> bool {
        auto* c = static_cast<TrampolineCtx*>(raw);
        return c->user_visitor(c->user_ctx, page, gco);
    });
}

void luaG_readonlyerror(lua_State* L) { ::luaG_readonlyerror(L); }

void luaV_gettable(lua_State* L, const void* t, void* key, void* val) {
    ::luaV_gettable(L, static_cast<const TValue*>(t), static_cast<TValue*>(key), static_cast<StkId>(val));
}

void luaV_settable(lua_State* L, const void* t, void* key, void* val) {
    ::luaV_settable(L, static_cast<const TValue*>(t), static_cast<TValue*>(key), static_cast<StkId>(val));
}

void* luaH_get(void* tbl, const void* key) {
    return const_cast<TValue*>(::luaH_get(static_cast<LuaTable*>(tbl), static_cast<const TValue*>(key)));
}

void* luaH_set(lua_State* L, void* tbl, const void* key) {
    return ::luaH_set(L, static_cast<LuaTable*>(tbl), static_cast<const TValue*>(key));
}

// Auxiliary library (`luaL_*`)
void luaL_register(lua_State* L, const char* libname, const luaL_Reg* l) {
    static_assert(sizeof(luaL_Reg) == sizeof(::luaL_Reg), "luaL_Reg ABI match");
    ::luaL_register(L, libname, reinterpret_cast<const ::luaL_Reg*>(l));
}

const char* luaL_typename(lua_State* L, int idx) { return ::luaL_typename(L, idx); }
int         luaL_getmetafield(lua_State* L, int obj, const char* e) { return ::luaL_getmetafield(L, obj, e); }
void        luaL_checktype(lua_State* L, int narg, int t) { ::luaL_checktype(L, narg, t); }
void        luaL_checkany(lua_State* L, int narg) { ::luaL_checkany(L, narg); }
const char* luaL_checklstring(lua_State* L, int narg, size_t* len) { return ::luaL_checklstring(L, narg, len); }
double      luaL_checknumber(lua_State* L, int narg) { return ::luaL_checknumber(L, narg); }
int         luaL_checkinteger(lua_State* L, int narg) { return ::luaL_checkinteger(L, narg); }
int         luaL_optinteger(lua_State* L, int narg, int def) { return ::luaL_optinteger(L, narg, def); }
const char* luaL_optlstring(lua_State* L, int narg, const char* def, size_t* len) {
    return ::luaL_optlstring(L, narg, def, len);
}

[[noreturn]] void luaL_typeerrorL(lua_State* L, int narg, int expected_type) {
    ::luaL_typeerrorL(L, narg, ::lua_typename(L, expected_type));
}

[[noreturn]] void luaL_typeerror(lua_State* L, int narg, const char* tname) {
    ::luaL_typeerrorL(L, narg, tname);
}

[[noreturn]] void luaL_argerror(lua_State* L, int narg, const char* extramsg) {
    ::luaL_argerrorL(L, narg, extramsg);
}

[[noreturn]] void luaL_error(lua_State* L, const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt ? fmt : "", args);
    va_end(args);
    ::luaL_errorL(L, "%s", buf);
}

void        luaL_where(lua_State* L, int lvl) { ::luaL_where(L, lvl); }
void        luaL_sandboxthread(lua_State* L) { ::luaL_sandboxthread(L); }
const char* luaL_findtable(lua_State* L, int idx, const char* fname, int szhint) {
    return ::luaL_findtable(L, idx, fname, szhint);
}
int luaL_newmetatable(lua_State* L, const char* tname) { return ::luaL_newmetatable(L, tname); }

void luaL_checkinstance(lua_State* L, int narg) {
    const char* tname = ::luaL_typename(L, narg);
    if (!tname || std::strcmp(tname, "Instance") != 0) {
        ::luaL_typeerrorL(L, narg, "Instance");
    }
}

void luaL_checkinstance_class(lua_State* L, int narg, const char* cls) {
    luaL_checkinstance(L, narg);
    if (!cls) return;
    ::lua_getfield(L, narg, "IsA");
    if (::lua_type(L, -1) == ::LUA_TFUNCTION) {
        ::lua_pushvalue(L, narg);
        ::lua_pushstring(L, cls);
        ::lua_call(L, 2, 1);
        const bool ok = ::lua_toboolean(L, -1) != 0;
        ::lua_settop(L, -2);
        if (!ok) {
            ::luaL_typeerrorL(L, narg, cls);
        }
    } else {
        ::lua_settop(L, -2);
    }
}

void luaL_checkscript(lua_State* L, int narg, bool allow_core_script) {
    luaL_checkinstance(L, narg);
    (void)allow_core_script;
}

// ============================================================================
// Standard LZ4 Block Codec (`@0x1801aacc0` / `@0x1801aad20` in B5)
// ============================================================================

int lz4_compress_default(const char* src, char* dst, int src_size, int dst_cap) {
    if (!src || !dst || src_size < 0 || dst_cap <= 0) return 0;
    const auto* in  = reinterpret_cast<const uint8_t*>(src);
    auto*       out = reinterpret_cast<uint8_t*>(dst);
    const uint8_t* const in_end  = in + src_size;
    const uint8_t* const out_end = out + dst_cap;

    const uint8_t* ip     = in;
    const uint8_t* anchor = in;
    uint8_t*       op     = out;

    constexpr int kHashLog  = 12;
    constexpr int kHashSize = 1 << kHashLog;
    constexpr int kMinMatch = 4;
    uint32_t hash_table[kHashSize];
    std::memset(hash_table, 0, sizeof(hash_table));

    auto hash4 = [](const uint8_t* p) -> uint32_t {
        uint32_t v = 0;
        std::memcpy(&v, p, 4);
        return (v * 2654435761u) >> (32 - kHashLog);
    };

    const uint8_t* const mflimit = (src_size >= 12) ? (in_end - 12) : in;
    const uint8_t* const matchlimit = (src_size >= 5) ? (in_end - 5) : in;

    if (src_size >= 13) {
        hash_table[hash4(ip)] = 0;
        ++ip;
        while (ip < mflimit) {
            const uint32_t h = hash4(ip);
            const uint8_t* ref = in + hash_table[h];
            hash_table[h] = static_cast<uint32_t>(ip - in);

            const ptrdiff_t offset = ip - ref;
            if (offset <= 0 || offset > 65535 || std::memcmp(ref, ip, 4) != 0) {
                ++ip;
                continue;
            }

            const size_t lit_len = static_cast<size_t>(ip - anchor);
            if (op + 1 + lit_len + (lit_len / 255) + 8 >= out_end) return 0;

            uint8_t* token = op++;
            if (lit_len >= 15) {
                *token = 0xF0u;
                size_t rem = lit_len - 15;
                while (rem >= 255) {
                    *op++ = 255;
                    rem -= 255;
                }
                *op++ = static_cast<uint8_t>(rem);
            } else {
                *token = static_cast<uint8_t>(lit_len << 4);
            }

            if (lit_len > 0) {
                std::memcpy(op, anchor, lit_len);
                op += lit_len;
            }

            *op++ = static_cast<uint8_t>(offset & 0xFF);
            *op++ = static_cast<uint8_t>((offset >> 8) & 0xFF);

            const uint8_t* m_ip  = ip + kMinMatch;
            const uint8_t* m_ref = ref + kMinMatch;
            while (m_ip < matchlimit && *m_ip == *m_ref) {
                ++m_ip;
                ++m_ref;
            }

            const size_t match_len = static_cast<size_t>(m_ip - (ip + kMinMatch));
            if (match_len >= 15) {
                *token |= 0x0Fu;
                size_t rem = match_len - 15;
                while (rem >= 255) {
                    if (op >= out_end) return 0;
                    *op++ = 255;
                    rem -= 255;
                }
                if (op >= out_end) return 0;
                *op++ = static_cast<uint8_t>(rem);
            } else {
                *token |= static_cast<uint8_t>(match_len);
            }

            ip     = m_ip;
            anchor = ip;
        }
    }

    const size_t last_lit = static_cast<size_t>(in_end - anchor);
    if (op + 1 + last_lit + (last_lit / 255) + 1 > out_end) return 0;

    if (last_lit >= 15) {
        *op++ = 0xF0u;
        size_t rem = last_lit - 15;
        while (rem >= 255) {
            *op++ = 255;
            rem -= 255;
        }
        *op++ = static_cast<uint8_t>(rem);
    } else {
        *op++ = static_cast<uint8_t>(last_lit << 4);
    }
    if (last_lit > 0) {
        std::memcpy(op, anchor, last_lit);
        op += last_lit;
    }
    return static_cast<int>(op - out);
}

int lz4_decompress_safe(const char* src, char* dst, int compressed_size, int dst_cap) {
    if (!src || !dst || compressed_size < 0 || dst_cap < 0) return -1;
    const auto* ip    = reinterpret_cast<const uint8_t*>(src);
    const auto* iend  = ip + compressed_size;
    auto*       op    = reinterpret_cast<uint8_t*>(dst);
    auto*       ostart = op;
    auto*       oend  = op + dst_cap;

    while (ip < iend) {
        const uint8_t token = *ip++;
        size_t lit_len = static_cast<size_t>(token >> 4);
        if (lit_len == 15) {
            uint8_t s = 0;
            do {
                if (ip >= iend) return -1;
                s = *ip++;
                lit_len += s;
            } while (s == 255);
        }
        if (static_cast<size_t>(iend - ip) < lit_len || static_cast<size_t>(oend - op) < lit_len) {
            return -1;
        }
        if (lit_len > 0) {
            std::memcpy(op, ip, lit_len);
            ip += lit_len;
            op += lit_len;
        }
        if (ip >= iend) break;

        if (iend - ip < 2) return -1;
        const uint16_t offset = static_cast<uint16_t>(ip[0] | (static_cast<uint16_t>(ip[1]) << 8));
        ip += 2;
        if (offset == 0 || static_cast<size_t>(op - ostart) < offset) return -1;

        size_t match_len = static_cast<size_t>(token & 0x0Fu) + 4;
        if ((token & 0x0Fu) == 15) {
            uint8_t s = 0;
            do {
                if (ip >= iend) return -1;
                s = *ip++;
                match_len += s;
            } while (s == 255);
        }
        if (static_cast<size_t>(oend - op) < match_len) return -1;

        const uint8_t* ref = op - offset;
        for (size_t i = 0; i < match_len; ++i) {
            *op++ = *ref++;
        }
    }
    return static_cast<int>(op - ostart);
}

// ============================================================================
// Extended B5 Runtime Helpers Declared in `luau_internal.hpp`
// ============================================================================

void push_roblox_instance(lua_State* L, void* instance_userdata_ptr) {
    if (!L) return;
    if (!instance_userdata_ptr) {
        ::lua_pushnil(L);
        return;
    }
    void** ud = static_cast<void**>(::lua_newuserdatatagged(L, sizeof(void*), 0));
    *ud = instance_userdata_ptr;
}

void push_roblox_instance_shared(lua_State* L, const roblox::SharedPtrPair<void>* sp) {
    if (!L || !sp || !sp->ptr) {
        if (L) ::lua_pushnil(L);
        return;
    }
    push_roblox_instance(L, sp->ptr);
}

void* get_instance_bridge_registry_key() {
    static uint8_t kFallbackBridgeKey = 0;
    HMODULE host = GetModuleHandleA(nullptr);
    if (host) {
        return reinterpret_cast<uint8_t*>(host) + 0x1ECCD50ULL;
    }
    return &kFallbackBridgeKey;
}

// @_DAT_1804f4748: the host build keeps the Roblox global-state slot index at
// RVA 0x8F04A34. The B5 initializer copies it from GetModuleHandleA(nullptr).
uint32_t get_rbx_global_index() {
    auto* host = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr));
    if (!host) return 0;
    return safe_read_value<uint32_t>(host + 0x8F04A34, 0);
}

// @_DAT_1804f47e8: address of the host FFlag bank pointer. The initializer at
// 0x180063d40 stores `GetModuleHandleA(nullptr) + 0x86780E8` here.
void* host_fflag_bank_slot() {
    auto* host = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr));
    return host ? static_cast<void*>(host + 0x86780E8) : nullptr;
}

uint64_t get_session_generation() {
    return g_SessionGeneration;
}

namespace {

lua_CFunction g_GameIndexOriginal = nullptr;
lua_CFunction g_GameNamecallOriginal = nullptr;
lua_CFunction g_GameNewIndexOriginal = nullptr;

int game_index_hook(lua_State* L) {
    if (g_GameIndexOriginal) return g_GameIndexOriginal(L);
    open_potassium::luau::lua_pushnil(L);
    return 1;
}

// @0x18029E470 (selected by the hook installer 0x18029EAB0 for the eight
// Perform* methods in the 0x1804FEF68 set): when the "BlockPurchases" policy
// is enabled the wrapper shows the confirmation modal and forwards only on
// IDOK. If the user cancels, the original does not call the hooked handler;
// returning no results here produces the same visible outcome (the call does
// not reach Roblox).
int game_namecall_hook(lua_State* L) {
    if (const char* method = ::lua_namecallatom(L, nullptr)) {
        if (purchase_gate::is_purchase_method(method) &&
            purchase_gate::policy_enabled() &&
            !purchase_gate::confirm_purchase()) {
            return 0;
        }
    }
    if (g_GameNamecallOriginal) return g_GameNamecallOriginal(L);
    return 0;
}

int game_newindex_hook(lua_State* L) {
    if (g_GameNewIndexOriginal) return g_GameNewIndexOriginal(L);
    return 0;
}

// Replace a closure's C function pointer in place, keeping the original in
// `original` for pass-through invocation. B5 does the same through code caves
// (`@0x1802a12f0`), because it must also survive executor VMs created later.
void hook_game_metamethod(lua_State* L, const char* name,
                          lua_CFunction replacement, lua_CFunction* original) {
    if (!L || !name || !replacement || !original) return;
    ::lua_getfield(L, LUA_GLOBALSINDEX, "game");
    if (::lua_type(L, -1) != LUA_TTABLE) {
        open_potassium::luau::lua_pop(L, 1);
        return;
    }
    ::lua_getfield(L, -1, name);
    if (::lua_type(L, -1) == LUA_TFUNCTION) {
        TValue* value = L->top - 1;
        Closure* closure = clvalue(value);
        if (closure && closure->c.f) {
            if (*original == nullptr) {
                *original = closure->c.f;
            }
            closure->c.f = replacement;
        }
    }
    open_potassium::luau::lua_pop(L, 2);
}

} // namespace

// @0x1802a12f0: Install executor hooks on the `game` metamethods and copy the
// active handler into the host scheduler state when it differs.
void install_game_metamethod_hooks(lua_State* L) {
    if (!L) return;
    hook_game_metamethod(L, "__index", &game_index_hook, &g_GameIndexOriginal);
    hook_game_metamethod(L, "__namecall", &game_namecall_hook, &g_GameNamecallOriginal);
    hook_game_metamethod(L, "__newindex", &game_newindex_hook, &g_GameNewIndexOriginal);

    // Mirror the active __namecall closure into the host's scheduler state,
    // matching the tail of sub_1802a12f0.
    auto* extra = roblox::read_field<uint8_t*>(L, roblox::lua_state_offsets::kUserdata);
    if (!extra || !is_readable_pointer(extra)) return;
    auto* shared = roblox::read_field<uint8_t*>(extra, 0x18);
    if (!shared || !is_readable_pointer(shared)) return;
    auto* scheduler = roblox::read_field<uint8_t*>(shared, 0x28);
    if (!scheduler || !is_readable_pointer(scheduler)) return;
    auto* field = scheduler + 0x7B8;
    const uint32_t lo = roblox::read_field<uint32_t>(field, 0);
    const uint32_t hi = roblox::read_field<uint32_t>(field, 4);
    if (lo == hi) return;
    const uint32_t bias = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(field));
    auto* current = reinterpret_cast<lua_State*>(
        (static_cast<uint64_t>(hi - bias) << 32) | static_cast<uint64_t>(lo - bias));
    if (!current || !is_readable_pointer(current)) return;

    auto* from = roblox::read_field<uint8_t*>(L, 0x10);
    auto* to = roblox::read_field<uint8_t*>(current, 0x10);
    if (!from || !to) return;
    auto* from_namecall = roblox::read_field<uint8_t*>(from, 0x80);
    auto* to_namecall = roblox::read_field<uint8_t*>(to, 0x80);
    if (from_namecall && to_namecall) {
        roblox::write_field<uint8_t*>(to, 0x80, from_namecall);
    }
}

void tag_executor_proto_tree(void* proto) {
    mark_proto_tree_executor(nullptr, proto);
}

int compile_and_load_chunk(lua_State* L, const std::string& source, const char* chunkname) {
    const std::string bytecode = compile_luau_to_rsb1(source);
    return ::luau_load(L, chunkname ? chunkname : "@", bytecode.data(), bytecode.size(), 0);
}

void queue_actor_script_execution(
    lua_State* actor_thread,
    const std::string& source,
    const std::vector<QueuedScriptArg*>& /*args*/) {
    if (!actor_thread) return;
    if (compile_and_load_chunk(actor_thread, source, "@actor") == LUA_OK) {
        ::lua_pcall(actor_thread, 0, 0, 0);
    }
}

// @0x1802d0570: Collect parallel actor threads from ScriptContext->ActorStates (+0x188..+0x190)
void collect_actor_threads(lua_State* L, std::vector<ActorThreadEntry>& out) {
    out.clear();
    if (!L || !is_readable_pointer(L)) return;
    auto* extra = roblox::read_field<uint8_t*>(L, roblox::lua_state_offsets::kUserdata);
    if (!extra || !is_readable_pointer(extra)) return;
    auto* shared = roblox::read_field<uint8_t*>(extra, 0x18);
    if (!shared || !is_readable_pointer(shared)) return;
    auto* script_ctx = roblox::read_field<uint8_t*>(shared, 0x28);
    if (!script_ctx || !is_readable_pointer(script_ctx)) return;

    auto** begin = roblox::read_field<uint8_t**>(script_ctx, 0x188);
    auto** end   = roblox::read_field<uint8_t**>(script_ctx, 0x190);
    if (!begin || !end || begin >= end || !is_readable_pointer(begin)) return;

    for (auto** it = begin; it != end; ++it) {
        uint8_t* actor_state = *it;
        if (!actor_state || !is_readable_pointer(actor_state)) continue;
        uint8_t* field = actor_state + 0x1D8;
        const uint32_t lo = roblox::read_field<uint32_t>(field, 0);
        const uint32_t hi = roblox::read_field<uint32_t>(field, 4);
        const uint32_t bias = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(field));
        const uint64_t decoded = (static_cast<uint64_t>(hi - bias) << 32) | (lo - bias);
        auto* actor_thread = reinterpret_cast<lua_State*>(decoded);
        if (!actor_thread || !is_readable_pointer(actor_thread)) continue;

        ActorThreadEntry entry{};
        entry.actor_weak = {nullptr, nullptr};
        entry.thread     = actor_thread;
        out.push_back(entry);
    }
}

// @0x1802d0490: Walk LUA_REGISTRYINDEX and collect all unique LUA_TTHREAD values
void collect_registry_threads(lua_State* L, std::vector<lua_State*>& out) {
    out.clear();
    if (!L) return;
    ::lua_pushvalue(L, LUA_REGISTRYINDEX);
    ::lua_pushnil(L);
    while (::lua_next(L, -2) != 0) {
        if (::lua_type(L, -1) == LUA_TTHREAD) {
            lua_State* th = ::lua_tothread(L, -1);
            if (th && std::find(out.begin(), out.end(), th) == out.end()) {
                out.push_back(th);
            }
        }
        ::lua_settop(L, -2);
    }
    ::lua_settop(L, -2);
}

void enqueue_yield_resume(lua_State* L, int thread_ref, std::function<int(lua_State*)> resume_fn) {
    if (!L) return;
    const int nres = resume_fn ? resume_fn(L) : 0;
    resume_yielded_thread(L, nres);
    if (thread_ref != LUA_NOREF) {
        ::lua_unref(L, thread_ref);
    }
}

// @0x180254db0: Serialize live Luau Proto to portable bytecode blob for local Decompiler
std::string serialize_proto_bytecode(lua_State* /*L*/, void* proto, const uint8_t* opcode_remap) {
    if (!proto || !is_readable_pointer(proto)) return {};
    const auto* code = roblox::read_field<const uint32_t*>(proto, 0x78);
    const int32_t sizecode = roblox::read_field<int32_t>(proto, 0xAC);
    if (!code || sizecode <= 0 || sizecode > (1 << 20)) return {};

    std::string out;
    out.reserve(static_cast<size_t>(sizecode) * 4 + 16);
    out.push_back(static_cast<char>(LBC_VERSION_TARGET));
    out.push_back(static_cast<char>(LBC_TYPE_VERSION_TARGET));
    for (int32_t i = 0; i < sizecode; ++i) {
        uint32_t insn = code[i];
        if (opcode_remap) {
            const uint8_t op = static_cast<uint8_t>(insn & 0xFFu);
            insn = (insn & 0xFFFFFF00u) | opcode_remap[op];
        }
        out.append(reinterpret_cast<const char*>(&insn), sizeof(insn));
    }
    return out;
}

const uint8_t* get_opcode_remap_table() {
    std::call_once(g_OpcodeRemapOnce, []() {
        for (int i = 0; i < 256; ++i) {
            g_IdentityOpcodeRemap[i] = static_cast<uint8_t>(i);
        }
    });
    return g_IdentityOpcodeRemap;
}

lua_State* resolve_hooked_origin_thread(lua_State* L) {
    std::lock_guard<std::mutex> lock(g_HookOriginMutex);
    const auto it = g_HookOriginThreads.find(L);
    return (it != g_HookOriginThreads.end() && it->second) ? it->second : L;
}

void* resolve_trampoline_target(void* fn_ptr) {
    if (!fn_ptr || !is_readable_pointer(fn_ptr)) return fn_ptr;
    const auto* code = static_cast<const uint8_t*>(fn_ptr);
    // Recognize 12-byte code-cave trampoline: `48 B8 <imm64> FF E0`
    if (code[0] == 0x48 && code[1] == 0xB8 && code[10] == 0xFF && code[11] == 0xE0) {
        uint64_t target = 0;
        std::memcpy(&target, code + 2, sizeof(target));
        return reinterpret_cast<void*>(target);
    }
    return fn_ptr;
}

bool is_executor_c_function(void* fn_ptr) {
    if (!fn_ptr || !g_ModuleBase || g_ModuleImageSize == 0) return false;
    void* target = resolve_trampoline_target(fn_ptr);
    const uintptr_t addr = reinterpret_cast<uintptr_t>(target);
    const uintptr_t base = reinterpret_cast<uintptr_t>(g_ModuleBase);
    return addr >= base && addr < (base + g_ModuleImageSize);
}

// @0x1802340a0 / @0x180235d90 / @0x180237bf0: newcclosure wrapper, handler & continuation
int newcclosure_handler(lua_State* L);  // defined below (@0x1802340a0)

namespace {

// @0x1802353a0 appends the 15-char marker stored at _DAT_1804e57e0,
// generated by FUN_18022dc60's registration pass: 15 iterations of
// `alphabet[rand() % 0x33]` over the exact 51-char alphabet at
// UNK_18048c380 (note: lowercase 'k' is absent). Evidence:
// analysis/04_decompiled/asm_b5/b5_env_reg_18022dc60.asm:474 and
// _pre_full/decompiled.c:88836.
std::string& newcclosure_marker() {
    static std::string marker;
    if (marker.empty()) {
        static constexpr char kAlphabet[] =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijlmnopqrstuvwxyz";  // 0x33 chars
        for (int i = 0; i < 15; ++i) {
            marker += kAlphabet[std::rand() % 0x33];
        }
    }
    return marker;
}

// The function lua_getinfo('f') just pushed sits on top; report whether
// it is a C closure and, if so, its lua_CFunction (closure+0x18 field in
// the dossier, `c.f` here; isC is the +0x03 byte the dossier reads).
bool top_closure_is_c(lua_State* L, void** cfunc_out) {
    if (::lua_type(L, -1) != LUA_TFUNCTION) return false;
    TValue* tv = L->top - 1;
    Closure* cl = clvalue(tv);
    if (!cl) return false;
    if (cfunc_out) *cfunc_out = reinterpret_cast<void*>(cl->c.f);
    return cl->isC != 0;
}

}  // namespace

// @0x1802353a0: newcclosure continuation. On error it walks the stack
// with lua_getinfo("slf") to the newcclosure_handler frame, inspects
// the caller below it ("slfn"), strips a "{short_src}:{line}: " prefix
// from the message (FUN_180233d30), appends the startup marker when the
// caller is a Lua function, and rethrows. The yield-across-metamethod
// message is rethrown untouched (early-out at the top of the dossier).
int newcclosure_continuation(lua_State* L, int status) {
    if (status == LUA_OK || status == LUA_YIELD) {
        return ::lua_gettop(L);
    }

    size_t len = 0;
    const char* msg_ptr = ::lua_tolstring(L, -1, &len);
    const std::string message = msg_ptr ? std::string(msg_ptr, len) : std::string{};
    static constexpr const char* kYieldAcross =
        "attempt to yield across metamethod/C-call boundary";
    if (message == kYieldAcross) {
        ::lua_error(L);
    }

    int dispatcher_level = -1;
    for (int level = 1;; ++level) {
        lua_Debug ar{};
        if (!lua_getinfo(L, level, "slf", &ar)) break;
        void* cfunc = nullptr;
        const bool is_c = top_closure_is_c(L, &cfunc);
        lua_pop(L, 1);
        if (is_c && resolve_trampoline_target(cfunc) ==
                        reinterpret_cast<void*>(&newcclosure_handler)) {
            dispatcher_level = level;
            break;
        }
    }
    if (dispatcher_level < 0) {
        ::lua_error(L);
    }

    lua_Debug ar{};
    if (!lua_getinfo(L, dispatcher_level + 1, "slfn", &ar)) {
        ::lua_error(L);
    }
    void* caller_cfunc = nullptr;
    const bool caller_is_c = top_closure_is_c(L, &caller_cfunc);
    lua_pop(L, 1);

    std::string rewritten = message;
    if (ar.short_src && ar.currentline > 0) {
        const std::string prefix = std::string(ar.short_src) + ":" +
                                   std::to_string(ar.currentline) + ": ";
        if (rewritten.rfind(prefix, 0) == 0) {
            rewritten.erase(0, prefix.size());
        }
    }
    if (!caller_is_c) {
        rewritten += newcclosure_marker();
    }

    lua_pop(L, 1);
    ::lua_pushlstring(L, rewritten.data(), rewritten.size());
    ::lua_error(L);
    return 0;  // unreachable (lua_error throws), keeps compilers quiet
}

int newcclosure_handler(lua_State* L) {
    const int nargs = ::lua_gettop(L);
    const int fn_ref = static_cast<int>(::lua_tointeger(L, lua_upvalueindex(1)));
    ::lua_rawgeti(L, LUA_REGISTRYINDEX, fn_ref);
    ::lua_insert(L, 1);
    const int status = ::lua_pcall(L, nargs, LUA_MULTRET, 0);
    if (status != LUA_OK) {
        ::lua_error(L);
    }
    return ::lua_gettop(L);
}

int newcclosure_api(lua_State* L) {
    ::luaL_checktype(L, 1, LUA_TFUNCTION);
    const char* dbg_name = (::lua_type(L, 2) == LUA_TSTRING) ? ::lua_tolstring(L, 2, nullptr) : nullptr;
    ::lua_pushvalue(L, 1);
    const int fn_ref = ::lua_ref(L, -1);
    ::lua_settop(L, -2);
    ::lua_pushinteger(L, fn_ref);
    ::lua_pushcclosurek(L, &newcclosure_handler, dbg_name, 1, &newcclosure_continuation);
    return 1;
}

void ensure_console_allocated() {
    open_potassium::alloc_executor_console();
}

void destroy_console_window() {
    open_potassium::free_executor_console();
}

// @0x1802b3020: Register a Drawing object with the render cache.
void register_drawing_object(void* obj) {
    register_drawing_external(obj);
}

void destroy_drawing_object(void* obj) {
    destroy_drawing_or_script_object(nullptr, obj);
}

// Implemented in overlay/imgui_bridge.cpp (WIC decode + DX11 texture upload).
void* create_d3d_srv_from_image_bytes(const std::string& bytes);

void defer_release_d3d_srv(void* srv) {
    if (srv) {
        static_cast<IUnknown*>(srv)->Release();
    }
}

// Implemented in overlay/imgui_bridge.cpp (ImGui font atlas).
void* load_imgui_font_from_memory(const void* data, size_t size, float px_size);

roblox::Vec2f calc_imgui_text_size(int /*font_index*/, float font_size, const char* text) {
    if (!text || font_size <= 0.0f) return {0.0f, font_size};
    if (ImGui::GetCurrentContext()) {
        ImFont* font = ImGui::GetIO().FontDefault;
        const ImVec2 measured = font
            ? font->CalcTextSizeA(font_size, FLT_MAX, 0.0f, text)
            : ImGui::CalcTextSize(text);
        return {measured.x, measured.y > 0.0f ? measured.y : font_size};
    }
    // Pre-context fallback (font atlas not built yet): 0.5 em per byte.
    return {static_cast<float>(std::strlen(text)) * (font_size * 0.5f), font_size};
}

} // namespace luau

// ============================================================================
// `open_potassium::apis` Shared Helpers Needed by `fflags.cpp`, `filesystem.cpp`,
// `instances.cpp`, and `scripts_env.cpp`
// ============================================================================

namespace apis {

struct FastFlagEntry;

namespace {

uint64_t fnv1a64(const std::string& text) {
    uint64_t hash = 0xCBF29CE484222325ULL;
    for (unsigned char byte : text) {
        hash = (hash ^ byte) * 0x100000001B3ULL;
    }
    return hash;
}

// @_DAT_1804f47e8: `GetModuleHandleA(nullptr) + 0x86780E8` points at the host
// FFlag bank pointer (initializer @0x180063d40).
void* host_fflag_bank() {
    auto* host = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr));
    if (!host) return nullptr;
    void* bank = nullptr;
    if (!safe_read(host + 0x86780E8, &bank, sizeof(bank))) return nullptr;
    return bank;
}

} // namespace

// @0x180265bc0: FNV-1a 64-bit lookup in the Roblox FastFlag bank. Layout is
// the MSVC unordered_map used by the client: bucket array at +0x18, bucket
// mask at +0x30, node key at +0x10 (std::string) and value at +0x30.
FastFlagEntry* lookup_fast_flag(const std::string& name) {
    auto* bank = static_cast<uint8_t*>(host_fflag_bank());
    if (!bank) return nullptr;

    const uint64_t mask = safe_read_value<uint64_t>(bank + 0x30, 0);
    auto* buckets = safe_read_value<uint8_t*>(bank + 0x18, nullptr);
    auto* sentinel = safe_read_value<uint8_t*>(bank + 0x08, nullptr);
    if (!buckets || !sentinel) return nullptr;

    const uint64_t index = fnv1a64(name) & mask;
    auto* first = safe_read_value<uint8_t*>(buckets + index * 0x10, nullptr);
    auto* node = safe_read_value<uint8_t*>(buckets + 0x08 + index * 0x10, nullptr);
    if (!node || node == sentinel) return nullptr;

    for (int guard = 0; guard < 4096 && node && node != sentinel; ++guard) {
        auto* key_data = safe_read_value<uint8_t*>(node + 0x10, nullptr);
        const uint64_t key_len = safe_read_value<uint64_t>(node + 0x20, 0);
        if (key_data && key_len == name.size() &&
            safe_range(key_data, name.size())) {
            bool equal = true;
            for (size_t i = 0; i < name.size(); ++i) {
                uint8_t byte = 0;
                if (!safe_read(key_data + i, &byte, 1) || byte != static_cast<uint8_t>(name[i])) {
                    equal = false;
                    break;
                }
            }
            if (equal) {
                return reinterpret_cast<FastFlagEntry*>(
                    safe_read_value<uint8_t*>(node + 0x30, nullptr));
            }
        }
        if (node == first) break;
        node = safe_read_value<uint8_t*>(node + 0x08, nullptr);
    }
    return nullptr;
}

// @0x1804feb00: Set a FastFlag through the host bank. The original calls a
// function pointer supplied by the loader; the reconstructed build uses the
// entry's public vtable to update string flags and rejects unsupported types
// instead of writing into an unverified layout.
bool set_fast_flag_raw(void* /*bank*/, const std::string* name, const std::string* val, int /*flags*/) {
    if (!name || !val) return false;
    FastFlagEntry* entry = lookup_fast_flag(*name);
    if (!entry) return false;

    using GetTypeFn = int32_t(__fastcall*)(const FastFlagEntry*);
    auto** vtable = *reinterpret_cast<void***>(entry);
    if (!vtable || !safe_range(vtable, sizeof(void*) * 0x19)) return false;
    auto get_type = reinterpret_cast<GetTypeFn>(vtable[0xC0 / 8]);
    if (!get_type || get_type(entry) != 2) {
        return false; // numeric/bool flags need the host setter (not exported)
    }

    auto* string_value = reinterpret_cast<std::string*>(
        reinterpret_cast<uint8_t*>(entry) + 0xC0);
    if (!safe_range(string_value, sizeof(std::string))) return false;
    *string_value = *val;
    return true;
}

void collect_all_lua_threads(std::vector<lua_State*>& out, lua_State* L) {
    luau::collect_registry_threads(L, out);
}

int compile_and_load_source(lua_State* L, const std::string& src, const char* chunkname) {
    return luau::compile_and_load_chunk(L, src, chunkname);
}

void tag_proto_as_executor(void* proto) {
    mark_proto_tree_executor(nullptr, proto);
}

void push_roblox_instance(lua_State* L, void* instance_ptr) {
    luau::push_roblox_instance(L, instance_ptr);
}

bool check_instance_is_a(void* instance_ptr, const char* class_name) {
    if (!instance_ptr || !class_name || !luau::is_readable_pointer(instance_ptr)) return false;
    auto* cls_desc = roblox::read_field<uint8_t*>(instance_ptr, roblox::instance_offsets::kClassDescriptor);
    if (!cls_desc || !luau::is_readable_pointer(cls_desc)) return false;
    auto* name_ptr = roblox::read_field<const std::string*>(cls_desc, roblox::instance_offsets::kClassName);
    if (!name_ptr || !luau::is_readable_pointer(name_ptr)) return false;
    return *name_ptr == class_name;
}

// @0x1802ce130 / ClassDescriptor reflection: find a property descriptor by
// name. The class descriptor stores an array of 16-byte entries at +0x40 and
// the entry count at +0x48; each entry's first pointer is a PropertyDescriptor
// whose `std::string` name lives at +0x08. This is the same walk used by
// `gethiddenproperties` (`@0x180276e10`).
void* find_property_descriptor(void* instance_ptr, const char* prop_name) {
    if (!instance_ptr || !prop_name) return nullptr;
    if (!luau::is_readable_pointer(instance_ptr)) return nullptr;

    auto* class_desc = roblox::read_field<uint8_t*>(
        instance_ptr, roblox::instance_offsets::kClassDescriptor);
    if (!class_desc || !luau::is_readable_pointer(class_desc)) return nullptr;

    auto* entries = roblox::read_field<uint8_t*>(
        class_desc, roblox::instance_offsets::kPropertyTable);
    const size_t count = roblox::read_field<size_t>(
        class_desc, roblox::instance_offsets::kPropertyCount);
    if (!entries || count == 0 || count > 65536) return nullptr;

    const std::string wanted(prop_name);
    for (size_t i = 0; i < count; ++i) {
        auto* entry = entries + i * 16;
        if (!luau::is_readable_pointer(entry)) return nullptr;
        auto* descriptor = *reinterpret_cast<uint8_t**>(entry);
        if (!descriptor || !luau::is_readable_pointer(descriptor)) continue;

        auto* name = reinterpret_cast<std::string*>(
            descriptor + 0x08);
        if (!luau::is_readable_pointer(name)) continue;
        if (*name == wanted) return descriptor;
    }
    return nullptr;
}

void collect_all_instances(lua_State* L, bool nil_only, std::vector<void*>& out) {
    out.clear();
    if (!L) return;
    ::lua_pushlightuserdatatagged(L, luau::get_instance_bridge_registry_key(), 0);
    ::lua_rawget(L, luau::LUA_REGISTRYINDEX);
    if (::lua_type(L, -1) == ::LUA_TTABLE) {
        ::lua_pushnil(L);
        while (::lua_next(L, -2) != 0) {
            if (::lua_type(L, -2) == ::LUA_TLIGHTUSERDATA) {
                void* inst = ::lua_tolightuserdata(L, -2);
                if (inst && luau::is_readable_pointer(inst)) {
                    void* parent = roblox::read_field<void*>(inst, roblox::instance_offsets::kParent);
                    if (!nil_only || parent == nullptr) {
                        out.push_back(inst);
                    }
                }
            }
            ::lua_settop(L, -2);
        }
    }
    ::lua_settop(L, -2);
}

void collect_gc_objects(lua_State* L, bool include_tables, std::vector<roblox::LuauTValue>& out) {
    out.clear();
    if (!L) return;
    struct GcCollectCtx {
        bool include_tables;
        std::vector<roblox::LuauTValue>* out;
    } ctx{include_tables, &out};

    ::luaM_visitgco(L, &ctx, [](void* raw, lua_Page* /*page*/, GCObject* gco) -> bool {
        auto* c = static_cast<GcCollectCtx*>(raw);
        const uint8_t tt = gco->gch.tt;
        if (tt == LUA_TFUNCTION || tt == LUA_TUSERDATA || (c->include_tables && tt == LUA_TTABLE)) {
            roblox::LuauTValue tv{};
            tv.value.gc = gco;
            tv.extra    = 0;
            tv.tt       = tt;
            c->out->push_back(tv);
        }
        return false;
    });
}

} // namespace apis

} // namespace open_potassium
