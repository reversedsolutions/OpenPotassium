/*
 * [OpenPotassium] Reconstructed 1:1 from the decrypted B5 Stage-2 Executor PE (delivered as `stage2_executor_Potassium.dll.gz`)
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * Origin VA      : @0x1800c2060 (+ chained unwind fragment @0x1800c208d)
 * Notes          : Potassium-local Win32 IME backend patch (not present in upstream Dear ImGui v1.91.6-docking).
 *                  Positions both the IME composition window and candidate list window relative to the
 *                  ImGui viewport HWND and platform input caret coordinates.
 * Confidence     : ALTA (1.00 - Exact instruction-for-instruction match against Ghidra corpus @0x1800c2060)
 * Pending Blocks : 0
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <imm.h>

#include "imgui_ime_patch.hpp"

namespace open_potassium::overlay {

// @0x1800c2060..0x1800c212f (binary symbol: sub_1800c2060) [Reconstructed]
// `ImGui_ImplWin32_SetImeDataFn` Potassium local patch: updates Windows IMM
// composition & candidate windows. The offsets used by the original structs are
// the real Dear ImGui fields: ImGuiViewport::Pos (+0x08) and
// PlatformHandleRaw (+0x50), ImGuiPlatformImeData::InputPos (+0x04).
void imgui_win32_set_ime_data(ImGuiContext* /*ctx*/, ImGuiViewport* viewport,
                              ImGuiPlatformImeData* data) {
    if (!viewport || !data) {
        return;
    }

    HWND hwnd = static_cast<HWND>(viewport->PlatformHandleRaw); // +0x50
    if (!hwnd) {
        return;
    }

    HIMC himc = ImmGetContext(hwnd);
    if (!himc) {
        return;
    }

    const LONG caret_x = static_cast<LONG>(data->InputPos.x - viewport->Pos.x);
    const LONG caret_y = static_cast<LONG>(data->InputPos.y - viewport->Pos.y);

    COMPOSITIONFORM cf{};
    cf.dwStyle        = CFS_FORCE_POSITION; // 0x20
    cf.ptCurrentPos.x = caret_x;
    cf.ptCurrentPos.y = caret_y;
    ImmSetCompositionWindow(himc, &cf);

    CANDIDATEFORM cand{};
    cand.dwIndex        = 0;
    cand.dwStyle        = CFS_EXCLUDE; // 0x40
    cand.ptCurrentPos.x = caret_x;
    cand.ptCurrentPos.y = caret_y;
    ImmSetCandidateWindow(himc, &cand);

    ImmReleaseContext(hwnd, himc);
}

} // namespace open_potassium::overlay
