#include "../executor_types.hpp"
#include "api_modules.hpp"
#include "luau_internal.hpp"

namespace open_potassium {

using namespace open_potassium::luau;

extern const luaL_Reg g_ActorsReg[];       // 0x1804f5700
extern const luaL_Reg g_CloneRefReg[];     // 0x1804f57d0
extern const luaL_Reg g_CacheReg[];        // 0x1804f5810
extern const luaL_Reg g_ClosuresReg[];     // 0x1804f5890
extern const luaL_Reg g_ConsoleReg[];      // 0x1804f59f0
extern const luaL_Reg g_CryptB64Reg[];     // 0x1804f5b50
extern const luaL_Reg g_CryptReg[];        // 0x1804f5b80
extern const luaL_Reg g_CryptBaseReg[];    // 0x1804f5c60
extern const luaL_Reg g_DebugReg[];        // 0x1804f5cd0
extern const luaL_Reg g_MetatableReg[];    // 0x1804f5e40
extern const luaL_Reg g_DecompilerReg[];   // 0x1804f5e70
extern const luaL_Reg g_DrawingReg[];      // 0x1804f5ea0
extern const luaL_Reg g_DrawingHelpers[];  // 0x1804f5ed0
extern const luaL_Reg g_DrawingImmReg[];   // 0x1804f5f40
extern const luaL_Reg g_FFlagsReg[];       // 0x1804f6010
extern const luaL_Reg g_FilesystemReg[];   // 0x1804f6090
extern const luaL_Reg g_InputReg[];        // 0x1804f6160
extern const luaL_Reg g_InstancesReg[];    // 0x1804f6300
extern const luaL_Reg g_RawMetatableReg[]; // 0x1804f6550
extern const luaL_Reg g_MiscReg[];         // 0x1804f6640
extern const luaL_Reg g_OthReg[];          // 0x1804f67c0
extern const luaL_Reg g_PsmSignalReg[];    // 0x1804f6820
extern const luaL_Reg g_RakNetReg[];       // 0x1804f6850
extern const luaL_Reg g_RegexReg[];        // 0x1804f68b0
extern const luaL_Reg g_ScriptsEnvReg[];   // 0x1804f68e0
extern const luaL_Reg g_WebSocketReg[];    // 0x1804f6ae0

static void register_globals(lua_State* L, const luaL_Reg* entries) {
    lua_pushvalue(L, LUA_GLOBALSINDEX);
    luaL_register(L, nullptr, entries);
    lua_pop(L, 1);
}

static void register_subtable(lua_State* L, const char* name, const luaL_Reg* entries) {
    lua_createtable(L, 0, 0);
    luaL_register(L, nullptr, entries);
    lua_setfield(L, LUA_GLOBALSINDEX, name);
}

// 0x18022dc60..0x18022ee19: Installs all 276 Luau executor APIs into `_G` and subtables
void register_all_luau_apis(lua_State* L) {
    if (!L) return;

    // Global function tables
    register_globals(L, g_ScriptsEnvReg);
    register_globals(L, g_RawMetatableReg);
    lua_pushcfunction(L, &apis::getrawmetatable, "getrawmetatable");
    lua_setfield(L, LUA_GLOBALSINDEX, "getrawmetatable");
    register_globals(L, g_MetatableReg);
    register_globals(L, g_FilesystemReg);
    register_globals(L, g_CloneRefReg);
    register_globals(L, g_InstancesReg);
    register_globals(L, g_DrawingHelpers);
    register_globals(L, g_InputReg);
    register_globals(L, g_ClosuresReg);
    register_globals(L, g_CryptBaseReg);
    register_globals(L, g_FFlagsReg);
    register_globals(L, g_ActorsReg);
    register_globals(L, g_DecompilerReg);
    register_globals(L, g_ConsoleReg);
    register_globals(L, g_MiscReg);

    // Library subtables
    register_subtable(L, "cache", g_CacheReg);
    register_subtable(L, "base64", g_CryptB64Reg);
    register_subtable(L, "crypt", g_CryptReg);
    register_subtable(L, "Drawing", g_DrawingReg);
    // @0x180261c10 tail: Drawing.Fonts = {UI, System, Plex, Monospace}
    // font-atlas indices. UI is a literal 0 (XORPS XMM1,XMM1 @0x180262463).
    // The others load .rdata doubles shared with the Luau VM constant pool:
    // _DAT_1804938d0 = 1.0 (math.sign return for x>0 and the lerp guard
    // t==1.0, FUN_180162c90 cases 0x2f/0x59; upstream math_sign),
    // _DAT_1804938e0 = 2.0 (math.log base==2.0 -> log2 branch, case 0x11;
    // upstream math_log), and _DAT_1804938e8 = 3.0 (Monospace; the slot is
    // read only here, never elsewhere in the corpus, and 3.0 is the next
    // sequential atlas index after UI=0/System=1.0/Plex=2.0, matching the
    // registration order and the append order of the global font vector
    // @0x1802626f0 — its bit pattern 0x4008000000000000 has no other hit).
    lua_getfield(L, LUA_GLOBALSINDEX, "Drawing");
    lua_createtable(L, 0, 4);
    lua_pushinteger(L, 0);
    lua_setfield(L, -2, "UI");
    lua_pushinteger(L, 1);
    lua_setfield(L, -2, "System");
    lua_pushinteger(L, 2);
    lua_setfield(L, -2, "Plex");
    lua_pushinteger(L, 3);
    lua_setfield(L, -2, "Monospace");
    lua_setfield(L, -2, "Fonts");
    lua_pop(L, 1);
    register_subtable(L, "DrawingImmediate", g_DrawingImmReg);
    register_subtable(L, "oth", g_OthReg);
    register_subtable(L, "PsmSignal", g_PsmSignalReg);
    register_subtable(L, "Signal", g_PsmSignalReg);
    register_subtable(L, "raknet", g_RakNetReg);
    register_subtable(L, "Regex", g_RegexReg);
    register_subtable(L, "WebSocket", g_WebSocketReg);
    register_subtable(L, "websocket", g_WebSocketReg);

    // Extend existing `debug` table
    lua_getfield(L, LUA_GLOBALSINDEX, "debug");
    if (lua_istable(L, -1)) {
        lua_setreadonly(L, -1, 0);
        luaL_register(L, nullptr, g_DebugReg);
        lua_setreadonly(L, -1, 1);
    }
    lua_pop(L, 1);
}

} // namespace open_potassium
