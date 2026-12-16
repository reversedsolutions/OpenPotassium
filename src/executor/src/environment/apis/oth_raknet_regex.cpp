#include "../api_modules.hpp"
#include "../../executor_types.hpp"

#include <cstring>
#include <deque>
#include <mutex>
#include <regex>
#include <string>
#include <unordered_map>
#include <vector>

namespace open_potassium {
bool is_ui_config_flag_enabled(const char* key); // core_helpers.cpp (@0x180288b70)
} // namespace open_potassium

namespace open_potassium::apis {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;

namespace {

struct OthHookEntry {
    lua_CFunction original_fn = nullptr;
    int hook_ref = LUA_NOREF;
    lua_State* hook_thread = nullptr;
};

static std::mutex g_OthMutex;
static std::unordered_map<void*, OthHookEntry> g_OthHooks;
static thread_local lua_State* tls_OthOriginalThread = nullptr;
static thread_local void* tls_OthRootCallback = nullptr;

struct PsmSignalObject {
    std::vector<int> callback_refs;
    std::vector<int> once_refs;
};

struct RegexObject {
    std::regex compiled;
    std::string pattern;
};

static std::mutex g_RakNetMutex;
static std::vector<int> g_RakNetSendHooks;
static std::vector<int> g_RakNetReceiveHooks;

// Outbound packet queued by raknet.send (@0x180292160). The original builds a
// 0x20-byte record {priority, length, reliability, channel, flag, data ptr}
// and appends it to the global deque at _DAT_1804fefb8..1804fefd0; the payload
// is copied here because the original's borrowed Lua-string pointer would
// dangle once the calling chunk returns.
struct RakNetSendPacket {
    int32_t priority = 0;
    uint32_t length = 0;
    int32_t reliability = 0;
    int32_t channel = 0;
    std::string data;
};
static std::deque<RakNetSendPacket> g_RakNetSendQueue;

static int psmsignal_index(lua_State* L) {
    auto* sig = static_cast<PsmSignalObject*>(lua_touserdata(L, 1));
    const char* key = lua_tolstring(L, 2, nullptr);
    if (!sig || !key) {
        lua_pushnil(L);
        return 1;
    }

    if (std::strcmp(key, "Connect") == 0) {
        lua_pushcfunction(L, [](lua_State* s) -> int {
            auto* self = static_cast<PsmSignalObject*>(lua_touserdata(s, 1));
            if (!self || !lua_isfunction(s, 2)) {
                luaL_typeerror(s, 2, "function");
                return 0;
            }
            lua_pushvalue(s, 2);
            const int ref_id = lua_ref(s, -1);
            lua_pop(s, 1);
            self->callback_refs.push_back(ref_id);

            lua_createtable(s, 0, 1);
            lua_pushcfunction(s, [](lua_State*) -> int { return 0; }, "PsmConnection.Disconnect");
            lua_setfield(s, -2, "Disconnect");
            return 1;
        }, "PsmSignal.Connect");
        return 1;
    }

    if (std::strcmp(key, "Once") == 0) {
        lua_pushcfunction(L, [](lua_State* s) -> int {
            auto* self = static_cast<PsmSignalObject*>(lua_touserdata(s, 1));
            if (!self || !lua_isfunction(s, 2)) {
                luaL_typeerror(s, 2, "function");
                return 0;
            }
            lua_pushvalue(s, 2);
            const int ref_id = lua_ref(s, -1);
            lua_pop(s, 1);
            self->once_refs.push_back(ref_id);

            lua_createtable(s, 0, 1);
            lua_pushcfunction(s, [](lua_State*) -> int { return 0; }, "PsmConnection.Disconnect");
            lua_setfield(s, -2, "Disconnect");
            return 1;
        }, "PsmSignal.Once");
        return 1;
    }

    if (std::strcmp(key, "Fire") == 0) {
        lua_pushcfunction(L, [](lua_State* s) -> int {
            auto* self = static_cast<PsmSignalObject*>(lua_touserdata(s, 1));
            if (!self) return 0;
            const int argc = lua_gettop(s) - 1;
            auto invoke_list = [&](const std::vector<int>& refs) {
                for (int ref_id : refs) {
                    lua_rawgeti(s, LUA_REGISTRYINDEX, ref_id);
                    if (lua_isfunction(s, -1)) {
                        for (int i = 2; i <= argc + 1; ++i) {
                            lua_pushvalue(s, i);
                        }
                        lua_pcall(s, argc, 0, 0);
                    } else {
                        lua_pop(s, 1);
                    }
                }
            };
            invoke_list(self->callback_refs);
            const auto once_copy = std::move(self->once_refs);
            self->once_refs.clear();
            invoke_list(once_copy);
            for (int r : once_copy) {
                lua_unref(s, r);
            }
            return 0;
        }, "PsmSignal.Fire");
        return 1;
    }

    lua_pushnil(L);
    return 1;
}

static int regex_index(lua_State* L) {
    auto* re_obj = static_cast<RegexObject*>(lua_touserdata(L, 1));
    const char* key = lua_tolstring(L, 2, nullptr);
    if (!re_obj || !key) {
        lua_pushnil(L);
        return 1;
    }

    if (std::strcmp(key, "Match") == 0) {
        lua_pushcfunction(L, [](lua_State* s) -> int {
            auto* self = static_cast<RegexObject*>(lua_touserdata(s, 1));
            if (!self || !lua_isstring(s, 2)) {
                luaL_typeerror(s, 2, "string");
                return 0;
            }
            const std::string text = lua_tolstring(s, 2, nullptr);
            std::smatch m;
            if (!std::regex_search(text, m, self->compiled)) {
                lua_pushnil(s);
                return 1;
            }
            lua_createtable(s, static_cast<int>(m.size()), 0);
            for (size_t i = 0; i < m.size(); ++i) {
                const std::string sub = m[i].str();
                lua_pushlstring(s, sub.data(), sub.size());
                lua_rawseti(s, -2, static_cast<int>(i + 1));
            }
            return 1;
        }, "Regex.Match");
        return 1;
    }

    if (std::strcmp(key, "MatchMany") == 0) {
        lua_pushcfunction(L, [](lua_State* s) -> int {
            auto* self = static_cast<RegexObject*>(lua_touserdata(s, 1));
            if (!self || !lua_isstring(s, 2)) {
                luaL_typeerror(s, 2, "string");
                return 0;
            }
            const std::string text = lua_tolstring(s, 2, nullptr);
            lua_createtable(s, 0, 0);
            int idx = 1;
            for (auto it = std::sregex_iterator(text.begin(), text.end(), self->compiled);
                 it != std::sregex_iterator(); ++it) {
                const std::string sub = it->str();
                lua_pushlstring(s, sub.data(), sub.size());
                lua_rawseti(s, -2, idx++);
            }
            return 1;
        }, "Regex.MatchMany");
        return 1;
    }

    if (std::strcmp(key, "Replace") == 0) {
        lua_pushcfunction(L, [](lua_State* s) -> int {
            auto* self = static_cast<RegexObject*>(lua_touserdata(s, 1));
            if (!self || !lua_isstring(s, 2) || !lua_isstring(s, 3)) {
                luaL_typeerror(s, 2, "string");
                return 0;
            }
            const std::string text = lua_tolstring(s, 2, nullptr);
            const std::string repl = lua_tolstring(s, 3, nullptr);
            const std::string out = std::regex_replace(text, self->compiled, repl);
            lua_pushlstring(s, out.data(), out.size());
            return 1;
        }, "Regex.Replace");
        return 1;
    }

    lua_pushnil(L);
    return 1;
}

} // namespace

// 0x18028b300: oth.is_hook_thread
int oth_is_hook_thread(lua_State* L) {
    lua_pushboolean(L, tls_OthOriginalThread != nullptr ? 1 : 0);
    return 1;
}

// 0x18028b350: oth.get_original_thread
int oth_get_original_thread(lua_State* L) {
    if (!tls_OthOriginalThread) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushthread(tls_OthOriginalThread);
    lua_xmove(tls_OthOriginalThread, L, 1);
    return 1;
}

// 0x18028b480: oth.get_root_callback
int oth_get_root_callback(lua_State* L) {
    if (!tls_OthRootCallback) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushlightuserdata(L, tls_OthRootCallback);
    return 1;
}

// 0x18028b5b0: oth.hook
int oth_hook(lua_State* L) {
    if (!lua_isfunction(L, 1)) {
        luaL_typeerror(L, 1, "function");
        return 0;
    }
    if (!lua_isfunction(L, 2)) {
        luaL_typeerror(L, 2, "function");
        return 0;
    }

    auto* base = read_field<LuauTValue*>(L, lua_state_offsets::kStackBase);
    void* target_closure = base[0].value.gc;
    void* hook_closure = base[1].value.gc;
    if (!target_closure || read_field<uint8_t>(target_closure, closure_offsets::kIsC) == 0) {
        luaL_error(L, "c closure expected");
        return 0;
    }
    if (!hook_closure || read_field<uint8_t>(hook_closure, closure_offsets::kIsC) != 0) {
        luaL_error(L, "lua closure expected");
        return 0;
    }

    std::lock_guard<std::mutex> lock(g_OthMutex);
    OthHookEntry entry;
    entry.original_fn = read_field<lua_CFunction>(target_closure, closure_offsets::kCFuncOrProto);
    lua_pushvalue(L, 2);
    entry.hook_ref = lua_ref(L, -1);
    lua_pop(L, 1);
    entry.hook_thread = create_executor_lua_thread(L);
    g_OthHooks[target_closure] = entry;

    lua_pushcfunction(L, entry.original_fn, "oth_original");
    return 1;
}

// 0x18028ba70: oth.unhook
int oth_unhook(lua_State* L) {
    if (!lua_isfunction(L, 1)) {
        luaL_typeerror(L, 1, "function");
        return 0;
    }
    auto* base = read_field<LuauTValue*>(L, lua_state_offsets::kStackBase);
    void* target_closure = base[0].value.gc;
    if (!target_closure || read_field<uint8_t>(target_closure, closure_offsets::kIsC) == 0) {
        luaL_error(L, "c closure expected");
        return 0;
    }

    std::lock_guard<std::mutex> lock(g_OthMutex);
    auto it = g_OthHooks.find(target_closure);
    if (it != g_OthHooks.end()) {
        write_field<lua_CFunction>(target_closure, closure_offsets::kCFuncOrProto, it->second.original_fn);
        if (it->second.hook_ref != LUA_NOREF) {
            lua_unref(L, it->second.hook_ref);
        }
        g_OthHooks.erase(it);
    }
    return 0;
}

// 0x18028dc50: PsmSignal.new
int psmsignal_new(lua_State* L) {
    void* mem = lua_newuserdata(L, sizeof(PsmSignalObject));
    new (mem) PsmSignalObject();

    lua_createtable(L, 0, 2);
    lua_pushstring(L, "PsmSignal");
    lua_setfield(L, -2, "__type");
    lua_pushcfunction(L, &psmsignal_index, "__index");
    lua_setfield(L, -2, "__index");
    lua_setmetatable(L, -2);
    return 1;
}

// 0x1802912c0: raknet.add_send_hook
int raknet_add_send_hook(lua_State* L) {
    if (!lua_isfunction(L, 1)) {
        luaL_typeerror(L, 1, "function");
        return 0;
    }
    lua_pushvalue(L, 1);
    const int ref_id = lua_ref(L, -1);
    lua_pop(L, 1);
    std::lock_guard<std::mutex> lock(g_RakNetMutex);
    g_RakNetSendHooks.push_back(ref_id);
    return 0;
}

// 0x1802915a0: raknet.remove_send_hook
int raknet_remove_send_hook(lua_State* L) {
    if (!lua_isfunction(L, 1)) {
        luaL_typeerror(L, 1, "function");
        return 0;
    }
    std::lock_guard<std::mutex> lock(g_RakNetMutex);
    if (!g_RakNetSendHooks.empty()) {
        lua_unref(L, g_RakNetSendHooks.back());
        g_RakNetSendHooks.pop_back();
    }
    return 0;
}

// 0x180291920: raknet.add_receive_hook
int raknet_add_receive_hook(lua_State* L) {
    if (!lua_isfunction(L, 1)) {
        luaL_typeerror(L, 1, "function");
        return 0;
    }
    lua_pushvalue(L, 1);
    const int ref_id = lua_ref(L, -1);
    lua_pop(L, 1);
    std::lock_guard<std::mutex> lock(g_RakNetMutex);
    g_RakNetReceiveHooks.push_back(ref_id);
    return 0;
}

// 0x180291de0: raknet.remove_receive_hook
int raknet_remove_receive_hook(lua_State* L) {
    if (!lua_isfunction(L, 1)) {
        luaL_typeerror(L, 1, "function");
        return 0;
    }
    std::lock_guard<std::mutex> lock(g_RakNetMutex);
    if (!g_RakNetReceiveHooks.empty()) {
        lua_unref(L, g_RakNetReceiveHooks.back());
        g_RakNetReceiveHooks.pop_back();
    }
    return 0;
}

// 0x180292160: raknet.send(packet, priority, reliability, channel)
// Drops the packet unless the UI "RakNet" config flag is on, then enqueues a
// 0x20-byte packet record on the global send deque and probes
// NetworkClient.ClientReplicator (FUN_1802906e0) as the original does.
int raknet_send(lua_State* L) {
    if (!is_ui_config_flag_enabled("RakNet")) {
        return 0;
    }

    luaL_checkany(L, 1);
    size_t len = 0;
    const char* packet_data = lua_tolstring(L, 1, &len);
    if (!packet_data) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }

