#include "../api_modules.hpp"
#include "../luau_internal.hpp"
#include "../../roblox/roblox_types.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>

namespace open_potassium::apis {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;

namespace {

// NewCClosure wrapper metadata (@0x180237bf0 / @0x1802340a0 / @_DAT_1804e5b98)
struct NewCClosureRecord {
    uint8_t     is_metamethod = 0;       // +0x00
    const char* metamethod_name = nullptr; // +0x08
    void*       wrapped_closure = nullptr; // +0x10
    void*       cloned_original = nullptr; // +0x18
};

// Map from wrapped C Closure* -> NewCClosureRecord* (@_DAT_1804e5b98)
std::unordered_map<void*, NewCClosureRecord*> g_newcclosure_map;

// Map from hooked Closure* -> saved original cloned Closure* (@_DAT_1804fef40)
std::map<void*, void*> g_hooked_originals;

// Set of C function pointers that should not be wrapped in trampoline (@_DAT_1804f5528)
std::unordered_set<void*> g_unwrapped_cfuncs;

// Stack-hidden Closure* list (@_DAT_1804e5df0..@_DAT_1804e5df8)
std::vector<void*> g_stack_hidden_closures;

// Saved original C-function pointers patched by setstackhidden
lua_CFunction g_orig_debug_info      = nullptr; // @_DAT_1804f5858
lua_CFunction g_orig_debug_traceback = nullptr; // @_DAT_1804f5850
lua_CFunction g_orig_getfenv         = nullptr; // @_DAT_1804f5860
lua_CFunction g_orig_error           = nullptr; // @_DAT_1804f5880

// Cached code-cave trampolines for stack-hidden wrappers
uint64_t g_tramp_debug_info      = 0; // @_DAT_1804f3b20
uint64_t g_tramp_debug_traceback = 0; // @_DAT_1804f3b28
uint64_t g_tramp_getfenv         = 0; // @_DAT_1804f3b10
uint64_t g_tramp_error           = 0; // @_DAT_1804f3b18

// Special Roblox/executor C functions excluded from isexecutorclosure (@0x1802882a0, @0x180287cb0)
extern "C" void* const kExcludedCClosureA = reinterpret_cast<void*>(0x1802882a0ULL);
extern "C" void* const kExcludedCClosureB = reinterpret_cast<void*>(0x180287cb0ULL);

// 51-character identifier alphabet used by hookfunction/newlclosure/hookmetamethod (@UNK_18048c380)
static constexpr const char kRandomIdentCharset[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijlmnopqrstuvwxyz";
static constexpr int kRandomIdentMod = 51; // 0x33

std::string generate_random_identifier(size_t length) {
    std::string out;
    out.reserve(length);
    for (size_t i = 0; i < length; ++i) {
        out.push_back(kRandomIdentCharset[std::rand() % kRandomIdentMod]);
    }
    return out;
}

inline LuauTValue* stack_slot_or_null(lua_State* L, int arg_idx) noexcept {
    auto* base = read_field<LuauTValue*>(L, lua_state_offsets::kStackBase);
    auto* top  = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
    LuauTValue* slot = base + (arg_idx - 1);
    return (slot < top) ? slot : nullptr;
}

inline void* extract_gc_or_userdata_ptr(const LuauTValue* tv) noexcept {
    if (!tv) return nullptr;
    if (tv->tt == LUA_TUSERDATA) {
        return static_cast<uint8_t*>(tv->value.gc) + 0x10;
    }
    if (tv->tt == LUA_TLIGHTUSERDATA || tv->tt > 4) {
        return tv->value.gc;
    }
    return nullptr;
}

inline void* top_closure_ptr(lua_State* L) noexcept {
    auto* top = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
    return extract_gc_or_userdata_ptr(top - 1);
}

// Mark a Luau Proto and all sub-protos with executor flag 0x80 and full capability pointer (@0x1802d0060).
void mark_proto_as_executor(void* proto) {
    if (!proto) return;
    auto* p = static_cast<uint8_t*>(proto);
    *p |= 0x80;

    // Encoded capability userdata slot at proto + 0x18 (XOR-obfuscated self-pointer)
    auto* cap_slot = reinterpret_cast<uint64_t*>(p + 0x18);
    uint64_t* cap_box = nullptr;
    if (*cap_slot == reinterpret_cast<uint64_t>(cap_slot)) {
        cap_box = new uint64_t[2]{0, 0};
    } else {
        cap_box = reinterpret_cast<uint64_t*>(*cap_slot ^ reinterpret_cast<uint64_t>(cap_slot));
    }
    cap_box[0] = 0x7FFFFFFFFFFFFFFFULL;
    *cap_slot = reinterpret_cast<uint64_t>(cap_slot) ^ reinterpret_cast<uint64_t>(cap_box);

    const int32_t num_sub = read_field<int32_t>(p, 0xA4);
    if (num_sub > 0) {
        auto** sub_protos = read_field<void**>(p, 0x48);
        for (int32_t i = 0; i < num_sub; ++i) {
            tag_executor_proto_tree(sub_protos[i]);
        }
    }
}

// Compile a tiny Luau wrapper `return <rand_ident>(...)` bound to a read-only proxy env table.
void* wrap_closure_in_luau_trampoline(lua_State* L, int target_ref, const char* debug_name_opt) {
    auto* gc_threshold = read_field<uint64_t*>(L, lua_state_offsets::kGlobalState);
    const uint64_t saved_threshold = *gc_threshold;
    *gc_threshold = UINT64_MAX;

    const std::string ident = generate_random_identifier(8);

    // Create sandbox env table with metatable { __index = _G } (readonly metatable)
    lua_createtable(L, 0, 0);
    lua_createtable(L, 0, 0);
    lua_pushvalue(L, LUA_GLOBALSINDEX);
    lua_setfield(L, -2, "__index");
    {
        auto* top = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
        lua_settable_readonly_raw(L, (top - 1)->value.gc, 1);
    }
    lua_setmetatable(L, -2);

    // Put target closure at env[ident]
    lua_rawgeti(L, LUA_REGISTRYINDEX, target_ref);
    lua_setfield(L, -2, ident.c_str());

    const std::string chunk_src = "return " + ident + "(...)";
    const int load_res = compile_and_load_chunk(L, chunk_src, nullptr);
    if (load_res != LUA_OK) {
        *gc_threshold = saved_threshold;
        luaL_error(L, "failed to deserialize");
    }

    lua_ref(L, -1);
    // Swap [env, loaded_fn] -> [loaded_fn, env], then lua_setfenv(loaded_fn)
    lua_insert(L, -2);
    lua_setfenv(L, -2);

    void* new_closure = top_closure_ptr(L);
    if (debug_name_opt != nullptr) {
        void* tstr = luaS_newlstr(L, debug_name_opt, std::strlen(debug_name_opt));
        auto* proto = read_field<uint8_t*>(new_closure, closure_offsets::kCFuncOrProto);
        // Luau relative-pointer encoding at proto + 0x40 (debugname = &field - tstr)
        const intptr_t field_addr = reinterpret_cast<intptr_t>(proto + 0x40);
        write_field<intptr_t>(proto, 0x40, field_addr - reinterpret_cast<intptr_t>(tstr));
    }

    mark_proto_as_executor(read_field<void*>(new_closure, closure_offsets::kCFuncOrProto));

    *gc_threshold = saved_threshold;
    return new_closure;
}

// Compute SHA-384 lower-hex string (Crypto++ SHA384 + HexEncoder(uppercase=false) @0x180238570)
std::string sha384_hex(const std::string& input) {
    std::string hex;
    BCRYPT_ALG_HANDLE h_alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&h_alg, BCRYPT_SHA384_ALGORITHM, nullptr, 0) != 0) return hex;

