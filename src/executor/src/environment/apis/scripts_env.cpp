#include "../api_modules.hpp"
#include "../../executor_types.hpp"

#include <cryptopp/filters.h>
#include <cryptopp/hex.h>
#include <cryptopp/sha.h>

#include <cstring>
#include <string>
#include <unordered_set>
#include <vector>

namespace open_potassium::apis {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;

extern void push_roblox_instance(lua_State* L, void* instance_ptr);
extern void collect_gc_objects(lua_State* L, bool include_tables, std::vector<LuauTValue>& out);
extern void collect_all_lua_threads(std::vector<lua_State*>& out, lua_State* L);
extern void tag_proto_as_executor(void* proto); // 0x1802d0060

namespace {

static bool is_script_class(const char* cls_name) {
    if (!cls_name) return false;
    return std::strcmp(cls_name, "LocalScript") == 0 ||
           std::strcmp(cls_name, "ModuleScript") == 0 ||
           std::strcmp(cls_name, "Script") == 0;
}

static lua_State* find_thread_for_script(lua_State* L, void* script_instance) {
    std::vector<lua_State*> threads;
    collect_all_lua_threads(threads, L);
    for (lua_State* th : threads) {
        auto* extra = read_field<RobloxExtraSpace*>(th, lua_state_offsets::kUserdata);
        if (extra && extra->script_weak_ref == script_instance) {
            return th;
        }
    }
    return nullptr;
}

} // namespace

// 0x180296dd0: filtergc
int filtergc(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    if (!lua_istable(L, 2)) {
        luaL_typeerror(L, 2, "table");
        return 0;
    }

    const char* filter_type = lua_tolstring(L, 1, nullptr);
    const bool filter_one = lua_isboolean(L, 3) ? (lua_toboolean(L, 3) != 0) : false;

    const bool want_table = filter_type && std::strcmp(filter_type, "table") == 0;
    const bool want_func = filter_type && std::strcmp(filter_type, "function") == 0;
    if (!want_table && !want_func) {
        luaL_error(L, "invalid type");
        return 0;
    }

    bool ignore_executor = true;
    lua_getfield(L, 2, "IgnoreExecutor");
    if (lua_isboolean(L, -1)) {
        ignore_executor = lua_toboolean(L, -1) != 0;
    }
    lua_pop(L, 1);

    std::string target_name;
    lua_getfield(L, 2, "Name");
    if (lua_isstring(L, -1)) {
        target_name = lua_tolstring(L, -1, nullptr);
    }
    lua_pop(L, 1);

    std::vector<LuauTValue> gc_objs;
    collect_gc_objects(L, want_table, gc_objs);

    if (!filter_one) {
        lua_createtable(L, 0, 0);
    }

    int out_idx = 1;
    for (const auto& tv : gc_objs) {
        if (want_table && tv.tt != static_cast<int32_t>(LuauType::Table)) continue;
        if (want_func && tv.tt != static_cast<int32_t>(LuauType::Function)) continue;

        if (want_func && tv.value.gc) {
            const uint8_t is_c = read_field<uint8_t>(tv.value.gc, closure_offsets::kIsC);
            if (ignore_executor && !is_c) {
                void* proto = read_field<void*>(tv.value.gc, closure_offsets::kCFuncOrProto);
                if (proto && (read_field<uint8_t>(proto, proto_offsets::kExecutorFlags) & 0x80u) != 0) {
                    continue;
                }
            }
            if (!target_name.empty()) {
                const char* dbg = is_c ? read_field<const char*>(tv.value.gc, closure_offsets::kDebugName) : nullptr;
                if (!dbg || target_name != dbg) {
                    continue;
                }
            }
        }

        if (filter_one) {
            lua_pushlightuserdata(L, tv.value.gc);
            return 1;
        }
        lua_pushlightuserdata(L, tv.value.gc);
        lua_rawseti(L, -2, out_idx++);
    }

    if (filter_one) {
        lua_pushnil(L);
    }
    return 1;
}

// 0x180298950: getgc
int getgc(lua_State* L) {
    const bool include_tables = lua_isboolean(L, 1) ? (lua_toboolean(L, 1) != 0) : false;
    std::vector<LuauTValue> gc_objs;
    collect_gc_objects(L, include_tables, gc_objs);

    lua_createtable(L, static_cast<int>(gc_objs.size()), 0);
    int idx = 1;
    for (const auto& tv : gc_objs) {
        lua_pushlightuserdata(L, tv.value.gc);
        lua_rawseti(L, -2, idx++);
    }
    return 1;
}

// 0x180298b90: getscriptfromthread
int getscriptfromthread(lua_State* L) {
    if (!lua_isthread(L, 1)) {
        luaL_typeerror(L, 1, "thread");
        return 0;
    }
    lua_State* th = lua_tothread(L, 1);
    auto* extra = th ? read_field<RobloxExtraSpace*>(th, lua_state_offsets::kUserdata) : nullptr;
    if (!extra || !extra->script_weak_ref) {
        lua_pushnil(L);
        return 1;
    }
    push_roblox_instance(L, extra->script_weak_ref);
    return 1;
}

// 0x180298cf0: getgenv
int getgenv(lua_State* L) {
    lua_pushvalue(L, LUA_GLOBALSINDEX);
    return 1;
}

// 0x180298fd0: getloadedmodules
int getloadedmodules(lua_State* L) {
    auto* extra = read_field<RobloxExtraSpace*>(L, lua_state_offsets::kUserdata);
    const int32_t saved_id = extra ? extra->identity : 8;
    set_thread_identity_and_caps(L, 8);

    std::vector<lua_State*> threads;
    collect_all_lua_threads(threads, L);

    lua_createtable(L, 0, 0);
    std::unordered_set<void*> seen;
    int idx = 1;
    for (lua_State* th : threads) {
        auto* tex = read_field<RobloxExtraSpace*>(th, lua_state_offsets::kUserdata);
        if (tex && tex->script_weak_ref && seen.insert(tex->script_weak_ref).second) {
            push_roblox_instance(L, tex->script_weak_ref);
            lua_rawseti(L, -2, idx++);
        }
    }

    set_thread_identity_and_caps(L, saved_id);
    return 1;
}

// 0x180299380: getrenv
int getrenv(lua_State* L) {
    lua_createtable(L, 0, 4);
    lua_getfield(L, LUA_GLOBALSINDEX, "_G");
    lua_setfield(L, -2, "_G");
    lua_getfield(L, LUA_GLOBALSINDEX, "shared");
    lua_setfield(L, -2, "shared");
    return 1;
}

// 0x1802996e0: getrunningscripts
int getrunningscripts(lua_State* L) {
    std::vector<lua_State*> threads;
    collect_all_lua_threads(threads, L);

    lua_createtable(L, 0, 0);
    std::unordered_set<void*> seen;
    int idx = 1;
    for (lua_State* th : threads) {
        auto* extra = read_field<RobloxExtraSpace*>(th, lua_state_offsets::kUserdata);
        if (extra && extra->script_weak_ref && seen.insert(extra->script_weak_ref).second) {
            push_roblox_instance(L, extra->script_weak_ref);
            lua_rawseti(L, -2, idx++);
        }
    }
    return 1;
}

// 0x180299a90: gettenv
int gettenv(lua_State* L) {
    lua_State* target = L;
    if (lua_gettop(L) >= 1 && !lua_isnil(L, 1)) {
        if (!lua_isthread(L, 1)) {
            luaL_typeerror(L, 1, "thread");
            return 0;
        }
        target = lua_tothread(L, 1);
    }

    void* my_global = read_field<void*>(L, lua_state_offsets::kGlobalState);
    void* their_global = read_field<void*>(target, lua_state_offsets::kGlobalState);
    if (my_global != their_global) {
        luaL_error(L, "thread belongs to another vm");
        return 0;
    }

    lua_pushvalue(target, LUA_GLOBALSINDEX);
    if (target != L) {
        lua_xmove(target, L, 1);
    }
    return 1;
}

// 0x180299c30: getscripts
int getscripts(lua_State* L) {
    return getrunningscripts(L);
}

// 0x180299f30: getsenv
int getsenv(lua_State* L) {
    void** ud = static_cast<void**>(lua_touserdata(L, 1));
    if (!ud || !*ud) {
        luaL_typeerror(L, 1, "BaseScript");
        return 0;
    }

    lua_State* script_th = find_thread_for_script(L, *ud);
    if (!script_th) {
        luaL_error(L, "inactive script");
        return 0;
    }

    if (read_field<void*>(script_th, lua_state_offsets::kGlobalState) !=
        read_field<void*>(L, lua_state_offsets::kGlobalState)) {
        luaL_error(L, "script belongs to another vm");
        return 0;
    }

    lua_pushvalue(script_th, LUA_GLOBALSINDEX);
    lua_xmove(script_th, L, 1);
    return 1;
}

// 0x18029a470: getscriptthread
int getscriptthread(lua_State* L) {
    void** ud = static_cast<void**>(lua_touserdata(L, 1));
    if (!ud || !*ud) {
        luaL_typeerror(L, 1, "BaseScript");
        return 0;
    }
    lua_State* script_th = find_thread_for_script(L, *ud);
    if (!script_th) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushthread(script_th);
    lua_xmove(script_th, L, 1);
    return 1;
}

// 0x18029a520: getscriptbytecode / dumpstring
int getscriptbytecode(lua_State* L) {
    void** ud = static_cast<void**>(lua_touserdata(L, 1));
    if (!ud || !*ud) {
        luaL_typeerror(L, 1, "BaseScript");
        return 0;
    }

    std::string bytecode;
    if (!get_script_bytecode_raw(*ud, bytecode) || bytecode.empty()) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushlstring(L, bytecode.data(), bytecode.size());
    return 1;
}

// 0x18029a5d0: getscriptclosure / getscriptfunction
int getscriptclosure(lua_State* L) {
    void** ud = static_cast<void**>(lua_touserdata(L, 1));
    if (!ud || !*ud) {
        luaL_typeerror(L, 1, "BaseScript");
        return 0;
    }

    std::string bytecode;
    if (!get_script_bytecode_raw(*ud, bytecode) || bytecode.empty()) {
        lua_pushnil(L);
        return 1;
    }

    if (luau_load(L, "@script", bytecode.data(), bytecode.size(), 0) != LUA_OK) {
        lua_pop(L, 1);
        lua_pushnil(L);
        return 1;
    }

    // Bind `script` into isolated environment table backed by __index -> globals
    lua_createtable(L, 0, 1);
    lua_pushvalue(L, 1);
    lua_setfield(L, -2, "script");

    lua_createtable(L, 0, 2);
    lua_pushvalue(L, LUA_GLOBALSINDEX);
    lua_setfield(L, -2, "__index");
    lua_pushstring(L, "The metatable is locked");
    lua_setfield(L, -2, "__metatable");
    lua_setmetatable(L, -2);
    lua_setfenv(L, -2);

    return 1;
}

// 0x18029ad70: getscripthash
int getscripthash(lua_State* L) {
    void** ud = static_cast<void**>(lua_touserdata(L, 1));
    if (!ud || !*ud) {
        luaL_typeerror(L, 1, "BaseScript");
        return 0;
    }

    std::string bytecode;
    if (!get_script_bytecode_raw(*ud, bytecode) || bytecode.empty()) {
        lua_pushnil(L);
        return 1;
    }

    std::string hex_digest;
    CryptoPP::SHA384 sha384;
    CryptoPP::StringSource(
        reinterpret_cast<const CryptoPP::byte*>(bytecode.data()),
        bytecode.size(),
        true,
        new CryptoPP::HashFilter(
            sha384,
            new CryptoPP::HexEncoder(new CryptoPP::StringSink(hex_digest), false)
        )
    );
    lua_pushlstring(L, hex_digest.data(), hex_digest.size());
    return 1;
}

// 0x18029b140: getthreadidentity / getidentity / getthreadcontext / get_thread_identity / getthreadcaps
int getthreadidentity(lua_State* L) {
    auto* extra = read_field<RobloxExtraSpace*>(L, lua_state_offsets::kUserdata);
    const int32_t id = extra ? extra->identity : 0;
    lua_pushinteger(L, id);
    return 1;
}

// 0x18029b1a0: setthreadidentity / setidentity / setthreadcontext / set_thread_identity / setthreadcaps
int setthreadidentity(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_typeerror(L, 1, "number");
        return 0;
    }
    const int32_t id = lua_tointegerx(L, 1, nullptr);
    set_thread_identity_and_caps(L, id);
    return 0;
}

} // namespace open_potassium::apis
