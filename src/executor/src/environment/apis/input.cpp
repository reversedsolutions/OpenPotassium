#include "../api_modules.hpp"
#include "../../executor_types.hpp"

#include <windows.h>

namespace open_potassium::apis {

using namespace open_potassium::luau;

static void send_keyboard_event(WORD vk, DWORD flags) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = vk;
    input.ki.wScan = static_cast<WORD>(MapVirtualKeyA(vk, MAPVK_VK_TO_VSC));
    input.ki.dwFlags = flags;
    SendInput(1, &input, sizeof(INPUT));
}

static void send_mouse_flags(DWORD flags, DWORD mouse_data = 0, LONG dx = 0, LONG dy = 0) {
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dx = dx;
    input.mi.dy = dy;
    input.mi.mouseData = mouse_data;
    input.mi.dwFlags = flags;
    SendInput(1, &input, sizeof(INPUT));
}

// 0x180273750: isrbxactive / isgameactive / iswindowactive
int isrbxactive(lua_State* L) {
    HWND fg = GetForegroundWindow();
    lua_pushboolean(L, (fg != nullptr && fg == g_GameWindow) ? 1 : 0);
    return 1;
}

// 0x180273780: keypress
int keypress(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_typeerror(L, 1, "number");
        return 0;
    }
    const int vk = lua_tointegerx(L, 1, nullptr);
    send_keyboard_event(static_cast<WORD>(vk), 0);
    return 0;
}

// 0x180273800: keyrelease
int keyrelease(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_typeerror(L, 1, "number");
        return 0;
    }
    const int vk = lua_tointegerx(L, 1, nullptr);
    send_keyboard_event(static_cast<WORD>(vk), KEYEVENTF_KEYUP);
    return 0;
}

// 0x180273880: keytap / keyclick
int keytap(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_typeerror(L, 1, "number");
        return 0;
    }
    const int vk = lua_tointegerx(L, 1, nullptr);
    send_keyboard_event(static_cast<WORD>(vk), 0);
    send_keyboard_event(static_cast<WORD>(vk), KEYEVENTF_KEYUP);
    return 0;
}

// 0x180273920: mouse1click
int mouse1click(lua_State* L) {
    (void)L;
    send_mouse_flags(MOUSEEVENTF_LEFTDOWN);
    send_mouse_flags(MOUSEEVENTF_LEFTUP);
    return 0;
}

// 0x180273960: mouse1press
int mouse1press(lua_State* L) {
    (void)L;
    send_mouse_flags(MOUSEEVENTF_LEFTDOWN);
    return 0;
}

// 0x1802739a0: mouse1release
int mouse1release(lua_State* L) {
    (void)L;
    send_mouse_flags(MOUSEEVENTF_LEFTUP);
    return 0;
}

// 0x1802739e0: mouse2click
int mouse2click(lua_State* L) {
    (void)L;
    send_mouse_flags(MOUSEEVENTF_RIGHTDOWN);
    send_mouse_flags(MOUSEEVENTF_RIGHTUP);
    return 0;
}

// 0x180273a20: mouse2press
int mouse2press(lua_State* L) {
    (void)L;
    send_mouse_flags(MOUSEEVENTF_RIGHTDOWN);
    return 0;
}

// 0x180273a60: mouse2release
int mouse2release(lua_State* L) {
    (void)L;
    send_mouse_flags(MOUSEEVENTF_RIGHTUP);
    return 0;
}

// 0x180273aa0: mousemoveabs
int mousemoveabs(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_typeerror(L, 1, "number");
        return 0;
    }
    if (!lua_isnumber(L, 2)) {
        luaL_typeerror(L, 2, "number");
        return 0;
    }
    const int x = lua_tointegerx(L, 1, nullptr);
    const int y = lua_tointegerx(L, 2, nullptr);
    const int screen_w = GetSystemMetrics(SM_CXSCREEN);
    const int screen_h = GetSystemMetrics(SM_CYSCREEN);
    const LONG abs_x = screen_w > 0 ? static_cast<LONG>((x * 65535LL) / screen_w) : 0;
    const LONG abs_y = screen_h > 0 ? static_cast<LONG>((y * 65535LL) / screen_h) : 0;
    send_mouse_flags(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, 0, abs_x, abs_y);
    return 0;
}

// 0x180273c40: mousemoverel
int mousemoverel(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_typeerror(L, 1, "number");
        return 0;
    }
    if (!lua_isnumber(L, 2)) {
        luaL_typeerror(L, 2, "number");
        return 0;
    }
    const LONG dx = static_cast<LONG>(lua_tointegerx(L, 1, nullptr));
    const LONG dy = static_cast<LONG>(lua_tointegerx(L, 2, nullptr));
    send_mouse_flags(MOUSEEVENTF_MOVE, 0, dx, dy);
    return 0;
}

// 0x180273d10: mousescroll
int mousescroll(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_typeerror(L, 1, "number");
        return 0;
    }
    const DWORD delta = static_cast<DWORD>(lua_tointegerx(L, 1, nullptr));
    send_mouse_flags(MOUSEEVENTF_WHEEL, delta);
    return 0;
}

} // namespace open_potassium::apis
