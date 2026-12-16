#include "../api_modules.hpp"
#include "../platform_helpers.hpp"
#include "../../executor_types.hpp"
#include "../../roblox/offsets.hpp"

#include <windows.h>
#include <winhttp.h>

#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

namespace open_potassium::apis {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;

namespace {

static std::string g_ExecutorVersion = "2.7.1";      // 0x1804f4850
static std::mutex g_TeleportQueueMutex;
static std::deque<std::string> g_TeleportQueue;      // 0x1804feba8..0x1804febc0
static double g_CurrentFpsCap = 60.0;

struct HttpRequestSpec {
    std::string url;
    std::string method = "GET";
    std::string body;
    std::unordered_map<std::string, std::string> headers;
};

struct HttpResponseData {
    int status_code = 0;
    std::string status_message;
    std::string body;
    std::unordered_map<std::string, std::string> headers;
    bool success = false;
};

static bool perform_winhttp_request(const HttpRequestSpec& spec, HttpResponseData& out) {
    int wlen = MultiByteToWideChar(CP_UTF8, 0, spec.url.c_str(), -1, nullptr, 0);
    if (wlen <= 0) return false;
    std::wstring wurl(static_cast<size_t>(wlen), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, spec.url.c_str(), -1, wurl.data(), wlen);

    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host_buf[256]{};
    wchar_t path_buf[2048]{};
    uc.lpszHostName = host_buf;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path_buf;
    uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) {
        return false;
    }

    HINTERNET session = WinHttpOpen(L"Potassium/2.7.1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!session) return false;

    HINTERNET conn = WinHttpConnect(session, host_buf, uc.nPort, 0);
    if (!conn) {
        WinHttpCloseHandle(session);
        return false;
    }

    std::wstring wmethod(spec.method.begin(), spec.method.end());
    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET req = WinHttpOpenRequest(conn, wmethod.c_str(), path_buf, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!req) {
        WinHttpCloseHandle(conn);
        WinHttpCloseHandle(session);
        return false;
    }

    std::wstring hdrs;
    for (const auto& [k, v] : spec.headers) {
        hdrs += std::wstring(k.begin(), k.end()) + L": " + std::wstring(v.begin(), v.end()) + L"\r\n";
    }
    if (!hdrs.empty()) {
        WinHttpAddRequestHeaders(req, hdrs.c_str(), static_cast<DWORD>(hdrs.size()), WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }

    BOOL ok = WinHttpSendRequest(
        req,
        WINHTTP_NO_ADDITIONAL_HEADERS,
        0,
        spec.body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(spec.body.data()),
        static_cast<DWORD>(spec.body.size()),
        static_cast<DWORD>(spec.body.size()),
        0
    );

    if (ok && WinHttpReceiveResponse(req, nullptr)) {
        DWORD status = 0;
        DWORD sz = sizeof(status);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &sz, nullptr);
        out.status_code = static_cast<int>(status);
        out.success = (status >= 200 && status < 300);

        DWORD avail = 0;
        while (WinHttpQueryDataAvailable(req, &avail) && avail > 0) {
            std::string chunk(avail, '\0');
            DWORD read_bytes = 0;
            if (WinHttpReadData(req, chunk.data(), avail, &read_bytes) && read_bytes > 0) {
                out.body.append(chunk.data(), read_bytes);
            }
        }
    }

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return ok != FALSE;
}

} // namespace

// 0x180281ab0: identifyexecutor / getexecutorname
int identifyexecutor(lua_State* L) {
    lua_pushlstring(L, "Potassium", 9);
    if (g_ExecutorVersion.empty()) {
        lua_pushnil(L);
    } else {
        lua_pushlstring(L, g_ExecutorVersion.data(), g_ExecutorVersion.size());
    }
    return 2;
}

// 0x180281bb0: messagebox / messageboxasync
int messagebox(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    if (!lua_isstring(L, 2)) {
        luaL_typeerror(L, 2, "string");
        return 0;
    }
    if (!lua_isnumber(L, 3)) {
        luaL_typeerror(L, 3, "number");
        return 0;
    }

    const std::string text = lua_tolstring(L, 1, nullptr);
    const std::string caption = lua_tolstring(L, 2, nullptr);
    const UINT flags = static_cast<UINT>(lua_tointegerx(L, 3, nullptr));

    lua_pushthread(L);
    const int thread_ref = lua_ref(L, -1);
    lua_pop(L, 1);

    // @0x180281bb0: the lua_State/thread reference travel in the request
    // record; the worker at @0x180289670 shows the dialog, then the callback
    // slot resumes the yielded thread with the MessageBox result.
    platform::show_message_box_async(
        text, caption, flags, [L, thread_ref](int result) {
            lua_pushinteger(L, result);
            resume_yielded_thread(L, 1);
            lua_unref(L, thread_ref);
        });

    return lua_yield(L, 0);
}

// 0x180281d90: queue_on_teleport / queueonteleport
int queue_on_teleport(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    size_t len = 0;
    const char* src = lua_tolstring(L, 1, &len);
    std::lock_guard<std::mutex> lock(g_TeleportQueueMutex);
    g_TeleportQueue.emplace_back(src ? src : "", len);
    return 0;
}

// 0x180281ee0: clear_teleport_queue / clearteleportqueue / clearqueueonteleport
int clear_teleport_queue(lua_State* L) {
    (void)L;
    std::lock_guard<std::mutex> lock(g_TeleportQueueMutex);
    g_TeleportQueue.clear();
    return 0;
}

// 0x180281f50: setclipboard / toclipboard
int setclipboard(lua_State* L) {
    std::string text;
    const int t = lua_type(L, 1);
    if (t == LUA_TSTRING || t == LUA_TNUMBER) {
        size_t len = 0;
        const char* s = lua_tolstring(L, 1, &len);
        text.assign(s ? s : "", len);
    } else if (t == LUA_TBOOLEAN) {
        text = lua_toboolean(L, 1) ? "true" : "false";
    } else {
        luaL_error(L, "string/number/boolean expected");
        return 0;
    }

    const int wlen = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(static_cast<size_t>(wlen), L'\0');
    if (wlen > 0) {
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), wlen);
    }

    if (OpenClipboard(nullptr)) {
        EmptyClipboard();
        const size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
        HGLOBAL hmem = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (hmem) {
            void* dst = GlobalLock(hmem);
            if (dst) {
                std::memcpy(dst, wide.c_str(), bytes);
                GlobalUnlock(hmem);
                if (!SetClipboardData(CF_UNICODETEXT, hmem)) {
                    GlobalFree(hmem);
                }
            } else {
                GlobalFree(hmem);
            }
        }
        CloseClipboard();
    }
    return 0;
}

