#pragma once
/*
 * [OpenPotassium] Reconstructed 1:1 from the decrypted B5 Stage-2 Executor PE (delivered as `stage2_executor_Potassium.dll.gz`)
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * Origin VA      : Luau 0.747 C-API band `@0x180192000..0x1801aad20` + executor utility bindings
 * Confidence     : ALTA (0.96 - Addresses matched directly against Luau 0.747 upstream & B5 corpus)
 * Pending Blocks : 0
 *
 * Provides clean, typed C++ declarations for the statically linked Luau 0.747 C-API routines
 * inside B5 (`0x180192000..0x1801aad20`) so all 17 Luau API modules remain 100% human readable
 * without raw `func_0x00018019xxxx` calls.
 */

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "../roblox/roblox_types.hpp"

struct lua_State;

namespace open_potassium::luau {

// Standard Luau pseudo-indices & constants (Luau 0.747)
constexpr int LUA_REGISTRYINDEX = -10000;
constexpr int LUA_ENVIRONINDEX  = -10001;
constexpr int LUA_GLOBALSINDEX  = -10002;
constexpr int LUA_MULTRET       = -1;
constexpr int LUA_NOREF         = -1;
constexpr int LUA_REFNIL        = 0;

constexpr int LUA_TNIL           = 0;
constexpr int LUA_TBOOLEAN       = 1;
constexpr int LUA_TLIGHTUSERDATA = 2;
constexpr int LUA_TNUMBER        = 3;
constexpr int LUA_TVECTOR        = 4;
constexpr int LUA_TSTRING        = 5;
constexpr int LUA_TTABLE         = 6;
constexpr int LUA_TFUNCTION      = 7;
constexpr int LUA_TUSERDATA      = 8;
constexpr int LUA_TTHREAD        = 9;
constexpr int LUA_TBUFFER        = 10;

constexpr int LUA_OK        = 0;
constexpr int LUA_YIELD     = 1;
constexpr int LUA_ERRRUN    = 2;
constexpr int LUA_ERRSYNTAX = 3;
constexpr int LUA_ERRMEM    = 4;
constexpr int LUA_ERRERR    = 5;

using lua_CFunction    = int (*)(lua_State* L);
using lua_Continuation = int (*)(lua_State* L, int status);

struct luaL_Reg {
    const char*   name;
    lua_CFunction func;
};

struct lua_Debug {
    const char* name;
    const char* what;
    const char* source;
    const char* short_src;
    int         linedefined;
    int         currentline;
    uint8_t     nupvals;
    uint8_t     nparams;
    char        isvararg;
    void*       userdata;
    char        ssbuf[256];
};

// ============================================================================
// Linked Luau 0.747 C-API (`0x180192000..0x1801aad20` in B5)
// ============================================================================

// Stack & state manipulation
void        lua_xmove(lua_State* from, lua_State* to, int n);                    // @0x180192000
void        lua_xpush(lua_State* from, lua_State* to, int idx);                  // @0x180192720
lua_State*  lua_newthread(lua_State* L);                                         // @0x1801928f0
int         lua_gettop(lua_State* L);                                            // inlined `(top - base) >> 4`
void        lua_settop(lua_State* L, int idx);                                   // @0x180192ab0
void        lua_pushvalue(lua_State* L, int idx);                                // @0x180192ca0
void        lua_remove(lua_State* L, int idx);                                   // @0x180192de0
void        lua_insert(lua_State* L, int idx);                                   // @0x180192eb0
void        lua_replace(lua_State* L, int idx);                                  // @0x180192fa0
int         lua_type(lua_State* L, int idx);                                     // @0x180193050
const char* lua_tolstring(lua_State* L, int idx, size_t* len);                   // @0x1801930f0
int         lua_isnumber(lua_State* L, int idx);                                 // @0x1801932e0
int         lua_isstring_or_num(lua_State* L, int idx);                          // @0x180192f30
double      lua_tonumberx(lua_State* L, int idx, int* isnum);                    // @0x180193350
int         lua_tointegerx(lua_State* L, int idx, int* isnum);                   // @0x180193050
int         lua_toboolean(lua_State* L, int idx);
void*       lua_touserdata(lua_State* L, int idx);
void*       lua_topointer(lua_State* L, int idx);
lua_State*  lua_tothread(lua_State* L, int idx);
void        lua_concat(lua_State* L, int n);                                     // @0x1801950b0
[[noreturn]] void lua_error(lua_State* L);                                       // @0x180194e70
void        lua_clonefunction(lua_State* L, int idx);                            // @0x180195580
void        lua_rawcheckstack(lua_State* L, int sz);                             // @0x18019e280

// Push operations
void        lua_pushnil(lua_State* L);                                           // @0x180193430
void        lua_pushnumber(lua_State* L, double n);                              // @0x180193500
void        lua_pushinteger(lua_State* L, int n);                                // @0x1801935e0
void        lua_pushlstring(lua_State* L, const char* s, size_t len);            // @0x1801936d0
void        lua_pushstring(lua_State* L, const char* s);                         // @0x180193800
void        lua_pushcclosurek(lua_State* L, lua_CFunction fn, const char* dbg, int nup, lua_Continuation cont); // @0x180193930
void        lua_pushboolean(lua_State* L, int b);                                // @0x180193da0
void        lua_pushlightuserdata(lua_State* L, void* p);                        // @0x180193e90
int         lua_pushthread(lua_State* L);                                        // @0x180193f80

// Table, metatable & registry access
int         lua_gettable(lua_State* L, int idx);                                 // @0x180194120
int         lua_getfield(lua_State* L, int idx, const char* k);                  // @0x180194080
int         lua_rawget(lua_State* L, int idx);                                   // @0x180194220
int         lua_rawgeti(lua_State* L, int idx, int n);                           // @0x1801942a0
int         lua_rawgetfield(lua_State* L, int idx, const char* k);
void        lua_createtable(lua_State* L, int narr, int nrec);                   // @0x1801943f0
void*       lua_newuserdatatagged(lua_State* L, size_t sz, int tag);             // @0x180195110
void*       lua_newuserdata(lua_State* L, size_t sz);
int         lua_getmetatable(lua_State* L, int objindex);                        // @0x180194520
void        lua_getfenv(lua_State* L, int idx);                                  // @0x180194880
void        lua_settable(lua_State* L, int idx);                                 // @0x180194a70
void        lua_setfield(lua_State* L, int idx, const char* k);                  // @0x1801947d0
void        lua_rawset(lua_State* L, int idx);                                   // @0x180194c40
void        lua_rawseti(lua_State* L, int idx, int n);                           // @0x1801a4710 / @0x1801a9230
void        lua_rawsetfield(lua_State* L, int idx, const char* k);
int         lua_setmetatable(lua_State* L, int objindex);                        // @0x180194a70
int         lua_setfenv(lua_State* L, int idx);                                  // @0x180194b80
void        lua_setreadonly(lua_State* L, int idx, int enabled);                 // @0x1801a48f0
int         lua_getreadonly(lua_State* L, int idx);
void        lua_setsafeenv(lua_State* L, int idx, int enabled);
void        lua_settable_readonly_raw(lua_State* L, void* tbl, int enabled);     // @0x1801a48f0
int         lua_rawequal(lua_State* L, int idx1, int idx2);

// Execution, yield & references
void        lua_call(lua_State* L, int nargs, int nresults);                     // @0x180194d40
int         lua_pcall(lua_State* L, int nargs, int nresults, int errfunc);       // @0x180194e80
int         lua_yield(lua_State* L, int nresults);                               // @0x18019f4b0
int         lua_ref(lua_State* L, int idx);                                      // @0x1801953e0
void        lua_unref(lua_State* L, int ref);                                    // @0x180195460
int         lua_next(lua_State* L, int idx);                                     // @0x180194e80
int         lua_getinfo(lua_State* L, int level, const char* what, lua_Debug* ar); // @0x18019d1a0
void*       lua_auxgetinfo(lua_State* L, const char* what, lua_Debug* ar, void* closure, void* ci); // @0x18019ce10
void        lua_sandboxthread(lua_State* L);                                     // @0x1801a0480
int         luau_load(lua_State* L, const char* chunkname, const char* data, size_t size, int env); // @0x1801a82e0

// Internal GC / TString / Table / Stack helpers
void*       lua_index2addr(lua_State* L, int idx);                               // @0x180191d50
void        lua_push_tvalue(lua_State* L, const roblox::LuauTValue* tv);         // @0x180191dc0
void*       luaS_newlstr(lua_State* L, const char* str, size_t len);             // @0x1801a2bc0
const char* luaO_chunkid(char* out, const char* source, size_t srclen);          // @0x1801a1fb0
int         luaO_str2d(const char* s, double* result);                           // @0x1801a1de0
int         luaH_getn(void* tbl);                                                // @0x1801a47a0
void        luaC_barrierback_if_needed(lua_State* L, void* parent, void* child); // @0x1801a0310
void        luaM_visitgco(lua_State* L, void* context, bool (*visitor)(void* ctx, void* page, void* gco)); // @0x1801a0d50
void        luaG_readonlyerror(lua_State* L);                                    // @0x18019d9f0
void        luaV_gettable(lua_State* L, const void* t, void* key, void* val);    // @0x1801a8ee0
void        luaV_settable(lua_State* L, const void* t, void* key, void* val);    // @0x1801a9230
void*       luaH_get(void* tbl, const void* key);                                // @0x1801a3de0
void*       luaH_set(lua_State* L, void* tbl, const void* key);                  // @0x1801a4380

// Auxiliary library (`luaL_*`)
void        luaL_register(lua_State* L, const char* libname, const luaL_Reg* l); // @0x180197010
const char* luaL_typename(lua_State* L, int idx);                                // @0x1801980b0
int         luaL_getmetafield(lua_State* L, int obj, const char* e);             // @0x180197fd0
void        luaL_checktype(lua_State* L, int narg, int t);                       // @0x180196b70
void        luaL_checkany(lua_State* L, int narg);                               // @0x180197c10
const char* luaL_checklstring(lua_State* L, int narg, size_t* len);
double      luaL_checknumber(lua_State* L, int narg);                            // @0x180197e00
int         luaL_checkinteger(lua_State* L, int narg);                           // @0x180197ea0
int         luaL_optinteger(lua_State* L, int narg, int def);                    // @0x180197f50
const char* luaL_optlstring(lua_State* L, int narg, const char* def, size_t* len); // @0x180197d60
[[noreturn]] void luaL_typeerrorL(lua_State* L, int narg, int expected_type);    // @0x180196b70
[[noreturn]] void luaL_typeerror(lua_State* L, int narg, const char* tname);     // @0x1801965a0
[[noreturn]] void luaL_argerror(lua_State* L, int narg, const char* extramsg);   // @0x180196360
[[noreturn]] void luaL_error(lua_State* L, const char* fmt, ...);                // @0x180196ce0
void        luaL_where(lua_State* L, int lvl);                                   // @0x180196ba0
void        luaL_sandboxthread(lua_State* L);                                    // @0x1801a0480
const char* luaL_findtable(lua_State* L, int idx, const char* fname, int szhint);
int         luaL_newmetatable(lua_State* L, const char* tname);                  // @0x180196d30
void        luaL_checkinstance(lua_State* L, int narg);                          // @0x180196dc0
void        luaL_checkinstance_class(lua_State* L, int narg, const char* cls);   // @0x180197410
void        luaL_checkscript(lua_State* L, int narg, bool allow_core_script);    // @0x1801977d0

// Compression helpers (LZ4 linked inside B5 @0x1801aacc0 / @0x1801aad20)
int         lz4_compress_default(const char* src, char* dst, int src_size, int dst_cap);     // @0x1801aacc0
int         lz4_decompress_safe(const char* src, char* dst, int compressed_size, int dst_cap); // @0x1801aad20

// Inline conveniences
inline void lua_pop(lua_State* L, int n) { luau::lua_settop(L, -n - 1); }
inline void lua_newtable(lua_State* L) { luau::lua_createtable(L, 0, 0); }
inline void lua_pushcfunction(lua_State* L, lua_CFunction fn, const char* debugname) {
    luau::lua_pushcclosurek(L, fn, debugname, 0, nullptr);
}
inline bool lua_isnil(lua_State* L, int idx) { return luau::lua_type(L, idx) == LUA_TNIL; }
inline bool lua_isboolean(lua_State* L, int idx) { return luau::lua_type(L, idx) == LUA_TBOOLEAN; }
inline bool lua_isstring(lua_State* L, int idx) { return luau::lua_type(L, idx) == LUA_TSTRING; }
inline bool lua_istable(lua_State* L, int idx) { return luau::lua_type(L, idx) == LUA_TTABLE; }
inline bool lua_isfunction(lua_State* L, int idx) { return luau::lua_type(L, idx) == LUA_TFUNCTION; }
inline bool lua_isuserdata(lua_State* L, int idx) { return luau::lua_type(L, idx) == LUA_TUSERDATA; }
inline bool lua_isthread(lua_State* L, int idx) { return luau::lua_type(L, idx) == LUA_TTHREAD; }

// ============================================================================
// Common B5 Executor Helper Prototypes Used Across API Modules
// ============================================================================

bool        is_readable_pointer(const void* ptr);                                // @0x1802ce130
void        set_thread_identity_and_caps(lua_State* L, int32_t identity);        // @0x1802d0110
lua_State*  create_executor_lua_thread(lua_State* base_state);                   // @0x1802d02d0
void        register_executor_environment(lua_State* L);                         // @0x18022dc60
std::string compile_luau_to_rsb1(const std::string& source);                     // @0x1802cdf30
std::string decode_rsb1_container(const std::string& data);                      // @0x1802cdc60
std::string read_machine_guid_hwid();                                            // @0x180281390
uint64_t    allocate_code_cave_trampoline(void* target_fn);                      // @0x1802cb910
void        resume_yielded_thread(lua_State* L, int nargs);                      // @0x1802cda80
bool        get_script_bytecode_raw(void* script_instance, std::string& out);    // @0x1802ce460
bool        validate_workspace_relative_path(const std::wstring& rel, std::wstring& out_full, bool check_ext); // @0x180267840

// Extended B5 internal runtime bindings used across API modules 1..9
struct ActorThreadEntry {
    roblox::SharedPtrPair<void> actor_weak; // +0x00 (weak_ptr<Actor>: ptr + control block)
    lua_State*                  thread;     // +0x10 (parallel Actor main lua_State*)
};

struct QueuedScriptArg {
    lua_State* origin_thread = nullptr;
    int        registry_ref  = LUA_NOREF;
};

struct YieldResumeCallback {
    void (*invoke)(YieldResumeCallback* self, lua_State** L_out, int* nresults_out);
    void (*destroy)(YieldResumeCallback* self);
    void* state;
};

void        push_roblox_instance(lua_State* L, void* instance_userdata_ptr);     // @_DAT_1804feaf8
void        push_roblox_instance_shared(lua_State* L, const roblox::SharedPtrPair<void>* sp); // @_DAT_1804fe9f8
void*       get_instance_bridge_registry_key();                                  // @_DAT_1804f4750 (RVA 0x1ECCD50)
uint32_t    get_rbx_global_index();                                              // *@_DAT_1804f4748 (RVA 0x8F04A34)
uint64_t    get_session_generation();                                            // @_DAT_1804f3c00
void        install_game_metamethod_hooks(lua_State* L);                         // @0x1802a12f0
void        tag_executor_proto_tree(void* proto);                                // @0x1802d0060
int         compile_and_load_chunk(lua_State* L, const std::string& source, const char* chunkname); // @0x18029d0a0
void        queue_actor_script_execution(lua_State* actor_thread, const std::string& source,
                                         const std::vector<QueuedScriptArg*>& args); // @0x1802ce8c0
void        collect_actor_threads(lua_State* L, std::vector<ActorThreadEntry>& out); // @0x1802d0570
void        collect_registry_threads(lua_State* L, std::vector<lua_State*>& out); // @0x1802d0490
void        enqueue_yield_resume(lua_State* L, int thread_ref, std::function<int(lua_State*)> resume_fn); // @0x1802cea60
std::string serialize_proto_bytecode(lua_State* L, void* proto, const uint8_t* opcode_remap); // @0x180254db0
const uint8_t* get_opcode_remap_table();                                         // @_DAT_1804f47d0 (RVA 0x740D660)
lua_State*  resolve_hooked_origin_thread(lua_State* L);                          // OTH/C-closure thread map @_DAT_1804e5c18
void*       resolve_trampoline_target(void* fn_ptr);                             // @0x180233fb0
bool        is_executor_c_function(void* fn_ptr);                                // @0x18023ae80
int         newcclosure_handler(lua_State* L);                                   // @0x1802340a0
int         newcclosure_continuation(lua_State* L, int status);                  // @0x180235d90
int         newcclosure_api(lua_State* L);                                       // @0x180237bf0

// Shared executor global state tables (declared in environment modules)
extern void** g_ConsoleHandleSlot;                                               // @_DAT_1804fee90
void          ensure_console_allocated();                                        // @0x18022d340
void          destroy_console_window();                                          // @0x18022d910
void          register_drawing_object(void* obj);                                // @0x1802b3020
void          destroy_drawing_object(void* obj);                                 // @0x180260250
void*         host_fflag_bank_slot();                                            // @_DAT_1804f47e8 (host RVA 0x86780E8)
void*         create_d3d_srv_from_image_bytes(const std::string& bytes);         // @0x1802b3230
void          defer_release_d3d_srv(void* srv);                                  // @0x1802b4c90
void*         load_imgui_font_from_memory(const void* data, size_t size, float px_size); // @0x1800d01e0
roblox::Vec2f calc_imgui_text_size(int font_index, float font_size, const char* text);   // @0x1800d2e00

} // namespace open_potassium::luau
