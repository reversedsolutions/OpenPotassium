/*
 * [OpenPotassium] Overlay raw-input sink, key capture and cursor tracking -
 * reconstructed from B5 Stage-2 Executor DLL
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * Origin VA      : @0x1802c46f0 (suspend mouse/keyboard raw input, keep the device list),
 *                  @0x1800e2920 (keybind capture: GetAsyncKeyState order 1,2,4,5,6,1..255),
 *                  @0x1800d6ed0 (per-frame foreground/cursor/device tracking)
 * Confidence     : ALTA (0.96 - GetRegisteredRawInputDevices flow, RIDEV_REMOVE entries,
 *                  the saved-device vector and the 0x1c-byte device records recovered)
 * Pending Blocks : 0x1800e2920 polls the keyboard/mouse VKs only when the captured
 *                  context id equals the current one and after updating the overlay's
 *                  keybind-prompt state (FUN_180098380 / 0x1800e35b0 / engine-owned
 *                  input context); capture_keybind() implements the recovered VK
 *                  polling half (mouse VKs 1,2,4,5,6 then 1..255, VK_ESCAPE -> 0).
 *                  0x1800d6ed0 receives the host's per-frame input state;
 *                  track_game_cursor() keeps equivalent module-local storage so the
 *                  recovered cursor/device path runs in the Present hook.
 */

#pragma once

#include <cstdint>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace open_potassium::overlay {

// Forward declarations for the host overlay objects whose layouts are recovered
// by offset; the definitions live in raw_input_sink.cpp and are never
// instantiated outside the tracking call.
struct OverlayInputContext;
struct InputFrameState;

// Client-space cursor position produced by the tracking call. `valid` is false
// when the foreground-window gate or GetCursorPos suppressed the update.
struct CursorPosition {
    long x = 0;
    long y = 0;
    bool valid = false;
};

// @0x1802c46f0: true while mouse/keyboard raw input is displaced.
bool raw_input_suspended();

// @0x1802c46f0: routes mouse (usage 2) and keyboard (usage 6) raw input away from
// the game by re-registering them with RIDEV_REMOVE, keeping a copy of the device
// list that was active so it can be restored.
void suspend_raw_input_mouse_keyboard();

// The restore branch of the menu toggle at @0x1802c5b69: re-registers the saved
// device list. Safe to call when nothing was suspended.
void resume_raw_input();

// @0x1800e2920 (user-input half): polls the mouse buttons first (VK 1, 2, 4, 5, 6)
// and then every virtual key from 1 to 255. Returns 0 while nothing is pressed and
// ignores VK_ESCAPE (0x1B), which the original maps to "no key".
std::uint32_t capture_keybind();

// @0x1800d6ed0: per-frame cursor and device tracking. Re-centres the cursor while
// the context is locked, resolves the foreground window against the game window
// and the per-frame window list, and appends a type-4 record to the device store
// when the device under the cursor changes. Returns the client-space position that
// the original hands to its ImGui mouse-position setter.
CursorPosition update_mouse_device_tracking(OverlayInputContext* context,
                                            InputFrameState* input);

// @0x1800D7A50: the per-frame overlay frame update that hosts 0x1800D6ED0.
// The engine's input context and device store are module-owned objects; this
// wrapper keeps the same recovered state in local storage and applies it to
// `game_window`, returning the client-space cursor position. The Present hook
// uses it to keep the reconstructed mouse path alive alongside
// ImGui_ImplWin32_NewFrame.
CursorPosition track_game_cursor(HWND game_window);

} // namespace open_potassium::overlay
