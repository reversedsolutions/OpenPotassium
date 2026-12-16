#include "../api_modules.hpp"
#include "../luau_internal.hpp"
#include "../../roblox/roblox_types.hpp"

#include <cstdint>
#include <cstring>

namespace open_potassium::apis {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;

namespace {

inline LuauTValue* stack_slot_or_null(lua_State* L, int arg_idx) noexcept {
    auto* base = read_field<LuauTValue*>(L, lua_state_offsets::kStackBase);
    auto* top  = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
    LuauTValue* slot = base + (arg_idx - 1);
    return (slot < top) ? slot : nullptr;
}

} // namespace

// 0x180251ea0
int getrawmetatable(lua_State* L) {
    luaL_checkany(L, 1);
    if (!lua_getmetatable(L, 1)) {
        lua_pushnil(L);
    }
    return 1;
}

// 0x180251ee0
int setmetatable_unrestricted(lua_State* L) {
    luaL_checkany(L, 1);
    luaL_checkany(L, 2);

    const LuauTValue* mt = stack_slot_or_null(L, 2);
    if (!mt || (mt->tt != LUA_TTABLE && mt->tt != LUA_TNIL)) {
        luaL_typeerror(L, 2, "nil or table");
    }

    lua_pushvalue(L, 1);
    lua_pushvalue(L, 2);
    lua_setmetatable(L, 1);
    return 1;
}

// 0x180280cd0
int setrawmetatable(lua_State* L) {
    luaL_checkany(L, 1);
    luaL_checkany(L, 2);

    const LuauTValue* mt = stack_slot_or_null(L, 2);
    if (!mt || (mt->tt != LUA_TTABLE && mt->tt != LUA_TNIL)) {
        luaL_typeerror(L, 2, "nil or table");
    }

    lua_pushvalue(L, 1);
    lua_pushvalue(L, 2);
    lua_setmetatable(L, 1);
    return 1;
}

// 0x180280df0
int getnamecallmethod(lua_State* L) {
    lua_State* target = resolve_hooked_origin_thread(L);
    auto* tstr = read_field<const char*>(target, 0x30);
    if (!tstr) {
        lua_pushnil(L);
    } else {
        const char* str_data = tstr + 0x18;
        lua_pushlstring(L, str_data, std::strlen(str_data));
    }
    return 1;
}

// 0x180280f70
int setnamecallmethod(lua_State* L) {
    lua_State* target = resolve_hooked_origin_thread(L);

    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TSTRING) {
        luaL_typeerrorL(L, 1, LUA_TSTRING);
    }

    if (read_field<void*>(target, 0x30) != nullptr) {
        const char* s = lua_tolstring(target, 1, nullptr);
        void* new_tstr = luaS_newlstr(target, s, std::strlen(s));
        write_field<void*>(target, 0x30, new_tstr);
    }
    return 0;
}

// 0x180281130
int isreadonly(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TTABLE) {
        luaL_typeerrorL(L, 1, LUA_TTABLE);
    }

    const uint8_t readonly_flag = read_field<uint8_t>(arg1->value.gc, 0x04);
    lua_pushboolean(L, readonly_flag != 0 ? 1 : 0);
    return 1;
}

// 0x180281190
int setreadonly(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TTABLE) {
        luaL_typeerrorL(L, 1, LUA_TTABLE);
    }

    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (!arg2 || arg2->tt != LUA_TBOOLEAN) {
        luaL_typeerrorL(L, 2, LUA_TBOOLEAN);
    }

    const int enabled = (arg2->tt != LUA_TNIL && !(arg2->tt == LUA_TBOOLEAN && arg2->value.b == 0)) ? 1 : 0;
    lua_settable_readonly_raw(L, arg1->value.gc, enabled);
    return 0;
}

// 0x180281230
int makewritable(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TTABLE) {
        luaL_typeerrorL(L, 1, LUA_TTABLE);
    }

    lua_settable_readonly_raw(L, arg1->value.gc, 0);
    return 0;
}

// 0x180281290
int makereadonly(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TTABLE) {
        luaL_typeerrorL(L, 1, LUA_TTABLE);
    }

    lua_settable_readonly_raw(L, arg1->value.gc, 1);
    return 0;
}

} // namespace open_potassium::apis
