/*
 * [OpenPotassium] Hook dispatch + purchase-confirmation gate - see
 * purchase_gate.hpp for the address map.
 *
 * Recovered behaviour of the 0x18029e470 wrapper selected by 0x18029eab0 for
 * the eight Perform* methods stored in the 0x1804fef68 set:
 *   1. Look the hooked call descriptor up in the map at 0x1804fef58. No entry
 *      or null handler: do nothing.
 *   2. Validate the instance. If it is not the vetted one, raise
 *      "dangerous call" through sub_180196CE0 (a noreturn Luau error raiser;
 *      the INT3 after the call is dead padding on the noreturn path).
 *   3. Query "BlockPurchases" through 0x180288b70. When the lookup is false
 *      the call is forwarded immediately; when true, show MessageBoxA with
 *      MB_OKCANCEL | MB_ICONWARNING | MB_SETFOREGROUND and forward only on
 *      IDOK.
 *
 * 0x18029e470 shares the map/validation prologue with the other two wrappers
 * (0x18029e110 for "Function", 0x18029e250 for "YieldFunction"+shared_ptr).
 */

#include "purchase_gate.hpp"

#include <windows.h>

#include <cstring>
#include <map>
#include <mutex>

namespace open_potassium {

// @0x180288b70: settings lookup used by 0x18029e470 (and RedirectErrors in
// 0x18029f0b0). Reconstructed in core_helpers.cpp.
bool is_ui_config_flag_enabled(const char* key);

namespace purchase_gate {
namespace {

// @0x1804FEF58: std::map<void*, handler>. The original tree node stores the
// key at +0x20 and the handler at +0x28; std::map reproduces the ordered
// lookup. Entries are inserted dynamically by 0x18029eab0 (via the
// operator[] helper at 0x1802a1970), not by 0x180019ae0.
std::mutex g_HookMutex;
std::map<void*, PurchaseHook> g_PurchaseHooks;

} // namespace

bool register_purchase_hook(void* key, PurchaseHook hook) {
    if (!key || !hook) return false;
    std::lock_guard<std::mutex> lock(g_HookMutex);
    g_PurchaseHooks[key] = hook;
    return true;
}

PurchaseHook find_purchase_hook(void* key) {
    if (!key) return nullptr;
    std::lock_guard<std::mutex> lock(g_HookMutex);
    const auto it = g_PurchaseHooks.find(key);
    return it == g_PurchaseHooks.end() ? nullptr : it->second;
}

bool dispatch_purchase_hook(void* key, void* args) {
    // @0x18029e110: unmatched key returns 0 without calling anything; the
    // matched handler receives the same key as its first argument. Instance
    // validation ("dangerous call") happens before the forward in the
    // original wrappers and depends on the live Roblox instance.
    const PurchaseHook hook = find_purchase_hook(key);
    if (!hook) return false;
    hook(key, args);
    return true;
}

bool is_purchase_method(const char* method) {
    if (!method) return false;
    for (const char* candidate : kPurchaseMethods) {
        if (std::strcmp(method, candidate) == 0) return true;
    }
    return false;
}

bool policy_enabled() {
    return is_ui_config_flag_enabled(kPolicyKey);
}

bool confirm_purchase() {
    // @0x18029e866..0x18029e880: MessageBoxA(NULL, text, caption, 0x10031).
    const int result = ::MessageBoxA(nullptr, kText, kCaption,
                                     MB_OKCANCEL | MB_ICONWARNING | MB_SETFOREGROUND);
    return result == IDOK;
}

} // namespace purchase_gate
} // namespace open_potassium
