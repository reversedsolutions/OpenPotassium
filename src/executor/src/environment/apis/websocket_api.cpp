#include "../api_modules.hpp"
#include "../../executor_types.hpp"

#include <ixwebsocket/IXNetSystem.h>
#include <ixwebsocket/IXWebSocket.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>

namespace open_potassium::apis {

using namespace open_potassium::luau;

namespace {

struct LuaWebSocketClient {
    std::atomic<int32_t> state{0};
    std::atomic<bool>    closed{false};
    std::atomic<bool>    opened{false};
    int32_t              generation = 0;
    void*                on_message_signal = nullptr; // PsmSignal* (0x18029b3c0)
    void*                on_close_signal = nullptr;   // PsmSignal* (0x18029b3c0)
    lua_State*           owner_thread = nullptr;
    int32_t              signal_id = 0;
    ix::WebSocket        ws;
};

static INIT_ONCE g_WsNetInitOnce = INIT_ONCE_STATIC_INIT; // 0x1804f3b88
static std::unordered_map<int32_t, LuaWebSocketClient*> g_ActiveWebSockets; // 0x18029c700

static int ws_index_dispatch(lua_State* L) {
    auto** ud = static_cast<LuaWebSocketClient**>(lua_touserdata(L, 1));
    if (!ud || !*ud) {
        luaL_argerror(L, 1, "WebSocket expected");
        return 0;
    }
    LuaWebSocketClient* client = *ud;
    const char* key = lua_tolstring(L, 2, nullptr);
    if (!key) {
        lua_pushnil(L);
        return 1;
    }

    if (std::strcmp(key, "Send") == 0) {
        lua_pushcfunction(L, [](lua_State* s) -> int {
            auto** self_ud = static_cast<LuaWebSocketClient**>(lua_touserdata(s, 1));
            if (!self_ud || !*self_ud || !lua_isstring(s, 2)) {
                luaL_typeerror(s, 2, "string");
                return 0;
            }
            size_t len = 0;
            const char* msg = lua_tolstring(s, 2, &len);
            (*self_ud)->ws.sendText(std::string(msg, len));
            return 0;
        }, "WebSocket.Send");
        return 1;
    }

    if (std::strcmp(key, "Close") == 0) {
        lua_pushcfunction(L, [](lua_State* s) -> int {
            auto** self_ud = static_cast<LuaWebSocketClient**>(lua_touserdata(s, 1));
            if (self_ud && *self_ud) {
                (*self_ud)->closed.store(true);
                (*self_ud)->ws.stop();
            }
            return 0;
        }, "WebSocket.Close");
        return 1;
    }

    if (std::strcmp(key, "OnMessage") == 0) {
        lua_pushlightuserdata(L, client->on_message_signal);
        return 1;
    }

    if (std::strcmp(key, "OnClose") == 0) {
        lua_pushlightuserdata(L, client->on_close_signal);
        return 1;
    }

    lua_pushnil(L);
    return 1;
}

} // namespace

// 0x18029bee0: WebSocket.New / new / connect / Connect
int websocket_connect(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }

    size_t url_len = 0;
    const char* url_cstr = lua_tolstring(L, 1, &url_len);
    const std::string url(url_cstr ? url_cstr : "", url_len);

    BOOL pending = FALSE;
    if (InitOnceBeginInitialize(&g_WsNetInitOnce, 0, &pending, nullptr) && pending) {
        ix::initNetSystem();
        InitOnceComplete(&g_WsNetInitOnce, 0, nullptr);
    }

    auto* client = new LuaWebSocketClient();
    auto** ud = static_cast<LuaWebSocketClient**>(lua_newuserdata(L, sizeof(LuaWebSocketClient*)));
    *ud = client;

    const auto start_tp = std::chrono::steady_clock::now();
    client->ws.setUrl(url);
    client->ws.setOnMessageCallback([client](const ix::WebSocketMessagePtr& msg) {
        if (!msg) return;
        if (msg->type == ix::WebSocketMessageType::Open) {
            client->opened.store(true);
        } else if (msg->type == ix::WebSocketMessageType::Close) {
            client->closed.store(true);
        }
    });

    const ix::WebSocketInitResult init_res = client->ws.connect(6);
    if (!init_res.success) {
        const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_tp).count();
        const int secs = static_cast<int>(std::floor(elapsed));
        const std::string err = "WebSocket failed to connect after " + std::to_string(secs) + " seconds";
        luaL_error(L, "%s", err.c_str());
        return 0;
    }

    client->ws.start();
    client->owner_thread = L;
    client->signal_id = static_cast<int32_t>(g_ActiveWebSockets.size() + 1);
    g_ActiveWebSockets[client->signal_id] = client;

    lua_createtable(L, 0, 2);
    lua_pushstring(L, "WebSocket");
    lua_setfield(L, -2, "__type");
    lua_pushcfunction(L, &ws_index_dispatch, "__index");
    lua_setfield(L, -2, "__index");
    lua_setmetatable(L, -2);
    return 1;
}

} // namespace open_potassium::apis
