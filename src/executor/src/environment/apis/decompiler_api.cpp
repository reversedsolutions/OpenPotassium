#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <thread>

#include "../api_modules.hpp"
#include "../luau_internal.hpp"
#include "../../roblox/roblox_types.hpp"

namespace open_potassium::apis {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;

namespace {

inline const LuauTValue* stack_slot_or_null(lua_State* L, int arg_idx) noexcept {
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

// POST raw bytecode to local Potassium decompiler daemon (@0x180252d50):
//   POST http://127.0.0.1:56535/decompile
//   Content-Type: application/octet-stream
std::string post_bytecode_to_local_decompiler(const std::string& bytecode) {
    std::string response;
    HINTERNET h_session = WinHttpOpen(L"Potassium", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                      WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!h_session) return response;

    HINTERNET h_connect = WinHttpConnect(h_session, L"127.0.0.1", 56535, 0);
    if (!h_connect) {
        WinHttpCloseHandle(h_session);
        return response;
    }

    HINTERNET h_request = WinHttpOpenRequest(h_connect, L"POST", L"/decompile",
                                             nullptr, WINHTTP_NO_REFERER,
                                             WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
    if (h_request) {
        const wchar_t* headers = L"Content-Type: application/octet-stream\r\n";
        BOOL ok = WinHttpSendRequest(
            h_request,
            headers,
            static_cast<DWORD>(-1),
            const_cast<char*>(bytecode.data()),
            static_cast<DWORD>(bytecode.size()),
            static_cast<DWORD>(bytecode.size()),
            0);
        if (ok && WinHttpReceiveResponse(h_request, nullptr)) {
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(h_request, &avail) && avail > 0) {
                const size_t prev = response.size();
                response.resize(prev + avail);
                DWORD read = 0;
                if (!WinHttpReadData(h_request, response.data() + prev, avail, &read) || read == 0) {
                    response.resize(prev);
                    break;
                }
                response.resize(prev + read);
            }
        }
        WinHttpCloseHandle(h_request);
    }

    WinHttpCloseHandle(h_connect);
    WinHttpCloseHandle(h_session);
    return response;
}

// Worker thread (@0x1802535d0 -> @0x180252d50 -> resume callback @0x180253750)
void decompile_worker(lua_State* L, int thread_ref, std::string bytecode, uint64_t expected_gen) {
    std::string body = post_bytecode_to_local_decompiler(bytecode);
    if (expected_gen != get_session_generation()) {
        return;
    }

    enqueue_yield_resume(L, thread_ref, [decompiled = std::move(body)](lua_State* resume_L) -> int {
        if (decompiled.empty()) {
            static constexpr const char kFailed[] = "-- Failed to decompile";
            lua_pushlstring(resume_L, kFailed, sizeof(kFailed) - 1);
        } else {
            std::string output = "-- Decompiled with Potassium's decompiler.\n\n";
            output.append(decompiled);
            lua_pushlstring(resume_L, output.data(), output.size());
        }
        return 1;
    });
}

} // namespace

// External exposure for the Explorer "View Script" action (@0x1802b9fc0),
// which POSTs the same way the Lua decompile() API does (@0x180252d50).
std::string post_bytecode_to_local_decompiler_external(const std::string& bytecode) {
    return post_bytecode_to_local_decompiler(bytecode);
}

// 0x1802528a0
int dumpbytecode(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TFUNCTION) {
        luaL_typeerrorL(L, 1, LUA_TFUNCTION);
    }

    void* closure = extract_gc_or_userdata_ptr(arg1);
    if (!closure || read_field<uint8_t>(closure, closure_offsets::kIsC) != 0) {
        return 0;
    }

    void* proto = read_field<void*>(closure, closure_offsets::kCFuncOrProto);
    std::string bytecode = serialize_proto_bytecode(L, proto, get_opcode_remap_table());
    lua_pushlstring(L, bytecode.data(), bytecode.size());
    return 1;
}

// 0x1802529a0
int decompile(lua_State* L) {
    std::string bytecode;
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);

    if (arg1 && arg1->tt == LUA_TFUNCTION) {
        dumpbytecode(L);
        size_t len = 0;
        const char* data = lua_tolstring(L, -1, &len);
        if (data) bytecode.assign(data, len);
    } else if (arg1 && arg1->tt == LUA_TSTRING) {
        size_t len = 0;
        const char* data = lua_tolstring(L, 1, &len);
        if (data) bytecode.assign(data, len);
    } else {
        // Expect a LocalScript / ModuleScript / Script / CoreScript Instance.
        luaL_checkscript(L, 1, true);
        const LuauTValue* inst_tv = stack_slot_or_null(L, 1);
        void* ud_payload = nullptr;
        if (inst_tv && inst_tv->tt == LUA_TUSERDATA) {
            ud_payload = static_cast<uint8_t*>(inst_tv->value.gc) + 0x10;
        } else if (inst_tv && inst_tv->tt == LUA_TLIGHTUSERDATA) {
            ud_payload = inst_tv->value.p;
        }
        void* raw_script = ud_payload ? *reinterpret_cast<void**>(ud_payload) : nullptr;
        get_script_bytecode_raw(raw_script, bytecode);

        if (bytecode.empty()) {
            static constexpr const char kEmpty[] = "-- Empty bytecode";
            lua_pushlstring(L, kEmpty, sizeof(kEmpty) - 1);
            return 1;
        }
    }

    lua_pushthread(L);
    const int thread_ref = lua_ref(L, -1);
    lua_pop(L, 1);

    const uint64_t session_gen = get_session_generation();
    std::thread(decompile_worker, L, thread_ref, std::move(bytecode), session_gen).detach();
    return lua_yield(L, 0);
}

} // namespace open_potassium::apis
