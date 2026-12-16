#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <conio.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <unordered_map>

#include "../api_modules.hpp"
#include "../luau_internal.hpp"
#include "../../roblox/roblox_types.hpp"

namespace open_potassium::apis {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;

namespace {

// Recovered ANSI color table from static constructor @0x18005c140 (DAT_1804f47a8)
const std::unordered_map<std::string, std::string> g_console_colors = {
    {"black",    "\x1b[0;30m"},
    {"red",      "\x1b[0;31m"},
    {"green",    "\x1b[0;32m"},
    {"yellow",   "\x1b[0;33m"},
    {"blue",     "\x1b[0;34m"},
    {"magenta",  "\x1b[0;35m"},
    {"purple",   "\x1b[0;35m"},
    {"cyan",     "\x1b[0;36m"},
    {"white",    "\x1b[0;37m"},
    {"ublack",   "\x1b[4;30m"},
    {"ured",     "\x1b[4;31m"},
    {"ugreen",   "\x1b[4;32m"},
    {"uyellow",  "\x1b[4;33m"},
    {"ublue",    "\x1b[4;34m"},
    {"umagenta", "\x1b[4;35m"},
    {"ucyan",    "\x1b[4;36m"},
    {"uwhite",   "\x1b[4;37m"},
    {"bblack",   "\x1b[1;30m"},
    {"bred",     "\x1b[1;31m"},
    {"bgreen",   "\x1b[1;32m"},
    {"byellow",  "\x1b[1;33m"},
    {"bblue",    "\x1b[1;34m"},
    {"bmagenta", "\x1b[1;35m"},
    {"bcyan",    "\x1b[1;36m"},
    {"bwhite",   "\x1b[1;37m"},
    {"reset",    "\x1b[0m"},
};

// Temporarily rebinds PEB->ProcessParameters->ConsoleHandle (offset +0x10)
// around console Win32 calls so Roblox cannot detect the attached console handle.
class ScopedConsoleHandle {
public:
    ScopedConsoleHandle() noexcept {
        if (g_ConsoleHandleSlot && *g_ConsoleHandleSlot) {
            set_peb_console_handle(*g_ConsoleHandleSlot);
            bound_ = true;
        }
    }
    ~ScopedConsoleHandle() noexcept {
        if (bound_) {
            set_peb_console_handle(nullptr);
        }
    }

private:
    static void set_peb_console_handle(void* handle) noexcept {
        auto* teb = reinterpret_cast<uint8_t*>(NtCurrentTeb());
        if (!teb) return;
        auto* peb = read_field<uint8_t*>(teb, 0x60);
        if (!peb) return;
        auto* proc_params = read_field<uint8_t*>(peb, 0x20);
        if (!proc_params) return;
        write_field<void*>(proc_params, 0x10, handle);
    }

    bool bound_ = false;
};

inline const LuauTValue* stack_slot_or_null(lua_State* L, int arg_idx) noexcept {
    auto* base = read_field<LuauTValue*>(L, lua_state_offsets::kStackBase);
    auto* top  = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
    LuauTValue* slot = base + (arg_idx - 1);
    return (slot < top) ? slot : nullptr;
}

// Background console input reader (@0x18023c880 / @0x18023d8a0)
void console_input_worker(lua_State* L, int thread_ref) {
    std::string line;
    for (;;) {
        {
            ScopedConsoleHandle guard;
            if (_kbhit()) {
                int ch = _getch();
                if (ch == '\r') {
                    std::printf("\n");
                    break;
                }
                if (ch == '\b' && !line.empty()) {
                    line.pop_back();
                    std::printf("\b \b");
                } else {
                    std::printf("%c", static_cast<char>(ch));
                    line.push_back(static_cast<char>(ch));
                }
            }
        }
        Sleep(20);
    }

    enqueue_yield_resume(L, thread_ref, [captured = std::move(line)](lua_State* resume_L) -> int {
        lua_pushlstring(resume_L, captured.data(), captured.size());
        return 1;
    });
}

int print_ansi_prefixed(lua_State* L, const char* ansi_prefix) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TSTRING) {
        luaL_typeerrorL(L, 1, LUA_TSTRING);
    }

    ensure_console_allocated();

    size_t len = 0;
    const char* text = lua_tolstring(L, 1, &len);

    ScopedConsoleHandle guard;
    std::printf("%s%.*s\x1b[0m", ansi_prefix, static_cast<int>(len), text);
    return 0;
}

} // namespace

// 0x18023c770
int rconsolecreate(lua_State* /*L*/) {
    ensure_console_allocated();
    return 0;
}

// 0x18023c790
int rconsoledestroy(lua_State* /*L*/) {
    destroy_console_window();
    return 0;
}

// 0x18023c7a0
int rconsoleinput(lua_State* L) {
    ensure_console_allocated();

    lua_pushthread(L);
    const int thread_ref = lua_ref(L, -1);
    lua_pop(L, 1);

    std::thread(console_input_worker, L, thread_ref).detach();
    return lua_yield(L, 0);
}

// 0x18023cb50
int rconsolesettitle(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TSTRING) {
        luaL_typeerrorL(L, 1, LUA_TSTRING);
    }

    const char* title = lua_tolstring(L, 1, nullptr);
    if (!g_ConsoleHandleSlot || !*g_ConsoleHandleSlot) {
        return 0;
    }

    ScopedConsoleHandle guard;
    SetConsoleTitleA(title);
    return 0;
}

// 0x18023ccc0
int rconsoleprint(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TSTRING) {
        luaL_typeerrorL(L, 1, LUA_TSTRING);
    }

    ensure_console_allocated();

    size_t len = 0;
    const char* text = lua_tolstring(L, 1, &len);

    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (!arg2 || arg2->tt != LUA_TSTRING) {
        ScopedConsoleHandle guard;
        std::printf("%.*s", static_cast<int>(len), text);
        return 0;
    }

    const char* color_name = lua_tolstring(L, 2, nullptr);
    auto it = g_console_colors.find(color_name);
    if (it == g_console_colors.end()) {
        luaL_argerror(L, 2, "invalid color");
    }

    ScopedConsoleHandle guard;
    std::printf("%s%.*s\x1b[0m", it->second.c_str(), static_cast<int>(len), text);
    return 0;
}

// 0x18023cfa0
int rconsoleinfo(lua_State* L) {
    return print_ansi_prefixed(L, "\x1b[1;34m");
}

// 0x18023d130
int rconsolewarn(lua_State* L) {
    return print_ansi_prefixed(L, "\x1b[1;33m");
}

// 0x18023d2c0
int rconsoleerror(lua_State* L) {
    return print_ansi_prefixed(L, "\x1b[1;31m");
}

// 0x18023d450
int rconsoleclear(lua_State* /*L*/) {
    ScopedConsoleHandle guard;
    HANDLE h_out = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO csbi{};
    if (GetConsoleScreenBufferInfo(h_out, &csbi)) {
        const DWORD cells = static_cast<DWORD>(csbi.dwSize.X) * static_cast<DWORD>(csbi.dwSize.Y);
        const COORD home{0, 0};
        DWORD written = 0;
        FillConsoleOutputCharacterA(h_out, ' ', cells, home, &written);
        FillConsoleOutputAttribute(h_out, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE, cells, home, &written);
        SetConsoleCursorPosition(h_out, home);
    }
    return 0;
}

} // namespace open_potassium::apis