    // Optional integer fields default to 0 when absent or non-numeric,
    // matching the original's per-argument tag checks.
    auto optional_int = [L](int idx) -> int32_t {
        return (lua_gettop(L) >= idx && lua_isnumber(L, idx))
            ? static_cast<int32_t>(lua_tointegerx(L, idx, nullptr))
            : 0;
    };

    RakNetSendPacket packet;
    packet.priority = optional_int(2);
    packet.length = static_cast<uint32_t>(len);
    packet.reliability = optional_int(3);
    packet.channel = optional_int(4);
    packet.data.assign(packet_data, len);

    {
        std::lock_guard<std::mutex> lock(g_RakNetMutex);
        g_RakNetSendQueue.push_back(std::move(packet));
    }

    // Availability probe: game:GetService("NetworkClient").ClientReplicator.
    // The original resolves it after enqueueing and discards the result.
    const int base = lua_gettop(L);
    lua_getfield(L, LUA_GLOBALSINDEX, "game");
    lua_getfield(L, -1, "GetService");
    lua_pushvalue(L, -2); // game self
    lua_pushstring(L, "NetworkClient");
    if (lua_pcall(L, 2, 1, 0) == 0) {
        lua_getfield(L, -1, "ClientReplicator");
        lua_pop(L, 1);
    }
    lua_settop(L, base);
    return 0;
}