    BCRYPT_HASH_HANDLE h_hash = nullptr;
    if (BCryptCreateHash(h_alg, &h_hash, nullptr, 0, nullptr, 0, 0) == 0) {
        if (input.empty() ||
            BCryptHashData(h_hash, reinterpret_cast<PUCHAR>(const_cast<char*>(input.data())),
                           static_cast<ULONG>(input.size()), 0) == 0) {
            uint8_t digest[48] = {};
            if (BCryptFinishHash(h_hash, digest, sizeof(digest), 0) == 0) {
                static constexpr char kHex[] = "0123456789abcdef";
                hex.reserve(sizeof(digest) * 2);
                for (uint8_t b : digest) {
                    hex.push_back(kHex[(b >> 4) & 0x0F]);
                    hex.push_back(kHex[b & 0x0F]);
                }
            }
        }
        BCryptDestroyHash(h_hash);
    }
    BCryptCloseAlgorithmProvider(h_alg, 0);
    return hex;
}

// Find first stack level >= 2 matching a hidden closure (@0x180239960)
int find_hidden_stack_level(lua_State* L) {
    lua_Debug ar{};
    int level = 2;
    while (lua_getinfo(L, level, "f", &ar)) {
        void* cl = top_closure_ptr(L);
        lua_pop(L, 1);
        for (void* hidden : g_stack_hidden_closures) {
            if (hidden == cl) {
                return level;
            }
        }
        ++level;
    }
    return 0;
}

bool is_arg1_numeric(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1) return false;
    if (arg1->tt == LUA_TNUMBER) return true;
    if (arg1->tt == LUA_TSTRING) {
        double dummy = 0.0;
        const char* s = static_cast<const char*>(arg1->value.gc) + 0x18;
        return luaO_str2d(s, &dummy) != 0;
    }
    return false;
}