// 0x180282b10: setrbxclipboard
int setrbxclipboard(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    size_t len = 0;
    const char* data = lua_tolstring(L, 1, &len);
    const UINT rbx_fmt = RegisterClipboardFormatA("application/x-roblox-studio");
    if (rbx_fmt != 0 && OpenClipboard(nullptr)) {
        EmptyClipboard();
        HGLOBAL hmem = GlobalAlloc(GMEM_MOVEABLE, len);
        if (hmem) {
            void* dst = GlobalLock(hmem);
            if (dst) {
                std::memcpy(dst, data, len);
                GlobalUnlock(hmem);
                if (!SetClipboardData(rbx_fmt, hmem)) {
                    GlobalFree(hmem);
                }
            } else {
                GlobalFree(hmem);
            }
        }
        CloseClipboard();
    }
    return 0;
}

// 0x1802832d0: httpget / HttpGet
int httpget(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    size_t len = 0;
    const char* url = lua_tolstring(L, 1, &len);
    HttpRequestSpec spec;
    spec.url.assign(url ? url : "", len);
    if (spec.url.rfind("http://", 0) != 0 && spec.url.rfind("https://", 0) != 0) {
        luaL_error(L, "invalid protocol");
        return 0;
    }

    lua_pushthread(L);
    const int thread_ref = lua_ref(L, -1);
    lua_pop(L, 1);

    std::thread([L, thread_ref, spec]() {
        HttpResponseData resp;
        perform_winhttp_request(spec, resp);
        lua_pushlstring(L, resp.body.data(), resp.body.size());
        resume_yielded_thread(L, 1);
        lua_unref(L, thread_ref);
    }).detach();

    return lua_yield(L, 0);
}

