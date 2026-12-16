#include "../api_modules.hpp"
#include "../luau_internal.hpp"
#include "../../roblox/roblox_types.hpp"

#include <cstdint>

namespace open_potassium::apis {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;

namespace {

inline void* extract_instance_ud_payload(lua_State* L, int arg_idx) noexcept {
    auto* base = read_field<LuauTValue*>(L, lua_state_offsets::kStackBase);
    auto* top  = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
    LuauTValue* slot = base + (arg_idx - 1);
    if (slot >= top) return nullptr;

    if (slot->tt == LUA_TUSERDATA) {
        return static_cast<uint8_t*>(slot->value.gc) + 0x10;
    }
    if (slot->tt == LUA_TLIGHTUSERDATA) {
        return slot->value.p;
    }
    return nullptr;
}

} // namespace

// 0x1802333d0
int cache_invalidate(lua_State* L) {
    luaL_checkinstance(L, 1);

    void* payload = extract_instance_ud_payload(L, 1);
    void* raw_instance = *reinterpret_cast<void**>(payload);

    // Registry[PushInstanceBridgeKey][raw_instance] = nil
    lua_pushlightuserdata(L, get_instance_bridge_registry_key());
    lua_gettable(L, LUA_REGISTRYINDEX);
    lua_pushlightuserdata(L, raw_instance);
    lua_pushnil(L);
    lua_settable(L, -3);
    return 0;
}

// 0x1802334b0
int cache_iscached(lua_State* L) {
    luaL_checkinstance(L, 1);

    void* payload = extract_instance_ud_payload(L, 1);
    void* raw_instance = *reinterpret_cast<void**>(payload);

    lua_pushlightuserdata(L, get_instance_bridge_registry_key());
    lua_gettable(L, LUA_REGISTRYINDEX);
    lua_pushlightuserdata(L, raw_instance);
    lua_gettable(L, -2);

    const bool cached = (lua_type(L, -1) != LUA_TNIL);
    lua_pushboolean(L, cached ? 1 : 0);
    return 1;
}

// 0x1802335c0
int cache_replace(lua_State* L) {
    luaL_checkinstance(L, 1);
    luaL_checkinstance(L, 2);

    void* payload = extract_instance_ud_payload(L, 1);
    void* raw_instance = *reinterpret_cast<void**>(payload);

    lua_pushlightuserdata(L, get_instance_bridge_registry_key());
    lua_gettable(L, LUA_REGISTRYINDEX);
    lua_pushlightuserdata(L, raw_instance);
    lua_pushvalue(L, 2);
    lua_settable(L, -3);
    return 0;
}

// 0x1802336b0
int cloneref(lua_State* L) {
    luaL_checkinstance(L, 1);

    void* payload = extract_instance_ud_payload(L, 1);
    void* raw_instance = *reinterpret_cast<void**>(payload);

    // Fetch instance cache table from Registry[PushInstanceBridgeKey]
    lua_pushlightuserdata(L, get_instance_bridge_registry_key());
    lua_rawget(L, LUA_REGISTRYINDEX);

    // Save existing cached userdata on stack: [cache_tbl, original_ud]
    lua_pushlightuserdata(L, raw_instance);
    lua_rawget(L, -2);

    // Temporarily clear cache entry so push_roblox_instance allocates a fresh userdata wrapper.
    lua_pushlightuserdata(L, raw_instance);
    lua_pushnil(L);
    lua_rawset(L, -4);

    // Push newly allocated Roblox Instance userdata onto top of stack: [cache_tbl, original_ud, cloned_ud]
    push_roblox_instance(L, payload);

    // Restore original userdata back into cache table so existing references keep identity.
    lua_pushlightuserdata(L, raw_instance);
    lua_pushvalue(L, -3);
    lua_rawset(L, -5);

    return 1;
}

// 0x180233910
int compareinstances(lua_State* L) {
    luaL_checkinstance(L, 1);
    luaL_checkinstance(L, 2);

    void* lhs_payload = extract_instance_ud_payload(L, 1);
    void* rhs_payload = extract_instance_ud_payload(L, 2);

    const bool same = (lhs_payload && rhs_payload &&
                       *reinterpret_cast<void**>(lhs_payload) == *reinterpret_cast<void**>(rhs_payload));
    lua_pushboolean(L, same ? 1 : 0);
    return 1;
}

} // namespace open_potassium::apis