// Helper @0x1802394a0: validates thread/level/function and pushes resolved closure onto stack
bool resolve_debug_target_for_hidden_check(lua_State* L) {
    lua_State* target = L;
    int arg_idx = 1;
    bool has_thread = false;

    const LuauTValue* slot1 = stack_slot_or_null(L, 1);
    if (slot1 && slot1->tt == LUA_TTHREAD) {
        target = static_cast<lua_State*>(slot1->value.gc);
        arg_idx = 2;
        has_thread = true;
    }

    if (!target ||
        read_field<void*>(target, lua_state_offsets::kGlobalState) !=
        read_field<void*>(L, lua_state_offsets::kGlobalState)) {
        luaL_argerror(L, 1, "thread belongs to another vm");
    }

    const LuauTValue* level_slot = stack_slot_or_null(L, arg_idx);
    int level = 0;
    bool is_num = false;
    if (level_slot) {
        if (level_slot->tt == LUA_TNUMBER) {
            is_num = true;
        } else if (level_slot->tt == LUA_TSTRING) {
            double d = 0.0;
            is_num = luaO_str2d(static_cast<const char*>(level_slot->value.gc) + 0x18, &d) != 0;
        }
    }

    if (is_num) {
        level = lua_tointegerx(L, arg_idx, nullptr);
        if (level < 0) {
            luaL_argerror(L, arg_idx, "level can't be negative");
        }
    } else if (!has_thread && slot1 && slot1->tt == LUA_TFUNCTION) {
        level = -lua_gettop(L);
    } else {
        luaL_argerror(L, arg_idx, "function or level expected");
    }

    lua_Debug ar{};
    if (!lua_getinfo(target, level, "f", &ar)) {
        return false;
    }
    if (target != L) {
        lua_xmove(target, L, 1);
    }
    return true;
}

// Stack-hidden wrapper for `debug.info` (@0x180239a50)
int stackhidden_debug_info_hook(lua_State* L) {
    if (is_arg1_numeric(L)) {
        const int hidden_lvl = find_hidden_stack_level(L);
        if (hidden_lvl != 0 && resolve_debug_target_for_hidden_check(L)) {
            lua_pop(L, 1);
            int lvl = lua_tointegerx(L, 1, nullptr);
            if (lvl >= hidden_lvl) {
                lvl += 1;
            }
            lua_pushinteger(L, lvl);
            lua_replace(L, 1);
        }
    }
    return g_orig_debug_info(L);
}

// Stack-hidden wrapper for `debug.traceback` (@0x180239b40)
int stackhidden_debug_traceback_hook(lua_State* L) {
    lua_State* target = L;
    int msg_idx = 1;
    int lvl_idx = 2;

    const LuauTValue* slot1 = stack_slot_or_null(L, 1);
    if (slot1 && slot1->tt == LUA_TTHREAD) {
        target = static_cast<lua_State*>(slot1->value.gc);
        msg_idx = 2;
        lvl_idx = 3;
    }

    const char* msg = luaL_optlstring(L, msg_idx, nullptr, nullptr);
    int level = luaL_optinteger(L, lvl_idx, (target == L) ? 1 : 0);
    if (level < 0) {
        luaL_argerror(L, lvl_idx, "level can't be negative");
    }

    std::string out;
    if (msg) {
        out.append(msg);
        out.push_back('\n');
    }

    const int hidden_lvl = find_hidden_stack_level(L);
    lua_Debug ar{};
    while (lua_getinfo(target, level, "sln", &ar)) {
        if (ar.what && std::strcmp(ar.what, "C") != 0 && level != hidden_lvl) {
            if (ar.short_src) out.append(ar.short_src);
            if (ar.currentline > 0) {
                out.push_back(':');
                out.append(std::to_string(ar.currentline));
            }
            if (ar.name && ar.name[0] != '\0') {
                out.append(" function ");
                out.append(ar.name);
            }
            out.push_back('\n');
        }
        ++level;
    }

    lua_pushlstring(L, out.data(), out.size());
    return 1;
}

// Stack-hidden wrapper for `getfenv` (@0x18023a210)
int stackhidden_getfenv_hook(lua_State* L) {
    if (is_arg1_numeric(L)) {
        const int hidden_lvl = find_hidden_stack_level(L);
        if (hidden_lvl != 0 && resolve_debug_target_for_hidden_check(L)) {
            lua_pop(L, 1);
            int lvl = lua_tointegerx(L, 1, nullptr);
            if (lvl >= hidden_lvl) {
                lvl += 1;
            }
            lua_pushinteger(L, lvl);
            lua_replace(L, 1);
        }
    }
    return g_orig_getfenv(L);
}

// Stack-hidden wrapper for `error` (@0x18023a300)
int stackhidden_error_hook(lua_State* L) {
    const int hidden_lvl = find_hidden_stack_level(L);
    const int level = luaL_optinteger(L, 2, 1);
    lua_settop(L, 1);
    if (lua_isstring_or_num(L, 1) && hidden_lvl == 0 && level > 0) {
        luaL_where(L, level);
        lua_pushvalue(L, 1);
        lua_concat(L, 2);
    }
    lua_error(L);
}

} // namespace

// 0x180235ef0
int checkcaller(lua_State* L) {
    lua_State* origin = resolve_hooked_origin_thread(L);
    const uint8_t gc_header = read_field<uint8_t>(origin, 0x00);
    auto* extra = read_field<uint8_t*>(origin, lua_state_offsets::kUserdata);
    auto* script_ctrl = extra ? read_field<RefCountControlBlock*>(extra, 0x80) : nullptr;

    // Executor thread bit (bit 7 of lua_State byte 0) AND no live owning Roblox script weak ref.
    const bool is_exec = ((gc_header & 0x80) != 0) && (!script_ctrl || script_ctrl->uses == 0);
    lua_pushboolean(L, is_exec ? 1 : 0);
    return 1;
}