// 0x180284250: request / http_request
int http_request(lua_State* L) {
    if (!lua_istable(L, 1)) {
        luaL_typeerror(L, 1, "table");
        return 0;
    }

    HttpRequestSpec spec;
    lua_getfield(L, 1, "Url");
    if (!lua_isstring(L, -1)) {
        lua_pop(L, 1);
        luaL_error(L, "Url must be a string");
        return 0;
    }
    spec.url = lua_tolstring(L, -1, nullptr);
    lua_pop(L, 1);

    lua_getfield(L, 1, "Method");
    if (lua_isstring(L, -1)) {
        spec.method = lua_tolstring(L, -1, nullptr);
    }
    lua_pop(L, 1);

    lua_getfield(L, 1, "Body");
    if (lua_isstring(L, -1)) {
        size_t blen = 0;
        const char* b = lua_tolstring(L, -1, &blen);
        spec.body.assign(b ? b : "", blen);
    }
    lua_pop(L, 1);

    // Default fingerprint / User-Agent headers recovered from 0x180284250
    const std::string hwid = read_machine_guid_hwid();
    spec.headers["User-Agent"] = "Potassium/" + g_ExecutorVersion;
    spec.headers["Potassium-User-Identifier"] = hwid;
    spec.headers["Potassium-Fingerprint"] = hwid;

    lua_getfield(L, 1, "Headers");
    if (lua_istable(L, -1)) {
        lua_pushnil(L);
        while (lua_next(L, -2) != 0) {
            if (!lua_isstring(L, -2) || !lua_isstring(L, -1)) {
                lua_pop(L, 3);
                luaL_error(L, "Headers key and value must be strings");
                return 0;
            }
            spec.headers[lua_tolstring(L, -2, nullptr)] = lua_tolstring(L, -1, nullptr);
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    lua_pushthread(L);
    const int thread_ref = lua_ref(L, -1);
    lua_pop(L, 1);

    std::thread([L, thread_ref, spec]() {
        HttpResponseData resp;
        perform_winhttp_request(spec, resp);

        lua_createtable(L, 0, 5);
        lua_pushboolean(L, resp.success ? 1 : 0);
        lua_setfield(L, -2, "Success");
        lua_pushinteger(L, resp.status_code);
        lua_setfield(L, -2, "StatusCode");
        lua_pushlstring(L, resp.status_message.data(), resp.status_message.size());
        lua_setfield(L, -2, "StatusMessage");
        lua_pushlstring(L, resp.body.data(), resp.body.size());
        lua_setfield(L, -2, "Body");
        lua_createtable(L, 0, static_cast<int>(resp.headers.size()));
        for (const auto& [k, v] : resp.headers) {
            lua_pushlstring(L, v.data(), v.size());
            lua_setfield(L, -2, k.c_str());
        }
        lua_setfield(L, -2, "Headers");

        resume_yielded_thread(L, 1);
        lua_unref(L, thread_ref);
    }).detach();

    return lua_yield(L, 0);
}

// 0x1802875d0: setfpscap
int setfpscap(lua_State* L) {
    const int cap = luaL_checkinteger(L, 1);
    g_CurrentFpsCap = (cap <= 0) ? 0.0 : static_cast<double>(cap);
    // Updates Roblox TaskScheduler target frame time (1.0 / cap) via RVA 0x2F59860
    return 0;
}

// 0x180287660: getfpscap
int getfpscap(lua_State* L) {
    lua_pushinteger(L, static_cast<int>(g_CurrentFpsCap));
    return 1;
}

// 0x1802876b0: getobjects
int getobjects(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    const char* asset_url = lua_tolstring(L, 1, nullptr);

    lua_getfield(L, LUA_GLOBALSINDEX, "game");
    lua_getfield(L, -1, "GetService");
    lua_pushvalue(L, -2);
    lua_pushstring(L, "InsertService");
    lua_call(L, 2, 1);

    lua_getfield(L, -1, "LoadLocalAsset");
    lua_pushvalue(L, -2);
    lua_pushstring(L, asset_url);
    lua_call(L, 2, 1);

    lua_createtable(L, 1, 0);
    lua_pushvalue(L, -2);
    lua_rawseti(L, -2, 1);
    return 1;
}

// 0x180287a20: require
int require_override(lua_State* L) {
    const char* tname = luaL_typename(L, 1);
    if (!tname || std::strcmp(tname, "Instance") != 0) {
        luaL_typeerror(L, 1, "ModuleScript");
        return 0;
    }

    auto* extra = read_field<RobloxExtraSpace*>(L, lua_state_offsets::kUserdata);
    const int32_t saved_id = extra ? extra->identity : 8;
    set_thread_identity_and_caps(L, 2);

    lua_getfield(L, LUA_GLOBALSINDEX, "require");
    if (!lua_isfunction(L, -1)) {
        set_thread_identity_and_caps(L, saved_id);
        luaL_error(L, "no require found");
        return 0;
    }
    lua_pushvalue(L, 1);
    const int status = lua_pcall(L, 1, 1, 0);
    set_thread_identity_and_caps(L, saved_id);
    if (status != LUA_OK) {
        const char* err = lua_tolstring(L, -1, nullptr);
        luaL_error(L, "%s", err ? err : "require failed");
        return 0;
    }
    return 1;
}

// 0x180287c40: gethwid / get_hwid / get_user_identifier
int gethwid(lua_State* L) {
    const std::string hwid = read_machine_guid_hwid();
    lua_pushlstring(L, hwid.data(), hwid.size());
    return 1;
}

} // namespace open_potassium::apis