// 0x1802931c0: Regex.new
int regex_new(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    size_t len = 0;
    const char* pat = lua_tolstring(L, 1, &len);
    std::string pattern(pat ? pat : "", len);

    void* mem = lua_newuserdata(L, sizeof(RegexObject));
    try {
        new (mem) RegexObject{std::regex(pattern), pattern};
    } catch (const std::regex_error& e) {
        luaL_error(L, "invalid regex: %s", e.what());
        return 0;
    }

    lua_createtable(L, 0, 2);
    lua_pushstring(L, "RegexObject");
    lua_setfield(L, -2, "__type");
    lua_pushcfunction(L, &regex_index, "__index");
    lua_setfield(L, -2, "__index");
    lua_setmetatable(L, -2);
    return 1;
}

// 0x180293450: Regex.Escape
int regex_escape(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    size_t len = 0;
    const char* src = lua_tolstring(L, 1, &len);
    static constexpr const char* kSpecialChars = "(.^$|()[]{}*+?-)";

    std::string escaped;
    escaped.reserve(len * 2);
    for (size_t i = 0; i < len; ++i) {
        const char c = src[i];
        if (std::strchr(kSpecialChars, c) != nullptr || c == '\\') {
            escaped.push_back('\\');
        }
        escaped.push_back(c);
    }
    lua_pushlstring(L, escaped.data(), escaped.size());
    return 1;
}

} // namespace open_potassium::apis