// 0x180236070
int getcallingscript(lua_State* L) {
    lua_State* origin = resolve_hooked_origin_thread(L);
    auto* extra = read_field<uint8_t*>(origin, lua_state_offsets::kUserdata);
    auto* script_ctrl = extra ? read_field<RefCountControlBlock*>(extra, 0x80) : nullptr;

    if (!script_ctrl || script_ctrl->uses == 0) {
        lua_pushnil(L);
        return 1;
    }

    // Lock weak_ptr<BaseScript> stored at extra + 0x78 (ptr) / + 0x80 (control block).
    SharedPtrPair<void> strong{};
    long cur = script_ctrl->uses;
    while (cur != 0) {
        if (InterlockedCompareExchange(&script_ctrl->uses, cur + 1, cur) == cur) {
            strong.ptr     = read_field<void*>(extra, 0x78);
            strong.control = script_ctrl;
            break;
        }
        cur = script_ctrl->uses;
    }

    if (!strong.control) {
        SharedPtrPair<void> empty{nullptr, nullptr};
        push_roblox_instance_shared(L, &empty);
    } else {
        SharedPtrPair<void> weak_arg{strong.ptr, strong.control};
        InterlockedIncrement(&strong.control->weaks);
        push_roblox_instance_shared(L, &weak_arg);

        if (InterlockedDecrement(&strong.control->uses) == 0) {
            auto destroy_fn = reinterpret_cast<void (*)(RefCountControlBlock*)>(strong.control->vtable[0]);
            destroy_fn(strong.control);
            if (InterlockedDecrement(&strong.control->weaks) == 0) {
                auto del_fn = reinterpret_cast<void (*)(RefCountControlBlock*)>(strong.control->vtable[1]);
                del_fn(strong.control);
            }
        }
    }
    return 1;
}

