#include "../api_modules.hpp"
#include "../../roblox/offsets.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace open_potassium::apis {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;

// Internal fast-flag lookup helper (0x180265bc0)
struct FastFlagEntry {
    void** vtable;
    int32_t get_type() const {
        using Fn = int32_t(__fastcall*)(const FastFlagEntry*);
        return reinterpret_cast<Fn>(vtable[0xC0 / 8])(this);
    }
    void to_string(std::string* out) const {
        using Fn = void(__fastcall*)(const FastFlagEntry*, std::string*);
        reinterpret_cast<Fn>(vtable[0x60 / 8])(this, out);
    }
};

extern FastFlagEntry* lookup_fast_flag(const std::string& name); // 0x180265bc0
extern bool set_fast_flag_raw(void* bank, const std::string* name, const std::string* val, int flags); // 0x1804feb00
extern void collect_all_lua_threads(std::vector<lua_State*>& out, lua_State* L); // 0x1802d0490

static std::unordered_map<std::string, FastFlagEntry*> g_CachedFastFlags; // 0x1804e5d70

// 0x180265cf0: setfflag / setfastflag
int setfflag(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    luaL_checkany(L, 2);

    const char* name_cstr = lua_tolstring(L, 1, nullptr);
    std::string value_str;
    if (lua_isboolean(L, 2)) {
        value_str = lua_toboolean(L, 2) ? "true" : "false";
    } else {
        size_t len = 0;
        const char* val_cstr = lua_tolstring(L, 2, &len);
        if (!val_cstr) {
            luaL_argerror(L, 2, "invalid value");
            return 0;
        }
        value_str.assign(val_cstr, len);
    }

    const std::string name_str(name_cstr ? name_cstr : "");
    void* bank_slot = host_fflag_bank_slot();
    void* fflag_bank = bank_slot ? *static_cast<void**>(bank_slot) : nullptr;
    if (!set_fast_flag_raw(fflag_bank, &name_str, &value_str, 0x7F)) {
        luaL_argerror(L, 1, "fflag not found");
        return 0;
    }

    if (g_CachedFastFlags.find(name_str) == g_CachedFastFlags.end()) {
        if (FastFlagEntry* entry = lookup_fast_flag(name_str)) {
            g_CachedFastFlags.emplace(name_str, entry);
        }
    }
    return 0;
}

// 0x1802661f0: getfflag / getfastflag
int getfflag(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    const char* name_cstr = lua_tolstring(L, 1, nullptr);
    const std::string name_str(name_cstr ? name_cstr : "");
    FastFlagEntry* entry = lookup_fast_flag(name_str);
    if (!entry) {
        lua_pushnil(L);
        return 1;
    }

    if (entry->get_type() == 2) {
        const auto* str_val = reinterpret_cast<const std::string*>(reinterpret_cast<const uint8_t*>(entry) + 0xC0);
        lua_pushlstring(L, str_val->data(), str_val->size());
    } else {
        std::string out;
        entry->to_string(&out);
        lua_pushlstring(L, out.data(), out.size());
    }
    return 1;
}

// 0x180266360: getfflagtype / getfastflagtype
int getfflagtype(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    const char* name_cstr = lua_tolstring(L, 1, nullptr);
    const std::string name_str(name_cstr ? name_cstr : "");
    FastFlagEntry* entry = lookup_fast_flag(name_str);

    const char* type_name = "invalid";
    if (entry) {
        switch (entry->get_type()) {
            case 1: type_name = "log"; break;
            case 2: type_name = "string"; break;
            case 3: type_name = "int"; break;
            case 4: type_name = "flag"; break;
            default: type_name = "invalid"; break;
        }
    }
    lua_pushstring(L, type_name);
    return 1;
}

// 0x180266690: getallthreads
int getallthreads(lua_State* L) {
    std::vector<lua_State*> threads;
    collect_all_lua_threads(threads, L);

    lua_createtable(L, static_cast<int>(threads.size()), 0);
    int idx = 1;
    for (lua_State* th : threads) {
        lua_pushthread(th);
        lua_xmove(th, L, 1);
        lua_rawseti(L, -2, idx++);
    }
    return 1;
}

} // namespace open_potassium::apis
