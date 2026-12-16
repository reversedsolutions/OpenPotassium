/*
 * [OpenPotassium] IME backend callback - see imgui_ime_patch.cpp.
 *
 * Origin VA : @0x1800c2060 (installed as ImGuiPlatformIO::Platform_SetImeDataFn
 *             alongside the clipboard/shell callbacks in the overlay init path)
 */

#pragma once

#include <imgui.h>

namespace open_potassium::overlay {

// Repositions the IMM composition and candidate windows for the ImGui viewport
// that owns the caret. Matches the ImGuiPlatformIO::Platform_SetImeDataFn
// signature so it can be assigned directly.
void imgui_win32_set_ime_data(ImGuiContext* ctx, ImGuiViewport* viewport,
                              ImGuiPlatformImeData* data);

} // namespace open_potassium::overlay