// 0x180236330
int hookfunction(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TFUNCTION) luaL_typeerrorL(L, 1, LUA_TFUNCTION);
    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (!arg2 || arg2->tt != LUA_TFUNCTION) luaL_typeerrorL(L, 2, LUA_TFUNCTION);

    auto* target_cl = static_cast<uint8_t*>(extract_gc_or_userdata_ptr(arg1));
    auto* hook_cl   = static_cast<uint8_t*>(extract_gc_or_userdata_ptr(arg2));

    lua_ref(L, 1);
    const uint8_t target_nups = target_cl[6];

    lua_pushvalue(L, 2);
    const int hook_ref = lua_ref(L, -1);
    lua_pop(L, 1);

    const bool target_is_c = (target_cl[3] != 0);

    if (!target_is_c) {
        // Target is an LClosure: if hook is a CClosure, wrap it into a Luau trampoline first.
        if (hook_cl[3] != 0) {
            hook_cl = static_cast<uint8_t*>(wrap_closure_in_luau_trampoline(L, hook_ref, nullptr));
            auto* extra = read_field<uint8_t*>(L, lua_state_offsets::kUserdata);
            set_thread_identity_and_caps(L, read_field<int32_t>(extra, 0x40));
            lua_pop(L, 1);
        }

        auto ncc_it = g_newcclosure_map.find(hook_cl);
        if (hook_cl[3] != 0 && ncc_it == g_newcclosure_map.end()) {
            luaL_argerror(L, 2, "expected lua closure");
        }
        if (ncc_it != g_newcclosure_map.end() && ncc_it->second && ncc_it->second->wrapped_closure) {
            hook_cl = static_cast<uint8_t*>(ncc_it->second->wrapped_closure);
        }

        uint8_t hook_nups = hook_cl[6];
        if (hook_nups > target_nups) {
            // Re-wrap hook via newlclosure so its upvalue count is 0 <= target_nups.
            lua_pushcclosurek(L, &newlclosure, nullptr, 0, nullptr);
            lua_pushvalue(L, 2);
            lua_call(L, 1, 1);
            hook_cl = static_cast<uint8_t*>(top_closure_ptr(L));
            hook_nups = hook_cl[6];
        }

        // Freeze GC while mutating the target LClosure in place.
        auto* gc_threshold = read_field<uint64_t*>(L, lua_state_offsets::kGlobalState);
        const uint64_t saved_threshold = *gc_threshold;
        *gc_threshold = UINT64_MAX;

        void* hook_proto = read_field<void*>(hook_cl, 0x18);

        // Clone original target closure onto stack as the return value.
        lua_clonefunction(L, 1);
        auto* cloned_orig = static_cast<uint8_t*>(top_closure_ptr(L));
        if (g_hooked_originals.find(target_cl) == g_hooked_originals.end()) {
            g_hooked_originals[target_cl] = cloned_orig;
        }

        // Copy env, uprefs, stacksize, proto; preserve original debugname/source/linedefined.
        write_field<void*>(target_cl, 0x10, read_field<void*>(hook_cl, 0x10));
        for (uint8_t i = 0; i < hook_nups; ++i) {
            const size_t off = 0x20 + static_cast<size_t>(i) * sizeof(LuauTValue);
            const auto tv = read_field<LuauTValue>(hook_cl, off);
            write_field<LuauTValue>(target_cl, off, tv);
            if (tv.tt > 4) {
                luaC_barrierback_if_needed(L, target_cl, tv.value.gc);
            }
        }
        target_cl[5] = hook_cl[5];
        write_field<void*>(target_cl, 0x18, hook_proto);

        // Preserve original debugname (+0x40), source (+0x08), and linedefined (+0xB4)
        auto* orig_proto = read_field<uint8_t*>(cloned_orig, 0x18);
        auto* new_proto  = static_cast<uint8_t*>(hook_proto);

        const intptr_t orig_dbg_rel = read_field<intptr_t>(orig_proto, 0x40);
        write_field<intptr_t>(new_proto, 0x40,
                              (reinterpret_cast<intptr_t>(new_proto) - reinterpret_cast<intptr_t>(orig_proto)) + orig_dbg_rel);

        const intptr_t orig_src_abs = reinterpret_cast<intptr_t>(orig_proto + 0x08) -
                                      read_field<intptr_t>(orig_proto, 0x08);
        write_field<intptr_t>(new_proto, 0x08,
                              reinterpret_cast<intptr_t>(new_proto + 0x08) - orig_src_abs);

        write_field<int32_t>(new_proto, 0xB4, read_field<int32_t>(orig_proto, 0xB4));

        *gc_threshold = saved_threshold;
    } else {
        // Target is a CClosure: ensure hook is also a CClosure with <= target_nups upvalues.
        if (hook_cl[3] == 0 || hook_cl[6] > target_nups) {
            lua_pushcclosurek(L, &newcclosure_api, nullptr, 0, &newcclosure_continuation);
            lua_pushvalue(L, 2);
            lua_call(L, 1, 1);
            hook_cl = static_cast<uint8_t*>(top_closure_ptr(L));
        }

        if (hook_cl[3] == 0) {
            luaL_argerror(L, 2, "expected c closure");
        }

        const uint8_t hook_nups = hook_cl[6];
        if (hook_nups > target_nups) {
            luaL_error(L, "hook has more upvalues than original");
        }

        // Clone original CClosure onto stack (push its upvalues + CClosure with same f/cont/debugname).
        for (uint8_t i = 0; i < target_nups; ++i) {
            const auto* upv = reinterpret_cast<const LuauTValue*>(target_cl + 0x30 + static_cast<size_t>(i) * 0x10);
            lua_push_tvalue(L, upv);
        }

        auto* orig_cfunc = read_field<lua_CFunction>(target_cl, 0x18);
        const intptr_t cont_off = read_field<intptr_t>(target_cl, 0x20) - reinterpret_cast<intptr_t>(target_cl + 0x20);
        auto* orig_cont = reinterpret_cast<lua_Continuation>(cont_off);
        auto* dbg_tstr  = read_field<const char*>(target_cl, 0x28);
        const char* dbg_name = dbg_tstr ? (dbg_tstr + 0x18) : nullptr;

        lua_pushcclosurek(L, orig_cfunc, dbg_name, target_nups, orig_cont);
        auto* cloned_orig = static_cast<uint8_t*>(top_closure_ptr(L));

        if (g_hooked_originals.find(target_cl) == g_hooked_originals.end()) {
            g_hooked_originals[target_cl] = cloned_orig;
        }

        // Propagate NewCClosure wrapper table bindings when hooking/being hooked by newcclosures.
        if (resolve_trampoline_target(reinterpret_cast<void*>(orig_cfunc)) ==
            reinterpret_cast<void*>(&newcclosure_handler)) {
            auto it = g_newcclosure_map.find(target_cl);
            if (it == g_newcclosure_map.end() || !it->second) {
                return 1;
            }
            g_newcclosure_map[cloned_orig] = it->second;
        }

        auto* hook_cfunc = read_field<void*>(hook_cl, 0x18);
        if (resolve_trampoline_target(hook_cfunc) == reinterpret_cast<void*>(&newcclosure_handler)) {
            auto it = g_newcclosure_map.find(hook_cl);
            if (it == g_newcclosure_map.end() || !it->second) {
                return 1;
            }
            g_newcclosure_map[target_cl] = it->second;
        }

        // Overwrite target CClosure upvalues, c.f, and c.cont (relative encoding).
        for (uint8_t i = 0; i < hook_nups; ++i) {
            const size_t off = 0x30 + static_cast<size_t>(i) * sizeof(LuauTValue);
            const auto tv = read_field<LuauTValue>(hook_cl, off);
            write_field<LuauTValue>(target_cl, off, tv);
            if (tv.tt > 4) {
                luaC_barrierback_if_needed(L, target_cl, tv.value.gc);
            }
        }

        write_field<void*>(target_cl, 0x18, hook_cfunc);
        const intptr_t hook_cont_rel = read_field<intptr_t>(hook_cl, 0x20) - reinterpret_cast<intptr_t>(hook_cl + 0x20);
        write_field<intptr_t>(target_cl, 0x20, reinterpret_cast<intptr_t>(target_cl + 0x20) + hook_cont_rel);
        write_field<void*>(cloned_orig, 0x10, read_field<void*>(target_cl, 0x10));
    }

    // Pin returned original closure in registry.
    lua_pushvalue(L, -1);
    lua_ref(L, -1);
    lua_pop(L, 1);
    return 1;
}

