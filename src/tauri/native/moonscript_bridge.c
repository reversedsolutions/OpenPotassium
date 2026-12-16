/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin VA      : @0x140bb9590..0x140bb972e, 0x140bb9200..0x140bb9514, 0x140bb9560, 0x140bb9750
 * Original Path  : src-tauri/native/moonscript_bridge.c
 * Confidence     : ALTA (0.95 - Native FFI bridge verified in x64 disassembly)
 * Pending Blocks : 0
 */

/*
 * Reconstructed 1:1 from Potassium.exe native C bridge:
 * - potassium_moon_new:     0x140bb9590..0x140bb972e
 * - potassium_moon_compile: 0x140bb9200..0x140bb9514
 * - potassium_moon_free:    0x140bb9560
 * - potassium_free_string:  0x140bb9750
 *
 * Links statically against Lua 5.1.5 + LPeg 1.1.0 (`luaopen_lpeg`).
 */

#include <stdlib.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

extern int luaopen_lpeg(lua_State *L);

typedef struct {
    const char *name_ptr;
    size_t name_len;
    const char *src_ptr;
    size_t src_len;
} MoonModule;

static char *dup_str(const char *s, size_t len) {
    char *buf = (char *)malloc(len + 1);
    if (!buf) return NULL;
    memcpy(buf, s, len);
    buf[len] = '\0';
    return buf;
}

static char *dup_cstr(const char *s) {
    return dup_str(s, strlen(s));
}

void potassium_free_string(char *ptr) {
    free(ptr);
}

void potassium_moon_free(void *handle) {
    if (handle) {
        lua_close((lua_State *)handle);
    }
}

void *potassium_moon_new(const MoonModule *modules, size_t count) {
    lua_State *L = luaL_newstate();
    if (!L) return NULL;

    luaL_openlibs(L);

    /* Register statically-linked LPeg in package.loaded["lpeg"] (0x140bb960c..0x140bb967c) */
    lua_pushcfunction(L, luaopen_lpeg);
    lua_pushstring(L, "lpeg");
    lua_call(L, 1, 1);

    lua_getglobal(L, "package");
    lua_getfield(L, -1, "loaded");
    lua_pushvalue(L, -3);
    lua_setfield(L, -2, "lpeg");
    lua_pop(L, 3);

    /* Preload all 23 embedded moonscript.* Lua modules into package.preload (0x140bb969c..0x140bb96fa) */
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "preload");
    for (size_t i = 0; i < count; i++) {
        char *mod_name = dup_str(modules[i].name_ptr, modules[i].name_len);
        if (!mod_name) continue;
        if (luaL_loadbuffer(L, modules[i].src_ptr, modules[i].src_len, mod_name) == 0) {
            lua_setfield(L, -2, mod_name);
        } else {
            lua_pop(L, 1);
        }
        free(mod_name);
    }
    lua_pop(L, 2);

    return (void *)L;
}

char *potassium_moon_compile(void *handle, const char *src, size_t len, int *out_ok) {
    lua_State *L = (lua_State *)handle;
    *out_ok = 0;
    if (!L) return dup_cstr("failed to load the moonscript compiler");

    /* Call require("moonscript.base") (0x140bb9235..0x140bb931a) */
    lua_getglobal(L, "require");
    lua_pushstring(L, "moonscript.base");
    if (lua_pcall(L, 1, 1, 0) != 0) {
        size_t elen = 0;
        const char *err = lua_tolstring(L, -1, &elen);
        char *res = err ? dup_str(err, elen) : dup_cstr("failed to load the moonscript compiler");
        lua_settop(L, 0);
        return res;
    }

    /* Call base.to_lua(src) -> returns (lua_code, line_table) or (nil, err_msg) (0x140bb9328..0x140bb9514) */
    lua_getfield(L, -1, "to_lua");
    lua_pushlstring(L, src, len);
    if (lua_pcall(L, 1, 2, 0) != 0) {
        size_t elen = 0;
        const char *err = lua_tolstring(L, -1, &elen);
        char *res = err ? dup_str(err, elen) : dup_cstr("the moonscript compiler crashed");
        lua_settop(L, 0);
        return res;
    }

    if (lua_isstring(L, -2)) {
        size_t rlen = 0;
        const char *code = lua_tolstring(L, -2, &rlen);
        *out_ok = 1;
        char *res = dup_str(code, rlen);
        lua_settop(L, 0);
        return res;
    } else {
        size_t elen = 0;
        const char *err = lua_tolstring(L, -1, &elen);
        char *res = err ? dup_str(err, elen) : dup_cstr("compile failed");
        lua_settop(L, 0);
        return res;
    }
}
