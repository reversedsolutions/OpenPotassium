/*
 * [OpenPotassium] Hook dispatch + purchase-confirmation gate - reconstructed
 * from B5 Stage-2 Executor DLL
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * Origin VA      : @0x180019aa0 (std::map initializer at 0x1804fef58),
 *                  @0x180056c90 (std::set initializer at 0x1804fef68: eight Perform* names),
 *                  @0x18029e110 (hook wrapper: instance validation + dispatch),
 *                  @0x18029e250 (hook wrapper with shared_ptr/extra args),
 *                  @0x18029e470 (purchase-confirmation wrapper),
 *                  @0x18029e9f0 (hook-table lookup by name),
 *                  @0x18029eab0 (hook installer: resolves target and picks wrapper),
 *                  @0x1802a1970 (std::map::operator[] helper for 0x1804fef58),
 *                  @0x1802cb910 (code-cave trampoline writer used for the wrappers)
 * Confidence     : ALTA (the map/set initializers, all eight set entries, the wrapper
 *                  selection in 0x18029eab0, the "BlockPurchases" lookup, both modal
 *                  strings, the 0x10031 MessageBox flags and the "dangerous call"
 *                  error path are recovered instruction-by-instruction; the eight
 *                  Perform* strings were decoded statically from 0x180056c90).
 * Pending Blocks : The map at 0x1804fef58 is a generic std::map<void*, void*>
 *                  (node size 0x30, key at +0x20, handler at +0x28) whose entries are
 *                  inserted dynamically by 0x18029eab0 when Luau hooks are installed.
 *                  0x1802a1970 is its operator[]/insert helper, NOT 0x180019ae0
 *                  (0x180019ae0 is the g_ServiceMembers table initializer at
 *                  0x1804fef00). The wrapper's final handler is the original Roblox/
 *                  Luau function pointer, which only exists in the live host process;
 *                  the host supplies it through register_purchase_hook(). The
 *                  "dangerous call" path (0x180196ce0) raises a Lua error on the live
 *                  lua_State and is left to the caller that owns the state.
 */

#pragma once

#include <cstddef>

namespace open_potassium::purchase_gate {

// The policy key read through the settings map at 0x1804fee88 + 8 via
// sub_180288b70. When the lookup returns true the wrapper shows the modal.
inline constexpr const char* kPolicyKey = "BlockPurchases";

// Modal strings, plaintext after the SSE2 mask in 0x18029e470.
inline constexpr const char* kCaption = "Confirmation";
inline constexpr const char* kText =
    "Are you sure you want to go through with this purchase?";

// Error text raised by sub_180196ce0 when the instance is not the vetted one.
inline constexpr const char* kWarning = "dangerous call";

// 0x1804fef68 holds exactly these eight method names (std::set<std::string>,
// built by 0x180056c90). 0x18029eab0 selects the 0x18029e470 confirmation
// wrapper only when the hooked target name is in this set.
inline constexpr const char* kPurchaseMethods[] = {
    "PerformSubscriptionPurchaseV3Async",
    "PerformSubscriptionPurchaseWithRobuxAsync",
    "PerformPurchaseV2",
    "PerformPurchase",
    "PerformSubscriptionPurchase",
    "PerformSubscriptionPurchaseV2",
    "PerformCancelSubscription",
    "PerformBulkPurchase",
};

// @0x1804fef58: std::map<void*, void*> keyed by the hooked call descriptor
// (the lookup in 0x18029e110/0x18029e250/0x18029e470 compares the key at
// node+0x20 and calls the handler at node+0x28). 0x18029eab0 inserts entries
// via 0x1802a1970; the container and dispatch are reproduced here, and the
// host registers the actual target handlers through this API.
using PurchaseHook = void (*)(void* self, void* args);

bool register_purchase_hook(void* key, PurchaseHook hook);
PurchaseHook find_purchase_hook(void* key);
bool dispatch_purchase_hook(void* key, void* args);

// True when `method` is one of the eight entries of the recovered
// 0x1804fef68 set. Used by the reconstructed namecall gate.
bool is_purchase_method(const char* method);

// True when the "BlockPurchases" UI setting is enabled (0x180288b70 lookup
// against the settings map at 0x1804fee88 + 8).
bool policy_enabled();

// @0x18029e640..0x18029e880: MessageBoxA(NULL, kText, kCaption, 0x10031)
// where 0x10031 = MB_OKCANCEL | MB_ICONWARNING | MB_SETFOREGROUND.
// Returns true only when the user pressed IDOK (the call is forwarded).
bool confirm_purchase();

} // namespace open_potassium::purchase_gate