// 0x180237280
int restorefunction(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TFUNCTION) {
        luaL_typeerrorL(L, 1, LUA_TFUNCTION);
    }

    void* target_cl = arg1->value.gc;
    auto it = g_hooked_originals.find(target_cl);
    if (it == g_hooked_originals.end()) {
        luaL_error(L, "function is not hooked");
    }

    // Push saved original closure as arg 2 and invoke hookfunction(target, original).
    LuauTValue orig_tv{};
    orig_tv.value.gc = it->second;
    orig_tv.extra    = 0;
    orig_tv.tt       = LUA_TFUNCTION;
    lua_push_tvalue(L, &orig_tv);

    hookfunction(L);
    lua_pop(L, 1);

    g_hooked_originals.erase(it);
    return 0;
}

// 0x1802374f0
int isfunctionhooked(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TFUNCTION) {
        luaL_typeerrorL(L, 1, LUA_TFUNCTION);
    }

    void* target_cl = extract_gc_or_userdata_ptr(arg1);
    const bool hooked = (g_hooked_originals.find(target_cl) != g_hooked_originals.end());
    lua_pushboolean(L, hooked ? 1 : 0);
    return 1;
}

// 0x1802375c0
int iscclosure(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TFUNCTION) {
        luaL_typeerrorL(L, 1, LUA_TFUNCTION);
    }

    const bool is_c = (read_field<uint8_t>(arg1->value.gc, closure_offsets::kIsC) != 0);
    lua_pushboolean(L, is_c ? 1 : 0);
    return 1;
}

// 0x180237640
int islclosure(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TFUNCTION) {
        luaL_typeerrorL(L, 1, LUA_TFUNCTION);
    }

    const bool is_l = (read_field<uint8_t>(arg1->value.gc, closure_offsets::kIsC) == 0);
    lua_pushboolean(L, is_l ? 1 : 0);
    return 1;
}

// 0x1802376c0
int isexecutorclosure(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TFUNCTION) {
        luaL_typeerrorL(L, 1, LUA_TFUNCTION);
    }

    void* cl = extract_gc_or_userdata_ptr(arg1);
    void* fn_or_proto = read_field<void*>(cl, closure_offsets::kCFuncOrProto);

    if (read_field<uint8_t>(cl, closure_offsets::kIsC) != 0) {
        void* resolved = resolve_trampoline_target(fn_or_proto);
        bool ours = false;
        if (resolved != kExcludedCClosureA && resolved != kExcludedCClosureB) {
            ours = is_executor_c_function(resolved) ||
                   (resolved == reinterpret_cast<void*>(&newcclosure_handler));
        }
        lua_pushboolean(L, ours ? 1 : 0);
        return 1;
    }

    // LClosure: check bit 7 of Proto header byte 0, or linedefined == -1.
    bool ours = false;
    if (fn_or_proto != nullptr) {
        const auto* proto_hdr = static_cast<const int8_t*>(fn_or_proto);
        ours = (*proto_hdr < 0) || (read_field<int32_t>(fn_or_proto, 0xB4) == -1);
    }
    lua_pushboolean(L, ours ? 1 : 0);
    return 1;
}

// 0x1802377d0
int isourthread(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TTHREAD) {
        luaL_typeerrorL(L, 1, LUA_TTHREAD);
    }

    const uint8_t gc_header = read_field<uint8_t>(arg1->value.gc, 0x00);
    lua_pushboolean(L, (gc_header >> 7) & 1);
    return 1;
}

// 0x180237840
int isnewcclosure(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TFUNCTION) {
        luaL_typeerrorL(L, 1, LUA_TFUNCTION);
    }

    void* cl = extract_gc_or_userdata_ptr(arg1);
    if (read_field<uint8_t>(cl, closure_offsets::kIsC) != 0) {
        void* resolved = resolve_trampoline_target(read_field<void*>(cl, closure_offsets::kCFuncOrProto));
        lua_pushboolean(L, (resolved == reinterpret_cast<void*>(&newcclosure_handler)) ? 1 : 0);
        return 1;
    }

    lua_pushboolean(L, 0);
    return 1;
}

// 0x1802378f0
int loadstring(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TSTRING) {
        luaL_typeerrorL(L, 1, LUA_TSTRING);
    }

    size_t src_len = 0;
    const char* src_ptr = lua_tolstring(L, 1, &src_len);
    if (!src_ptr) {
        luaL_typeerrorL(L, 1, LUA_TSTRING);
    }

    const char* chunkname = "@";
    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (arg2 && arg2->tt > LUA_TNIL) {
        chunkname = lua_tolstring(L, 2, nullptr);
        if (!chunkname) {
            luaL_typeerrorL(L, 2, LUA_TSTRING);
        }
    }

    // Clear safeenv bit (+0x03) on the current thread's environment table.
    auto* env_tv = static_cast<LuauTValue*>(lua_index2addr(L, LUA_ENVIRONINDEX));
    if (env_tv && env_tv->value.gc) {
        write_field<uint8_t>(env_tv->value.gc, 0x03, 0);
    }

    const std::string bytecode = compile_luau_to_rsb1(std::string(src_ptr, src_len));
    if (luau_load(L, chunkname, bytecode.data(), bytecode.size(), 0) != LUA_OK) {
        // Return (nil, error_message)
        lua_pushnil(L);
        lua_insert(L, -2);
        return 2;
    }

    void* loaded_cl = top_closure_ptr(L);
    if (loaded_cl) {
        mark_proto_as_executor(read_field<void*>(loaded_cl, closure_offsets::kCFuncOrProto));
    }
    return 1;
}

