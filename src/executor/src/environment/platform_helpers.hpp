/*
 * [OpenPotassium] Platform helpers - reconstructed from B5 Stage-2 Executor DLL
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * Origin VA      : @0x1800c1dc0 (clipboard read), @0x1800c1ef0 (clipboard write),
 *                  @0x1800c1fc0 (ShellExecuteA "open"), @0x1802ce160 (module bounds cache),
 *                  @0x180289670 (async MessageBox worker)
 * Confidence     : ALTA (0.98 - CP_UTF8 conversions, CF_UNICODETEXT, SW_SHOWDEFAULT result
 *                  check, K32GetModuleInformation caching and worker teardown recovered)
 * Pending Blocks : The request's callback slot is compared against the run-time
 *                  generation counter @0x1804f3c00. The only increment site in the
 *                  corpus is @0x1802cd284 inside FUN_1802ccaf0 (the DataModel
 *                  attach/reinit path), so the guard is reconstructed here; the
 *                  host bumps the generation through
 *                  invalidate_platform_generation() when its session changes.
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace open_potassium::platform {

// @0x1800c1dc0: CF_UNICODETEXT -> UTF-8. Returns an empty string when the
// clipboard cannot be opened or holds no text. The original returns a pointer to
// a std::string member (context+0x26a0/+0x26a8) whose buffer still carries the
// narrow NUL; the std::string returned here drops that terminator.
std::string read_clipboard_utf8();

// @0x1800c1ef0: UTF-8 -> CF_UNICODETEXT (GMEM_MOVEABLE allocation, ownership
// transfers to the clipboard on success).
bool write_clipboard_utf8(const std::string& text);

// @0x1800c1fc0: ShellExecuteA(NULL, "open", target, NULL, NULL, SW_SHOWDEFAULT).
// The original treats a result above 32 as success. The verb is built on the
// stack from the immediates 0x... ("open") and is not in .rdata as plain text.
bool shell_open(const char* target);

// @0x1802ce160: true when `address` lies inside the manually mapped host
// module. The first non-zero query resolves GetModuleHandleA(NULL) +
// K32GetModuleInformation and caches the base/end globals; later queries only
// range-check. A zero address returns false without touching the cache.
bool is_in_main_module(std::uintptr_t address);

// @0x1804f3c00: the session generation compared by the async MessageBox
// worker. The original increments it when the host session changes; a dialog
// whose captured generation is stale does not invoke its completion.
std::uint32_t platform_generation();
void invalidate_platform_generation();

// @0x180289670: MessageBoxA on a worker thread. The request is freed when the
// dialog closes; `completion` stands in for the std::function-style callback at
// request+0x28 that the original invokes only while the captured generation is
// still current.
void show_message_box_async(std::string text, std::string caption, unsigned int flags,
                            std::function<void(int)> completion = {});

} // namespace open_potassium::platform
