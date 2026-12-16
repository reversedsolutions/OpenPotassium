/*
 * [OpenPotassium] Platform helpers - see platform_helpers.hpp.
 */

#include "platform_helpers.hpp"

#include <windows.h>
#include <psapi.h>
#include <shellapi.h>

#include <atomic>
#include <mutex>
#include <thread>
#include <utility>

namespace open_potassium::platform {
namespace {

// @0x1804f6be8 (base) and @0x1804f6be0 (end): both zero is the unresolved
// state. The original writes the end first, then the base.
std::mutex                          g_BoundsMutex;
std::uintptr_t                      g_ModuleBase = 0;
std::uintptr_t                      g_ModuleEnd = 0;

// @0x1804f3c00: incremented when the host session changes. The dialog worker
// captures this value and drops its completion if the session moved on.
std::atomic<std::uint32_t>          g_PlatformGeneration{0};

} // namespace

std::uint32_t platform_generation() {
    return g_PlatformGeneration.load(std::memory_order_acquire);
}

void invalidate_platform_generation() {
    g_PlatformGeneration.fetch_add(1, std::memory_order_acq_rel);
}

std::string read_clipboard_utf8() {
    // @0x1800c1dc0: OpenClipboard(NULL) -> GetClipboardData(CF_UNICODETEXT=13)
    // -> GlobalLock -> WideCharToMultiByte(CP_UTF8=0xFDE9).
    if (!::OpenClipboard(nullptr)) return {};
    std::string result;
    if (HANDLE data = ::GetClipboardData(CF_UNICODETEXT)) {
        if (const auto* wide = static_cast<const wchar_t*>(::GlobalLock(data))) {
            // -1 walks to the terminator, so the returned count includes the NUL
            // byte. Convert into a buffer that can hold it and then drop it.
            const int bytes = ::WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
            if (bytes > 0) {
                std::string buffer(static_cast<std::size_t>(bytes), '\0');
                ::WideCharToMultiByte(CP_UTF8, 0, wide, -1, buffer.data(), bytes, nullptr, nullptr);
                result.assign(buffer.c_str());
            }
            ::GlobalUnlock(data);
        }
    }
    ::CloseClipboard();
    return result;
}

bool write_clipboard_utf8(const std::string& text) {
    // @0x1800c1ef0: MultiByteToWideChar(CP_UTF8) -> GlobalAlloc(GMEM_MOVEABLE)
    // -> SetClipboardData(CF_UNICODETEXT=13). The clipboard owns the block after
    // a successful call; on failure the block is freed here.
    if (!::OpenClipboard(nullptr)) return false;
    bool ok = false;
    const int wide_len = ::MultiByteToWideChar(CP_UTF8, 0, text.data(),
                                               static_cast<int>(text.size()), nullptr, 0);
    if (wide_len >= 0) {
        const std::size_t bytes = (static_cast<std::size_t>(wide_len) + 1) * sizeof(wchar_t);
        if (HGLOBAL block = ::GlobalAlloc(GMEM_MOVEABLE, bytes)) {
            if (auto* dst = static_cast<wchar_t*>(::GlobalLock(block))) {
                if (wide_len > 0) {
                    ::MultiByteToWideChar(CP_UTF8, 0, text.data(),
                                          static_cast<int>(text.size()), dst, wide_len);
                }
                dst[wide_len] = L'\0';
                ::GlobalUnlock(block);
                ::EmptyClipboard();
                if (::SetClipboardData(CF_UNICODETEXT, block) != nullptr) {
                    ok = true;
                } else {
                    ::GlobalFree(block);
                }
            } else {
                ::GlobalFree(block);
            }
        }
    }
    ::CloseClipboard();
    return ok;
}

bool shell_open(const char* target) {
    // @0x1800c1fc0: ShellExecuteA(NULL, "open", target, NULL, NULL, 10).
    if (!target) return false;
    const HINSTANCE result = ::ShellExecuteA(nullptr, "open", target, nullptr, nullptr, SW_SHOWDEFAULT);
    return reinterpret_cast<std::intptr_t>(result) > 32;
}

bool is_in_main_module(std::uintptr_t address) {
    // @0x1802ce160: a zero address returns false without touching the cache.
    if (address == 0) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_BoundsMutex);
    if (g_ModuleBase == 0 || g_ModuleEnd == 0) {
        HMODULE host = ::GetModuleHandleA(nullptr);
        if (!host) {
            return false;
        }
        MODULEINFO info{};
        if (!::K32GetModuleInformation(::GetCurrentProcess(), host, &info, sizeof(info))) {
            return false;
        }
        g_ModuleBase = reinterpret_cast<std::uintptr_t>(info.lpBaseOfDll);
        g_ModuleEnd = g_ModuleBase + info.SizeOfImage;
    }
    return address >= g_ModuleBase && address < g_ModuleEnd;
}

void show_message_box_async(std::string text, std::string caption, unsigned int flags,
                            std::function<void(int)> completion) {
    // @0x180281bb0 builds a 0x30-byte request and starts @0x180289670 on a
    // detached thread; the worker shows the dialog, invokes the completion slot
    // only while the captured generation is current, broadcasts thread exit and
    // frees the request.
    const std::uint32_t generation = platform_generation();
    std::thread worker([text = std::move(text), caption = std::move(caption), flags,
                        completion = std::move(completion), generation]() mutable {
        const int result = ::MessageBoxA(nullptr, text.c_str(), caption.c_str(),
                                         static_cast<UINT>(flags));
        if (completion && generation == platform_generation()) {
            completion(result);
        }
    });
    worker.detach();
}

} // namespace open_potassium::platform