// 0x180237e70
int newlclosure(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TFUNCTION) {
        luaL_typeerrorL(L, 1, LUA_TFUNCTION);
    }

    const char* debug_name = nullptr;
    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (arg2 && arg2->tt > LUA_TNIL) {
        debug_name = lua_tolstring(L, 2, nullptr);
        if (!debug_name) {
            luaL_typeerrorL(L, 2, LUA_TSTRING);
        }
    }

    lua_pushvalue(L, 1);
    const int target_ref = lua_ref(L, -1);
    lua_pop(L, 1);

    wrap_closure_in_luau_trampoline(L, target_ref, debug_name);
    return 1;
}

// 0x180238430
int clonefunction(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TFUNCTION) {
        luaL_typeerrorL(L, 1, LUA_TFUNCTION);
    }

    void* cl = arg1->value.gc;
    if (read_field<uint8_t>(cl, closure_offsets::kIsC) != 0) {
        void* resolved = resolve_trampoline_target(read_field<void*>(cl, closure_offsets::kCFuncOrProto));
        if (resolved == reinterpret_cast<void*>(&newcclosure_handler)) {
            auto it = g_newcclosure_map.find(cl);
            if (it != g_newcclosure_map.end() && it->second && it->second->cloned_original) {
                lua_pushcclosurek(L, &newcclosure_api, nullptr, 0, &newcclosure_continuation);
                LuauTValue inner{};
                inner.value.gc = it->second->cloned_original;
                inner.extra    = 0;
                inner.tt       = LUA_TFUNCTION;
                lua_push_tvalue(L, &inner);
                lua_call(L, 1, 1);
                return 1;
            }
        }
    }

    lua_clonefunction(L, 1);
    return 1;
}

// 0x180238570
int getfunctionhash(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TFUNCTION) {
        luaL_typeerrorL(L, 1, LUA_TFUNCTION);
    }

    if (read_field<uint8_t>(arg1->value.gc, closure_offsets::kIsC) != 0) {
        luaL_argerror(L, 1, "lua closure expected");
    }

    void* cl = extract_gc_or_userdata_ptr(arg1);
    void* proto = read_field<void*>(cl, closure_offsets::kCFuncOrProto);
    const int32_t sizecode = read_field<int32_t>(proto, 0xAC);
    const int32_t sizek    = read_field<int32_t>(proto, 0xA8);
    const auto* code       = read_field<const uint32_t*>(proto, 0x78);

    std::string material;
    for (int32_t i = 0; i < sizecode; ++i) {
        material.append(std::to_string(code[i]));
    }

    const auto* constants = read_field<const LuauTValue*>(proto, 0x70);
    for (int32_t i = 0; i < sizek; ++i) {
        const LuauTValue& k = constants[i];
        if (k.tt == LUA_TNIL) {
            material.append("nil");
        } else if (k.tt == LUA_TBOOLEAN) {
            material.append(k.value.b ? "true" : "false");
        } else if (k.tt == LUA_TNUMBER) {
            char buf[64];
            const int n = std::snprintf(buf, sizeof(buf), "%f", k.value.n);
            if (n > 0) material.append(buf, static_cast<size_t>(n));
        } else if (k.tt == LUA_TSTRING) {
            const auto* ts = static_cast<const uint8_t*>(k.value.gc);
            const uint32_t len = read_field<uint32_t>(ts, 0x14);
            material.append(reinterpret_cast<const char*>(ts + 0x18), len);
        }
    }

    const std::string digest_hex = sha384_hex(material);
    lua_pushlstring(L, digest_hex.data(), digest_hex.size());
    return 1;
}

// 0x180238ee0
int hookmetamethod(lua_State* L) {
    luaL_checkany(L, 1);

    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (!arg2 || arg2->tt != LUA_TSTRING) luaL_typeerrorL(L, 2, LUA_TSTRING);

    const LuauTValue* arg3 = stack_slot_or_null(L, 3);
    if (!arg3 || arg3->tt != LUA_TFUNCTION) luaL_typeerrorL(L, 3, LUA_TFUNCTION);

    if (!lua_getmetatable(L, 1)) {
        luaL_argerror(L, 1, "invalid metatable");
    }

    const char* mm_name = lua_tolstring(L, 2, nullptr);
    if (!luaL_getmetafield(L, 1, mm_name)) {
        luaL_argerror(L, 1, "invalid metamethod");
    }

    // Pop metatable + metafield pushed above
    lua_pop(L, 2);

    // If hook closure (arg 3) is already a newcclosure, tag its metadata with the metamethod name.
    const LuauTValue* hook_slot = stack_slot_or_null(L, 3);
    if (hook_slot && hook_slot->tt == LUA_TFUNCTION &&
        read_field<uint8_t>(hook_slot->value.gc, closure_offsets::kIsC) != 0) {
        void* resolved = resolve_trampoline_target(read_field<void*>(hook_slot->value.gc, closure_offsets::kCFuncOrProto));
        if (resolved == reinterpret_cast<void*>(&newcclosure_handler)) {
            auto it = g_newcclosure_map.find(hook_slot->value.gc);
            if (it != g_newcclosure_map.end() && it->second &&
                it->second->wrapped_closure != nullptr && it->second->is_metamethod == 0) {
                it->second->is_metamethod   = 1;
                it->second->metamethod_name = lua_tolstring(L, 2, nullptr);
            }
        }
    }

    // If hook closure is an LClosure, wrap it via newcclosure(hook, rand10, true, mm_name).
    hook_slot = stack_slot_or_null(L, 3);
    if (!hook_slot || hook_slot->tt != LUA_TFUNCTION ||
        read_field<uint8_t>(hook_slot->value.gc, closure_offsets::kIsC) != 0) {
        lua_pushvalue(L, 3);
    } else {
        lua_pushcclosurek(L, &newcclosure_api, nullptr, 0, &newcclosure_continuation);
        lua_pushvalue(L, 3);
        const std::string rand_name = generate_random_identifier(10);
        lua_pushlstring(L, rand_name.data(), rand_name.size());
        lua_pushboolean(L, 1);
        const char* mm_str = lua_tolstring(L, 2, nullptr);
        if (mm_str) {
            lua_pushlstring(L, mm_str, std::strlen(mm_str));
        } else {
            lua_pushnil(L);
        }
        lua_call(L, 4, 1);
    }

    // Call hookfunction(metafield, wrapped_hook, true)
    lua_pushcclosurek(L, &hookfunction, nullptr, 0, nullptr);
    luaL_getmetafield(L, 1, lua_tolstring(L, 2, nullptr));
    lua_pushvalue(L, -3);
    lua_pushboolean(L, 1);
    lua_call(L, 3, 1);
    return 1;
}

// 0x18023a380
int setstackhidden(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TFUNCTION) {
        luaL_typeerrorL(L, 1, LUA_TFUNCTION);
    }

    bool hide = true;
    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (arg2 && arg2->tt > LUA_TNIL) {
        if (arg2->tt != LUA_TBOOLEAN) {
            luaL_typeerrorL(L, 2, LUA_TBOOLEAN);
        }
        hide = (arg2->value.b != 0);
    }

    void* target_cl = extract_gc_or_userdata_ptr(arg1);
    if (!hide) {
        for (auto it = g_stack_hidden_closures.begin(); it != g_stack_hidden_closures.end(); ++it) {
            if (*it == target_cl) {
                g_stack_hidden_closures.erase(it);
                break;
            }
        }
        return 0;
    }

    bool found = false;
    for (void* p : g_stack_hidden_closures) {
        if (p == target_cl) {
            found = true;
            break;
        }
    }
    if (!found) {
        g_stack_hidden_closures.push_back(target_cl);
    }

    // Lookup debug.info, debug.traceback, getfenv, error in _G and patch their CClosure::c.f
    lua_getfield(L, LUA_GLOBALSINDEX, "debug");
    lua_getfield(L, -1, "info");
    void* info_cl = top_closure_ptr(L);
    lua_pop(L, 1);

    lua_getfield(L, -1, "traceback");
    void* tb_cl = top_closure_ptr(L);
    lua_pop(L, 2); // pop traceback and debug

    lua_getfield(L, LUA_GLOBALSINDEX, "getfenv");
    void* getfenv_cl = top_closure_ptr(L);
    lua_pop(L, 1);

    lua_getfield(L, LUA_GLOBALSINDEX, "error");
    void* error_cl = top_closure_ptr(L);
    lua_pop(L, 1);

    if (g_tramp_debug_info == 0) {
        g_tramp_debug_info = allocate_code_cave_trampoline(reinterpret_cast<void*>(&stackhidden_debug_info_hook));
    }
    if (g_tramp_debug_traceback == 0) {
        g_tramp_debug_traceback = allocate_code_cave_trampoline(reinterpret_cast<void*>(&stackhidden_debug_traceback_hook));
    }
    if (g_tramp_getfenv == 0) {
        g_tramp_getfenv = allocate_code_cave_trampoline(reinterpret_cast<void*>(&stackhidden_getfenv_hook));
    }
    if (g_tramp_error == 0) {
        g_tramp_error = allocate_code_cave_trampoline(reinterpret_cast<void*>(&stackhidden_error_hook));
    }

    auto patch_cclosure = [](void* cl, lua_CFunction& saved_orig, uint64_t trampoline) {
        if (!cl || read_field<uint8_t>(cl, closure_offsets::kIsC) == 0) return;
        auto* current = read_field<lua_CFunction>(cl, closure_offsets::kCFuncOrProto);
        if (!saved_orig) saved_orig = current;
        if (reinterpret_cast<uint64_t>(current) != trampoline) {
            write_field<uint64_t>(cl, closure_offsets::kCFuncOrProto, trampoline);
        }
    };

    patch_cclosure(info_cl,    g_orig_debug_info,      g_tramp_debug_info);
    patch_cclosure(tb_cl,      g_orig_debug_traceback, g_tramp_debug_traceback);
    patch_cclosure(getfenv_cl, g_orig_getfenv,         g_tramp_getfenv);
    patch_cclosure(error_cl,   g_orig_error,           g_tramp_error);
    return 0;
}

} // namespace open_potassium::apis
